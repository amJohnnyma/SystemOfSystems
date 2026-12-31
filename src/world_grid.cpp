#include "world_grid.h"
#include "json_loader.h"
#include "marching_squares.h"
#include "structure.h"
#include "thread_pool.h"
#include "world_types.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <utility>
#include <fstream>
#include <iomanip>
#include <vector>
#include "game_settings.h"
#include "terrain_generator.h"
#include "item_registry_loader.h"

Cell WorldGrid::get_cell(int x, int y) const
{
    if(x >= 0 && x < world_x_ && y >= 0 && y < world_y_)
    {
        size_t index = static_cast<size_t>(y) * world_x_ + x;
        return world_cells_[index]; 
    }
    return Cell();
    // returning default cell is empty cell (type_id = 0)
}
// bool = happened : error
bool WorldGrid::set_cell(int x, int y, uint16_t type_id, uint8_t density, uint8_t state_flags)
{

    if(x >= 0 && x < world_x_ && y >= 0 && y < world_y_)
    {
        size_t index = static_cast<size_t>(y * world_x_ + x);
        Cell& cell = world_cells_[index];
        if (density == 0)
        {
            type_id = 0;
        }

        if (cell.type_id == type_id &&
                cell.density == density &&
                cell.state_flags == state_flags)
        {
            return false; //already has the same values
        }

        cell.type_id = type_id;
        cell.density = density;
        cell.state_flags = state_flags;

        for (int dy = -1; dy <= 1; dy++)
        {
            for (int dx = -1; dx <=1; dx++)
            {
                const int nx = x + dx;
                const int ny = y + dy;

                if (nx >= 0 && nx < world_x_ && ny >= 0 && ny < world_y_)
                {
                    flag_dirty_chunk(nx / chunk_size_, ny / chunk_size_);
                }
            }
        }
        return true;
    }

    return false;
}


void WorldGrid::set_density(int x, int y, float radius, float strength, uint16_t type_id)
{
    if (strength == 0.0f || radius <= 0.0f) return;

    int cx = x;
    int cy = y;
    int sx = std::max(0, static_cast<int>(std::floor(cx - radius)));
    int ex = std::min(world_x_ - 1, static_cast<int>(std::floor(cx + radius)));
    int sy = std::max(0, static_cast<int>(std::floor(cy - radius)));
    int ey = std::min(world_y_ - 1, static_cast<int>(std::floor(cy + radius)));

    if (sx > ex || sy > ey) return;

    // Precalculate loop invariants
    const float radius_sq = radius * radius;
    const float inv_radius = 1.0f / radius;
    constexpr float PI = 3.14159265358979323846f;

    // Local stack buffer to batch dirty chunk updates (avoids std::set allocations in hot loop)
    const int max_dirty_chunks = 256;

    auto mark_chunk_dirty = [&](int ch_x, int ch_y) {
        if (ch_x < 0 || ch_x >= num_chunk_x || ch_y < 0 || ch_y >= num_chunk_y) return;

        int chunk_idx = ch_y * num_chunk_x + ch_x;
        if (!chunk_is_dirty_[chunk_idx])
        {
            chunk_is_dirty_[chunk_idx] = 1;
            dirty_chunk_indices_.push_back(chunk_idx);
        }

    };

    for (int iy = sy; iy <= ey; ++iy)
    {
        int dy = iy - cy;
        int dy_sq = dy * dy;
        size_t row_offset = static_cast<size_t>(iy) * world_x_;

        for (int ix = sx; ix <= ex; ++ix)
        {
            int dx = ix - cx;
            float dist_sq = static_cast<float>(dx * dx + dy_sq);

            if (dist_sq <= radius_sq)
            {
                size_t index = row_offset + ix;
                Cell& cell = world_cells_[index];

                float dist = std::sqrt(dist_sq);
                float falloff = 1.0f - (dist * inv_radius);
                falloff = (1.0f - std::cos(falloff * PI)) * 0.5f;
                float scaled_strength = strength * falloff;

                if (strength > 0.0f)
                {
                    if (cell.type_id == 0 || cell.type_id == type_id)
                    {
                        cell.type_id = type_id;
                        cell.density = std::clamp(cell.density + scaled_strength, 0.0f, 255.0f);
                    }
                    else
                    {
                        cell.density = std::clamp(cell.density - scaled_strength, 0.0f, 255.0f);
                        if (cell.density <= 128.0f)
                        {
                            cell.type_id = type_id;
                            cell.density = 255.0f - cell.density;
                        }
                    }
                }
                else // strength < 0.0f
                {
                    cell.density = std::clamp(cell.density + scaled_strength, 0.0f, 255.0f);
                }

                if (cell.density <= 0.0f)
                {
                    cell.type_id = 0;
                    cell.density = 0.0f;
                }

                // Collect dirty chunk coordinates in local buffer
                int chunk_x = ix / chunk_size_;
                int chunk_y = iy / chunk_size_;

                mark_chunk_dirty(chunk_x, chunk_y);

                if (ix % chunk_size_ == chunk_size_ - 1) {
                    mark_chunk_dirty(chunk_x + 1, chunk_y);
                }
                if (iy % chunk_size_ == chunk_size_ - 1) {
                    mark_chunk_dirty(chunk_x, chunk_y + 1);
                }
            }
        }
    }

}

std::array<int, 2> WorldGrid::get_chunk_coords(int x, int y)
{
    if (x < 0 || x >= world_x_ || y < 0 || y >= world_y_)
    {
        return {-1, -1};
    }

    return {x / chunk_size_, y / chunk_size_};

}
void WorldGrid::flag_dirty_chunk(int cx, int cy)
{
    if (cx < 0 || cx >= num_chunk_x || cy < 0 || cy >= num_chunk_y) return;

    int chunk_idx = cy * num_chunk_x + cx;
    if (!chunk_is_dirty_[chunk_idx]) {
        chunk_is_dirty_[chunk_idx] = 1;
        dirty_chunk_indices_.push_back(chunk_idx);
    }
}



void WorldGrid::init(int x_size, int y_size, int g_size, float t)
{
    world_x_ = x_size + 1;
    world_y_ = y_size + 1;
    chunk_size_ = g_size;
    threshold = t;
    num_chunk_x = std::max(1, (world_x_ + chunk_size_ - 1) / chunk_size_);
    num_chunk_y = std::max(1,(world_y_ + chunk_size_ - 1) / chunk_size_);
    world_cells_.resize(world_x_ * world_y_);
    placed_cells_.resize(world_x_ * world_y_);
    // The settings file is read once and cached by GameSettings.
    const auto& settings = GameSettings::Instance();
    // Copy a small, immutable settings struct once before launching workers.
    pool_ = std::make_unique<ThreadPool>(
            settings.performance.thread_pool_workers
            );

    int numChunks = num_chunk_x * num_chunk_y;
    mesh.resize(numChunks);
    chunk_is_dirty_.assign(numChunks, 0);
    dirty_chunk_indices_.clear();

    // Load JSON structures and any other future jsons
    nlohmann::json& structure_data = JsonLoader::Instance().Get("game/structures.json");
    if(structure_data.is_array())
    {
        for (const auto& item : structure_data)
        {
            jStructure js = item.get<jStructure>();
            struct_template s;
            s.structureID = js.structureID;
            s.x_width = js.x_width;
            s.y_width = js.y_width;
            s.canTick = js.cantick;
            s.isBuilding = js.isBuilding;
            s.x_origin = 0;
            s.y_origin = 0;
            s.processing_time = js.processing_time;
            s.blockType = js.blockType;
            s.sprite = js.sprite;

            for (const auto& ri : js.resource_input)
            {
                resource_requirement r;
                r.rID = ri.objectID;
                r.count = ri.count;
                s.resource_input.push_back(r);
            }

            for (const auto& ro : js.resource_output)
            {

                resource_requirement r;
                r.rID = ro.objectID;
                r.count = ro.count;
                s.resource_output.push_back(r);
            }


            Structure structure = Structure(s);
            structure_registry_.insert({js.structureID, structure});
        }
    }
    // Build the shared item registry once. Structures were loaded above.
    // Their placeable item definitions copy world_size but reference all
    // other structure properties by structure_id.
    item_registry_.clear();
    const auto& items_json = JsonLoader::Instance().Get("game/items.json");
    const size_t custom_item_count =
        ItemRegistryLoader::loadCustomItems(item_registry_, items_json);
    const auto& block_atlases_json =
        JsonLoader::Instance().Get("game/structure_atlases.json");
    const size_t structure_item_count =
        ItemRegistryLoader::registerStructureItems(
                item_registry_, structure_registry_, block_atlases_json);

    // Step 1: Load attack.json into a lookup map
    std::unordered_map<std::string, attack> attacks_memory;
    nlohmann::json& attack_data = JsonLoader::Instance().Get("game/attack.json");
    if (attack_data.is_array()) {
        for (const auto& item : attack_data) {
            jAttack ja = item.get<jAttack>();
            attack a;
            a.name = ja.name;
            a.damage = ja.damage;
            a.range = ja.range;
            a.at = ja.at;
            a.cooldownBeforeNextAttack = ja.cooldownBeforeNextAttack;

            attacks_memory[a.name] = a;
        }
    }

    // Step 2: Load attack_pattern.json into a lookup map (using attacks loaded into memory)
    std::unordered_map<std::string, attack_pattern> attack_patterns_memory;
    nlohmann::json& pattern_data = JsonLoader::Instance().Get("game/attack_pattern.json");
    if (pattern_data.is_array()) {
        for (const auto& item : pattern_data) {
            jAttackPattern jap = item.get<jAttackPattern>();
            attack_pattern ap;
            ap.name = jap.name;

            for (const auto& ref : jap.attacks) {
                if (attacks_memory.find(ref.name) != attacks_memory.end()) {
                    ap.attacks.push_back(attacks_memory[ref.name]);
                }
            }
            attack_patterns_memory[ap.name] = ap;
        }
    }

    // Step 3: Load entity.json and create each entity by reading the attack patterns from memory
    nlohmann::json& entity_data = JsonLoader::Instance().Get("game/entity.json");
    if (entity_data.is_array()) {
        for (const auto& item : entity_data) {
            jEntityTemplate jet = item.get<jEntityTemplate>();
            std::shared_ptr<EntityType> et = std::make_shared<EntityType>();
            et->entityTypeID = jet.entityTypeID;
            et->name = jet.name;
            et->sprite = jet.sprite;
            et->entity_class = jet.entity_class;
            et->behavior_type = jet.behavior_type;
            et->max_health = jet.max_health;
            et->move_speed = jet.move_speed;
            et->is_pickupable = jet.is_pickupable;
            et->width = jet.width;
            et->height= jet.height;
            et->gravity = jet.gravity;
            et->maxFallSpeed = jet.maxFallSpeed;
            et->jumpStrength = jet.jumpStrength;

            // Load animations
            for (const auto& [state, janim] : jet.animations)
            {
                EntityAnimation anim;

                anim.sprite = janim.sprite;
                anim.cols = janim.cols;
                anim.rows = janim.rows;
                anim.animationSpeed = janim.animationSpeed;

                et->animations.emplace(state, std::move(anim));
            }

            // Resolve attack patterns from memory using the names provided in entity.json

            for (const auto& patRef : jet.attack_patterns) {
                const auto it = attack_patterns_memory.find(patRef.name);   // one lookup, no operator[]
                if (it != attack_patterns_memory.end())
                    et->attack_patterns.push_back(it->second);
            }

            entity_registry_.insert({jet.entityTypeID, std::move(et)});
        }
    }

    // Configuration values for surface generation are immutable for this run.
    // Generation is now a standalone, deterministic pipeline.
    // No terrain JSON lookups or rendering operations occur inside workers.
    TerrainGenerator generator(settings.terrain);
    generation_data_ = generator.generate(
            world_cells_, world_x_, world_y_, chunk_size_, pool_.get());

    // Structures are optional and proposed only AFTER terrain is complete.
    // The existing WorldGrid placement API owns structure creation/registration.
    for (const GeneratedStructure& placement : generation_data_.proposed_structures)
    {
        const auto it = structure_registry_.find(static_cast<int>(placement.structure_id));
        if (it == structure_registry_.end()) continue;
        const auto& st = it->second.getTemplate();
        // A proposal is only valid if its configured footprint matches the registry.
        if (st.x_width != placement.footprint_width ||
                st.y_width != placement.footprint_height) continue;
        placeStructure(placement.x, placement.y,
                static_cast<int>(placement.structure_id));
    }

    chunk_is_dirty_.assign(numChunks, 1);

    dirty_chunk_indices_.clear();
    dirty_chunk_indices_.reserve(numChunks);
    for (int i = 0; i < numChunks; ++i)
    {
        dirty_chunk_indices_.push_back(i);
    }

    // updateMesh();



}

std::vector<std::pair<std::array<int, 2>,ChunkMeshData>> WorldGrid::updateMesh()
{
    if (dirty_chunk_indices_.empty()) return {};


    size_t total_dirty = dirty_chunk_indices_.size();

    using ChunkMeshResult = std::pair<std::array<int, 2>, ChunkMeshData>;
    std::vector<ChunkMeshResult> local_outputs(total_dirty);

    unsigned int num_threads = std::min(
            static_cast<size_t>(pool_->get_num_threads()),
            total_dirty);

    size_t chunks_per_thread = (total_dirty + num_threads - 1) / num_threads;
    std::vector<std::future<void>> futures;
    futures.reserve(num_threads);


    for (unsigned int t = 0; t < num_threads; t++)
    {
        size_t start_idx = t * chunks_per_thread;
        size_t end_idx = std::min(start_idx + chunks_per_thread, total_dirty);

        if (start_idx >= total_dirty) break;

        futures.push_back(pool_->enqueue([this, start_idx, end_idx, &local_outputs]
                    {
                    MarchingSquares local_marching_squares;
                    for (size_t i = start_idx; i < end_idx; i ++)
                    {

                    int chunk_idx = dirty_chunk_indices_[i];

                    int cx = chunk_idx % num_chunk_x;
                    int cy = chunk_idx / num_chunk_x;

                    MeshData terrain_mesh= local_marching_squares.GenerateMesh(world_cells_,threshold, world_x_, world_y_, cx, cy, chunk_size_);
                    MeshData structure_mesh = local_marching_squares.generate_blocky_mesh(placed_cells_, world_x_, world_y_, cx, cy, chunk_size_, structures_);

                    ChunkMeshData chunk_data{std::move(terrain_mesh), std::move(structure_mesh)};
                    local_outputs[i] = std::make_pair(std::array<int, 2>{cx, cy}, std::move(chunk_data));

                    }
                    }));
    }

    for (auto& f:futures)
    {
        f.get();
    }

    for (size_t i = 0; i < total_dirty; i ++)
    {
        int chunk_idx = dirty_chunk_indices_[i];

        mesh[chunk_idx] = local_outputs[i].second;
        chunk_is_dirty_[chunk_idx] = 0;
    }
    dirty_chunk_indices_.clear();

    return local_outputs;



}


void WorldGrid::fill_cell(int x, int y, uint16_t type_id, bool negativeFill)
{
    if (x < 0 || x >= world_x_ || y < 0 || y >= world_y_) return;

    float density = negativeFill ? 0.0f : 255.0f;
    size_t index = static_cast<size_t>(y) * world_x_ + x;
    world_cells_[index].density = density;
    world_cells_[index].type_id = type_id;

    if (density == 0)
    {
        world_cells_[index].type_id = 0;
    }

    int cx = x / chunk_size_;
    int cy = y / chunk_size_;

    flag_dirty_chunk(cx, cy);

    // Seam neighbor checks
    if (x % chunk_size_ == chunk_size_ - 1) {
        flag_dirty_chunk(cx + 1, cy);
    }
    if (y % chunk_size_ == chunk_size_ - 1) {
        flag_dirty_chunk(cx, cy + 1);
    }
}


void WorldGrid::movePlayer(
        Vec2 input,
        bool jump_pressed,
        double deltaTime
        )
{


    // Update desired movement from Godot input
    player.moveTo(input, jump_pressed);

}

void WorldGrid::processPlayerInputs(const PlayerInput& pi)
{

    player.selectHotbarSlot(pi.selectedHotbarSlot);

    if(pi.hasPrimaryAttackInput)
    {
        // do primary attack
        player.primaryAttack(item_registry_);
    }
    if(pi.hasSecondaryAttackInput)
    {
        //do secondary attack
    }
    if(pi.hasMoveInput)
    {
        movePlayer(pi.moveInput, pi.hasJumpInput, pi.deltaTime);
    }
    if(pi.swappedHotbar)
    {
        // swap hotbar on backend
        // signal frontend -> Current system is godot controlled, should be signal controlled by cpp
    }



    WorldEventContext worldCtx {
        .world_cells = world_cells_,
            .world_x = world_x_,
            .world_y = world_y_,
            .threshold = threshold
    };
    PlayerTickContext playerCtx {
        .deltaTime = pi.deltaTime,
            .world = worldCtx
    };
    player.tick(playerCtx, item_registry_);

}

uint32_t WorldGrid::tick(double deltaTime)
{

    // updateMesh();
    // could be parallel
    //   for(uint32_t sID : tick_structures_)
    {
        //Structure& s = structures_.at(sID); 
        // s.on_tick(deltaTime);
    }

    // also do entity processes


    time_accumulator_ += deltaTime;
    uint32_t active_flags = TickFlags::NONE;



    if (!tick_entities_.empty())
    {
        EntityTickContext etx
        {
            .deltaTime = deltaTime,
                .world_cells = world_cells_,
                .world_x = world_x_,
                .world_y = world_y_,
                .threshold = threshold,
                .playerPos = player.getPosition()
        };

        const auto& perf = GameSettings::Instance().performance;

        const size_t PARALLEL_THRESHOLD =
            perf.entity_parallel_threshold;

        const size_t MIN_BATCH_SIZE =
            perf.entity_min_batch_size;

        const size_t count = tick_entities_.size();

        const size_t num_threads =
            (count < PARALLEL_THRESHOLD || !pool_)
            ? 1
            : std::max(
                    size_t{1},
                    std::min(
                        static_cast<size_t>(pool_->get_num_threads()),
                        (count + MIN_BATCH_SIZE - 1) / MIN_BATCH_SIZE
                        )
                    );

        const size_t batch_size =
            (count + num_threads - 1) / num_threads;

        // Each worker gets its own list of indices to delete.
        std::vector<std::vector<size_t>> delete_lists(num_threads);

        std::vector<std::future<void>> futures;
        futures.reserve(num_threads);

        // Shared processing logic for a batch.
        auto process_batch = [&](size_t t)
        {
            const size_t start_idx = t * batch_size;
            const size_t end_idx =
                std::min(start_idx + batch_size, count);

            auto& deletions = delete_lists[t];

            for (size_t i = start_idx; i < end_idx; ++i)
            {
                uint32_t uid = tick_entities_[i];

                auto it = entities_.find(uid);

                if (it == entities_.end())
                {
                    // Record the index, do not erase yet.
                    deletions.push_back(i);
                    continue;
                }

                it->second.on_tick(etx);
            }
        };

        if (num_threads == 1)
        {
            process_batch(0);
        }
        else
        {
            for (size_t t = 0; t < num_threads; ++t)
            {
                futures.push_back(
                        pool_->enqueue(
                            [&, t]()
                            {
                            process_batch(t);
                            }
                            )
                        );
            }

            // Wait until all threads have finished.
            for (auto& f : futures)
            {
                f.get();
            }
        }

        // SERIAL CLEANUP

        // Merge the per-worker deletion lists.
        std::vector<size_t> delete_indices;

        for (const auto& list : delete_lists)
        {
            delete_indices.insert(
                    delete_indices.end(),
                    list.begin(),
                    list.end()
                    );
        }

        if (!delete_indices.empty())
        {
            // Worker batches were processed in index order,
            // so these lists are already sorted internally.
            std::sort(
                    delete_indices.begin(),
                    delete_indices.end()
                    );

            size_t write = 0;
            size_t deleted = 0;

            for (size_t read = 0; read < tick_entities_.size(); ++read)
            {
                if (deleted < delete_indices.size() &&
                        read == delete_indices[deleted])
                {
                    ++deleted;
                    continue;
                }

                tick_entities_[write++] = tick_entities_[read];
            }

            tick_entities_.resize(write);
        }

        active_flags |= TickFlags::ENTITY_UPDATE;
    }


    rebuild_entity_buckets();
    if (buckets_active_) active_flags |= TickFlags::ENTITY_BUCKET_UPDATE;
    //temporary test for deleting blocks on player attack hitboxes
    // This should only happen if the player has hitbox bounds
    const std::vector<AttackHitBoxBounds>& boxes = player.consumeAttackHitboxBounds(item_registry_);
    if (boxes.size() <= 0) return active_flags;

    hits.clear();
    hits_to_delete.clear();

    for (const AttackHitBoxBounds& box : boxes)
    {
        if (box.bottomLeft == box.topRight) continue;

        const float b_min_x = std::min(box.bottomLeft.x, box.topRight.x);
        const float b_max_x = std::max(box.bottomLeft.x, box.topRight.x);
        const float b_min_y = std::min(box.bottomLeft.y, box.topRight.y);
        const float b_max_y = std::max(box.bottomLeft.y, box.topRight.y);

        if (buckets_active_)
            queryBuckets(b_min_x, b_min_y, b_max_x, b_max_y, hits);
        else
            queryLinear(b_min_x, b_min_y, b_max_x, b_max_y, hits);   
    }

    if (hits.empty()) return active_flags; // no hits

    // An entity can sit in several root cells, so dedupe
    std::sort(hits.begin(), hits.end());
    hits.erase(std::unique(hits.begin(), hits.end()), hits.end());

    for (uint32_t id : hits)
    {
        switch(entities_.at(id).takeHit())
        {
            // check entity takeHit function for specifics
            case HitResult::Killed:
                hits_to_delete.push_back(id);
                break;

            case HitResult::Ignored: 
                break;

            case HitResult::Survived:
                break;

        }
    }
    for (uint32_t id : hits_to_delete)
    {

        entities_.erase(id);

        tick_entities_.erase(
            std::remove_if(tick_entities_.begin(), tick_entities_.end(), [&](uint32_t id)
                {
                return std::binary_search(hits_to_delete.begin(),hits_to_delete.end(), id);
                }),
            tick_entities_.end());

    }

    /*
       for (const AttackHitBoxBounds& box : boxes)
       {
       if (box.bottomLeft == box.topRight) continue;
       const float center_x = (box.bottomLeft.x + box.topRight.x) * 0.5f;
       const float center_y = (box.bottomLeft.y + box.topRight.y) * 0.5f;
       const float radius = box.bottomLeft.y - box.topRight.y; // hitbox height
       set_density(
       static_cast<int>(std::floor(center_x)),
       static_cast<int>(std::floor(center_y)),
       radius,
       -255.f,
       0
       );

       active_flags |= TickFlags::MESH_UPDATE;
       }
       */
    return active_flags;

}


void WorldGrid::rebuild_entity_buckets()
{
    if (tick_entities_.size() < required_entities_for_buckets)
    {
        if (buckets_active_) { buckets_.clear(); buckets_active_ = false; }
        return;   // callers fall back to a linear scan
    }

    ++bucket_tick_;

    // Clear contents but keep the nodes and vector capacity (avoids reallocating every tick)
    for (auto& [coord, b] : buckets_)
    {
        b.entities.clear();
        b.split = false;
    }

    split_stack_.clear();

    // Phase 1: put every entity into the root-level cells it overlaps
    for (const auto& id : tick_entities_)
    {
        const EntityBounds bd = entities_.at(id).getBounds();
        const BucketEntry entry{ id, bd.min_x, bd.min_y, bd.max_x, bd.max_y };

        const Coord lo = coord_for({bd.min_x, bd.min_y}, MAX_BUCKET_LEVEL);
        const Coord hi = coord_for({bd.max_x, bd.max_y}, MAX_BUCKET_LEVEL);

        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x)
            {
                const Coord c{ x, y, MAX_BUCKET_LEVEL };
                Bucket& b = buckets_[c];
                b.last_used = bucket_tick_;
                b.entities.push_back(entry);

                // queue exactly once, at the moment it becomes overfull
                if (b.entities.size() == MAX_PER_BUCKET + 1)
                    split_stack_.push_back(c);
            }
    }

    // Phase 2: subdivide overfull buckets, pushing entities that fit entirely into one child downward
    while (!split_stack_.empty())
    {
        const Coord c = split_stack_.back();
        split_stack_.pop_back();
        if (c.level == 0) continue;                       // finest level never splits

        // References into unordered_map stay valid when other elements are inserted
        Bucket& parent = buckets_.find(c)->second;
        const int child_level = c.level - 1;

        size_t keep = 0;
        bool moved = false;

        for (size_t i = 0; i < parent.entities.size(); ++i)
        {
            const BucketEntry& e = parent.entities[i];
            const Coord lo = coord_for({e.min_x, e.min_y}, child_level);
            const Coord hi = coord_for({e.max_x, e.max_y}, child_level);

            if (lo.x == hi.x && lo.y == hi.y)             // fits in exactly one child
            {
                Bucket& child = buckets_[lo];
                child.last_used = bucket_tick_;
                child.entities.push_back(e);
                if (child.entities.size() == MAX_PER_BUCKET + 1)
                    split_stack_.push_back(lo);
                moved = true;
            }
            else
            {
                parent.entities[keep++] = e;              // straddles a boundary: stays here
            }
        }

        parent.entities.resize(keep);
        parent.split = moved;
    }

    // Periodically drop buckets nobody touched this tick, so the map doesn't grow forever
    if (bucket_tick_ % PRUNE_INTERVAL == 0)
    {
        for (auto it = buckets_.begin(); it != buckets_.end(); )
            it = (it->second.last_used != bucket_tick_) ? buckets_.erase(it) : std::next(it);
    }

    buckets_active_ = true;
}
void WorldGrid::queryBuckets(float min_x, float min_y, float max_x, float max_y,
        std::vector<uint32_t>& out) const
{
    query_stack_.clear();

    // Seed with the root cells the box overlaps
    const Coord lo = coord_for({min_x, min_y}, MAX_BUCKET_LEVEL);
    const Coord hi = coord_for({max_x, max_y}, MAX_BUCKET_LEVEL);
    for (int y = lo.y; y <= hi.y; ++y)
        for (int x = lo.x; x <= hi.x; ++x)
            query_stack_.push_back({x, y, MAX_BUCKET_LEVEL});

    while (!query_stack_.empty())
    {
        const Coord c = query_stack_.back();
        query_stack_.pop_back();

        auto it = buckets_.find(c);
        if (it == buckets_.end()) continue;           // pruned or never created
        const Bucket& b = it->second;

        // Test cached bounds, with no entities_ lookups
        for (const BucketEntry& e : b.entities)
        {
            const float e_min_y = std::min(e.min_y, e.max_y);
            const float e_max_y = std::max(e.min_y, e.max_y);
            if (e.min_x < max_x && e.max_x > min_x &&
                    e_min_y < max_y && e_max_y > min_y)
                out.push_back(e.id);
        }

        // Descend only into children the box touches, clamped to this parent's 2x2 children
        if (b.split && c.level > 0)
        {
            const int cl = c.level - 1;
            const Coord clo = coord_for({min_x, min_y}, cl);
            const Coord chi = coord_for({max_x, max_y}, cl);

            const int x0 = std::max(clo.x, c.x * 2), x1 = std::min(chi.x, c.x * 2 + 1);
            const int y0 = std::max(clo.y, c.y * 2), y1 = std::min(chi.y, c.y * 2 + 1);

            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                    query_stack_.push_back({x, y, cl});
        }
    }
}

void WorldGrid::queryLinear(float min_x, float min_y, float max_x, float max_y,
        std::vector<uint32_t>& out) const
{
    for (const uint32_t id : tick_entities_)
    {
        const auto it = entities_.find(id);
        if (it == entities_.end()) continue;          // stale id

        const EntityBounds eb = it->second.getBounds();

        // normalise so it works whichever way Y is ordered
        const float e_min_x = std::min(eb.min_x, eb.max_x);
        const float e_max_x = std::max(eb.min_x, eb.max_x);
        const float e_min_y = std::min(eb.min_y, eb.max_y);
        const float e_max_y = std::max(eb.min_y, eb.max_y);

        if (e_min_x < max_x && e_max_x > min_x &&
                e_min_y < max_y && e_max_y > min_y)
        {
            out.push_back(id);
        }
    }
}

struct_template WorldGrid::selectStructure(int x, int y)
{
    struct_template r;
    r.structureID = 0;
    r.blockType = -1;
    r.canTick = false;
    r.instanceID = 0; // instance id 0 is possible though...
    r.isBuilding = false;
    r.processing_time = -1.f;
    r.sprite = "NAN";

    if (x< 0 || x >= world_x_ ||
            y < 0 || y >= world_y_)
        return r;

    size_t index= static_cast<size_t>(y) * world_x_ + x;
    const Cell& c= placed_cells_[index];

    if (c.structure_on_cell_uID != -1)
    {
        //Have an entity 
        return structures_.at(c.structure_on_cell_uID).getTemplate();
    }

    // else we may just have a regular block so lets check
    if (c.type_id != 0)
    {
        //There's just a block here
        // Will have to figure out this return at some point
        return r;
    }

    return r;

} 

// placing a structure
// -> Placing actual buildings (System not yet implemented ill figure it out)
// -> Placing blocks
void WorldGrid::placeStructure(int bl_x, int bl_y, int structureID)
{

    if (bl_x < 0 || bl_x >= world_x_ ||
            bl_y < 0 || bl_y >= world_y_)
        return;

    size_t origin_index = static_cast<size_t>(bl_y) * world_x_ + bl_x;

    const Cell& origin = placed_cells_[origin_index];

    // Don't place on an occupied cell.
    if (origin.type_id != 0 || origin.structure_on_cell_uID != -1)
        return;
    if (structure_registry_.find(structureID) == structure_registry_.end()) return;

    struct_template st = structure_registry_.at(structureID).getTemplate();

    int w = st.x_width;
    int h = st.y_width;
    // Validate the entire footprint before placing anything.
    for (int dy = 0; dy < h; ++dy)
    {
        for (int dx = 0; dx < w; ++dx)
        {
            int x = bl_x + dx;
            int y = bl_y - dy;

            // Reject if any part of the structure is outside the world.
            if (x < 0 || x >= world_x_ || y < 0 || y >= world_y_)
                return;

            size_t index = static_cast<size_t>(y) * world_x_ + x;
            const Cell& cell = placed_cells_[index];

            // Reject if any cell is already occupied.
            if (cell.type_id != 0 ||
                    cell.structure_on_cell_uID != -1)
            {
                return;
            }
        }
    }

    for (int dy = 0; dy < h; ++dy)
    {
        for (int dx = 0; dx < w; ++dx)
        {
            int x = bl_x + dx;
            int y = bl_y - dy;

            if (x >= 0 && x < world_x_ && y >= 0 && y < world_y_)
            {
                size_t index = static_cast<size_t>(y) * world_x_ + x;

                placed_cells_[index].type_id = static_cast<uint16_t>(structureID);
                placed_cells_[index].density = 255.0f;
                placed_cells_[index].state_flags = 0;

                world_cells_[index].type_id = 0;
                world_cells_[index].density = 0.0f;


                int cx = x / chunk_size_;
                int cy = y / chunk_size_;
                flag_dirty_chunk(cx, cy);
            }
        }
    }

    if (st.isBuilding)
    {

        int uID = getNextStructureUniqueID(); // buildings require unique ID's
                                              //
        st.instanceID = uID;
        st.x_origin = bl_x;
        st.y_origin = bl_y;

        if(st.canTick)
        {
            tick_structures_.push_back(uID);
        }
        structures_.try_emplace(uID, Structure(st));

        for (int dy = 0; dy < h; ++dy)
        {
            for (int dx = 0; dx < w; ++dx)
            {
                int x = bl_x + dx;
                int y = bl_y - dy;

                if (x >= 0 && x < world_x_ && y >= 0 && y < world_y_)
                {
                    size_t index = static_cast<size_t>(y) * world_x_ + x;

                    placed_cells_[index].structure_on_cell_uID = uID;
                }
            }
        }

    }
}
void WorldGrid::placeEntity(int bl_x, int bl_y, int entityTypeID)
{
    // 1. Check world boundary bounds for the origin point
    if (bl_x < 0 || bl_x >= world_x_ ||
            bl_y < 0 || bl_y >= world_y_)
        return;

    // 2. Ensure entity template exists in the registry
    if (entity_registry_.find(entityTypeID) == entity_registry_.end()) 
        return;

    const auto et = entity_registry_.at(entityTypeID);

    int w = et->width;  
    int h = et->height; 

    // 3. Validate the entire footprint (must be air/empty blocks, can't be placed inside solid tiles)
    for (int dy = 0; dy < h; ++dy)
    {
        for (int dx = 0; dx < w; ++dx)
        {
            int x = bl_x + dx;
            int y = bl_y - dy;

            // Reject if any part of the entity is outside the world boundary
            if (x < 0 || x >= world_x_ || y < 0 || y >= world_y_)
                return;

            size_t index = static_cast<size_t>(y) * world_x_ + x;
            const Cell& cell = placed_cells_[index];

            // Rule: The background where placed must be air (type_id == 0 means air/empty)
            // Note: Other entities can share the tile, but it cannot be a solid block type.
            if (cell.type_id != 0)
            {
                return;
            }
        }
    }

    // 4. Generate unique ID for this entity instance
    int uID = getNextEntityUniqueID();
    Entity e(et); 
    e.setInstanceID(uID);
    e.setSmoothPos({static_cast<float>(bl_x),static_cast<float>(bl_y)});



    // 5. Register and spawn the entity instance
    auto [it, inserted] =
        entities_.try_emplace(uID, e);

    if (inserted)
    {
        tick_entities_.push_back(uID);
    }

}


WorldGrid::WorldGrid()
{
}


namespace
{
    constexpr std::size_t MAP_NODE_OVERHEAD =
        sizeof(void*) * 2;

    template<typename T>
        std::size_t vectorMemory(const std::vector<T>& v)
        {
            return sizeof(v) + v.capacity() * sizeof(T);
        }

    template<typename K, typename V>
        std::size_t mapMemory(
                const std::unordered_map<K, V>& map)
        {
            return sizeof(map)
                + map.bucket_count() * sizeof(void*)
                + map.size() *
                (sizeof(typename std::unordered_map<K, V>::value_type)
                 + MAP_NODE_OVERHEAD);
        }

    std::size_t cellVectorMemory(
            const std::vector<Cell>& cells)
    {
        std::size_t bytes = vectorMemory(cells);

        for (const Cell& cell : cells)
        {
            // bytes += cell.entities_on_cell_uID.capacity()
            //    * sizeof(int);
        }

        return bytes;
    }

    std::size_t meshMemory(
            const std::vector<ChunkMeshData>& meshes)
    {
        std::size_t bytes = vectorMemory(meshes);

        for (const auto& chunk : meshes)
        {
            bytes += chunk.terrain_mesh.vertices.capacity()
                * sizeof(Vertex);

            bytes += chunk.terrain_mesh.indices.capacity()
                * sizeof(uint32_t);

            bytes += chunk.structure_mesh.vertices.capacity()
                * sizeof(Vertex);

            bytes += chunk.structure_mesh.indices.capacity()
                * sizeof(uint32_t);
        }

        return bytes;
    }

    double toMiB(std::size_t bytes)
    {
        return static_cast<double>(bytes) /
            (1024.0 * 1024.0);
    }
}

WorldGrid::~WorldGrid()
{
    std::ofstream file(
            "world_memory_report.txt",
            std::ios::trunc
            );

    if (!file)
        return;

    file << std::fixed << std::setprecision(3);

    const auto toMiB = [](std::size_t bytes)
    {
        return static_cast<double>(bytes) /
            (1024.0 * 1024.0);
    };

    std::size_t total = sizeof(*this);

    auto report = [&](const char* name, std::size_t bytes)
    {
        file << std::left << std::setw(35) << name
            << std::right << std::setw(14) << bytes
            << " bytes  "
            << std::setw(12) << toMiB(bytes)
            << " MiB\n";

        total += bytes;
    };

    file << "============================================\n";
    file << "        WORLD GRID MEMORY REPORT\n";
    file << "============================================\n\n";

    file << "Inline WorldGrid object: "
        << sizeof(*this) << " bytes\n\n";

    // ------------------------------------------------
    // Terrain cells
    // ------------------------------------------------
    std::size_t worldCellsBytes =
        MemoryUsage::vectorHeap(world_cells_);

    for (const Cell& cell : world_cells_) continue;
    //worldCellsBytes += MemoryUsage::dynamic(cell);

    report("world_cells_ heap", worldCellsBytes);

    // ------------------------------------------------
    // Placed cells
    // ------------------------------------------------
    std::size_t placedCellsBytes =
        MemoryUsage::vectorHeap(placed_cells_);

    for (const Cell& cell : placed_cells_) continue;
    //placedCellsBytes += MemoryUsage::dynamic(cell);

    report("placed_cells_ heap", placedCellsBytes);

    // ------------------------------------------------
    // Meshes
    // ------------------------------------------------
    std::size_t meshBytes = MemoryUsage::vectorHeap(mesh);

    for (const ChunkMeshData& chunk : mesh)
        meshBytes += MemoryUsage::dynamic(chunk);

    report("mesh heap", meshBytes);

    // ------------------------------------------------
    // Chunk tracking
    // ------------------------------------------------
    report(
            "dirty_chunk_indices_ heap",
            MemoryUsage::vectorHeap(dirty_chunk_indices_)
          );

    report(
            "chunk_is_dirty_ heap",
            MemoryUsage::vectorHeap(chunk_is_dirty_)
          );

    // ------------------------------------------------
    // Thread pool
    // ------------------------------------------------
    report(
            "ThreadPool inline object",
            pool_ ? sizeof(ThreadPool) : 0
          );

    // ------------------------------------------------
    // Structures
    // ------------------------------------------------
    // Currently counts map allocations and inline
    // Structure objects, but not their nested heaps.
    std::size_t structuresBytes = MemoryUsage::mapHeap(
            structures_,
            [](uint32_t, const Structure& structure)
            {
            return structure.getMemoryUsage()
            - sizeof(Structure);
            }
            );

    std::size_t structureRegistryBytes = MemoryUsage::mapHeap(
            structure_registry_,
            [](int, const Structure& structure)
            {
            return structure.getMemoryUsage()
            - sizeof(Structure);
            }
            );

    report("structures_ heap", structuresBytes);

    report(
            "tick_structures_ heap",
            MemoryUsage::vectorHeap(tick_structures_)
          );


    report(
            "structure_registry_ heap",
            structureRegistryBytes
          );

    // ------------------------------------------------
    // Entity registry
    // ------------------------------------------------
    std::size_t entityRegistryBytes =
        MemoryUsage::mapHeap(
                entity_registry_,
                [](int, const Entity& entity)
                {
                return entity.getMemoryUsage()
                - sizeof(Entity);
                }
                );

    report("entity_registry_ heap", entityRegistryBytes);

    // ------------------------------------------------
    // Active entities
    // ------------------------------------------------
    std::size_t entitiesBytes = MemoryUsage::mapHeap(
            entities_,
            [](uint32_t, const Entity& entity)
            {
            return entity.getMemoryUsage()
            - sizeof(Entity);
            }
            );

    report("entities_ heap", entitiesBytes);

    report(
            "tick_entities_ heap",
            MemoryUsage::vectorHeap(tick_entities_)
          );

    // ------------------------------------------------
    // Player
    // ------------------------------------------------
    // Player itself is already inside sizeof(WorldGrid).
    report(
            "player nested heap",
            player.getMemoryUsage() - sizeof(Player)
          );

    // ------------------------------------------------
    // Summary
    // ------------------------------------------------
    file << "\n============================================\n";

    file << "ESTIMATED ACCOUNTED MEMORY: "
        << total << " bytes ("
        << toMiB(total) << " MiB)\n";

    file << "============================================\n";

    file << "\nCONTAINER COUNTS\n";

    file << "World cells: "
        << world_cells_.size() << '\n';

    file << "Placed cells: "
        << placed_cells_.size() << '\n';

    file << "Chunks: "
        << mesh.size() << '\n';

    file << "Entities: "
        << entities_.size() << '\n';

    file << "Entity types: "
        << entity_registry_.size() << '\n';

    file << "Structures: "
        << structures_.size() << '\n';

    file << "Structure types: "
        << structure_registry_.size() << '\n';

    file << "\nNOTES\n";
    file << "Includes known owned container allocations.\n";
    file << "Does not yet include nested Structure heaps,\n";
    file << "ThreadPool dynamic allocations or thread stacks,\n";
    file << "allocator bookkeeping, or external resources.\n";
    file << "Map allocation sizes are estimates.\n";
}

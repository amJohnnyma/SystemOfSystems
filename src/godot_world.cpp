

#include "godot_world.h"
#include "item.h"
#include "world_grid.h"
#include <charconv>
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <cstdint>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include "game_settings.h"
#include "world_types.h"
#include <chrono>
#include <godot_cpp/variant/vector3.hpp>

using namespace godot;

void GodotSimulation::_bind_methods() {
    ClassDB::bind_method(D_METHOD("createWorld", "world_x", "world_y", "g_size", "threshold"), &GodotSimulation::createWorld);
    ClassDB::bind_method(D_METHOD("getMeshData"), &GodotSimulation::getMeshData);
    ClassDB::bind_method(D_METHOD("setDensity", "x", "y", "radius", "strength", "type_id"), &GodotSimulation::setDensity);
    ClassDB::bind_method(D_METHOD("updateMeshData"), &GodotSimulation::updateMeshData);
    ClassDB::bind_method(D_METHOD("fillCell", "x", "y", "type_id", "negativeFill"), &GodotSimulation::fillCell);
    ClassDB::bind_method(D_METHOD("getStructureRegistry"), &GodotSimulation::getStructureRegistry);
    ClassDB::bind_method(D_METHOD("getEntityRegistry"), &GodotSimulation::getEntityRegistry);
    ClassDB::bind_method(D_METHOD("getItemRegistry"), &GodotSimulation::getItemRegistry);
    ClassDB::bind_method(D_METHOD("placeStructure", "x", "y", "structureID"), &GodotSimulation::placeStructure);
    ClassDB::bind_method(D_METHOD("placeEntity", "x", "y", "entityID"), &GodotSimulation::placeEntity);
    ClassDB::bind_method(D_METHOD("selectStructure", "x", "y"), &GodotSimulation::selectStructure);



    ClassDB::bind_method(D_METHOD("trigger_test_signal", "message"), &GodotSimulation::trigger_test_signal);
    ADD_SIGNAL(MethodInfo("test_signal_event", PropertyInfo(Variant::STRING, "message")));


    ClassDB::bind_method(D_METHOD("update_godot_mesh_signal"), &GodotSimulation::trigger_test_signal);
    ADD_SIGNAL(MethodInfo("update_godot_mesh_event"));

    ClassDB::bind_method(D_METHOD("updatePlayerPosition", "x", "y"), &GodotSimulation::updatePlayerPosition);
    ClassDB::bind_method(D_METHOD("movePlayer", "input", "jump_pressed", "deltaTime"), &GodotSimulation::movePlayer);
    ClassDB::bind_method(D_METHOD("processPlayerInputs", "input"), &GodotSimulation::processPlayerInputs);
    ClassDB::bind_method(D_METHOD("getPlayerData"), &GodotSimulation::getPlayerData);
    ClassDB::bind_method(D_METHOD("createPlayer", "data"), &GodotSimulation::createPlayer);
    ADD_SIGNAL(MethodInfo("update_entities_event", PropertyInfo(Variant::DICTIONARY, "batch_data")));
    godot::ClassDB::bind_method(
            godot::D_METHOD("set_entity_render_configs", "configs"),
            &GodotSimulation::setEntityRenderConfigs
            );
    ClassDB::bind_method(
            D_METHOD("getWorldDefaults"),
            &GodotSimulation::getWorldDefaults
            );
    ADD_SIGNAL(MethodInfo("bucket_debug_event", godot::PropertyInfo(godot::Variant::ARRAY, "buckets")));
    ClassDB::bind_method(D_METHOD("set_debug_enabled", "enabled"), &GodotSimulation::setDebugEnabled);

}

GodotSimulation::GodotSimulation() {}
GodotSimulation::~GodotSimulation() {}

void GodotSimulation::trigger_test_signal(const godot::String &msg)
{
    emit_signal("test_signal_event", msg);
}


godot::Dictionary GodotSimulation::getWorldDefaults() const
{
    const auto& cfg = GameSettings::Instance().world;

    godot::Dictionary result;
    result["width"] = cfg.default_width;
    result["height"] = cfg.default_height;
    result["chunk_size"] = cfg.default_chunk_size;
    result["density_threshold"] = cfg.default_density_threshold;

    return result;
}
namespace {
    const char* itemCategoryName(ItemCategory c) {
        switch (c) {
            case ItemCategory::Material: return "Material";
            case ItemCategory::Tool: return "Tool";
            case ItemCategory::Weapon: return "Weapon";
            case ItemCategory::Consumable: return "Consumable";
            case ItemCategory::Building: return "Building";
            case ItemCategory::Ammunition: return "Ammunition";
            default: return "Miscellaneous";
        }
    }
    const char* itemActionName(ItemActionType t) {
        switch (t) {
            case ItemActionType::Attack: return "Attack";
            case ItemActionType::ModifyTerrain: return "ModifyTerrain";
            case ItemActionType::PlaceBlock: return "PlaceBlock";
            case ItemActionType::PlaceStructure: return "PlaceStructure";
            case ItemActionType::Consume: return "Consume";
            case ItemActionType::SpawnProjectile: return "SpawnProjectile";
            case ItemActionType::ThrowItem: return "ThrowItem";
            default: return "Unknown";
        }
    }
    const char* itemEventName(ItemEventType t) {
        switch (t) {
            case ItemEventType::ApplyAction: return "ApplyAction";
            case ItemEventType::SpawnEffect: return "SpawnEffect";
            case ItemEventType::PlaySound: return "PlaySound";
            case ItemEventType::ModifyTerrain: return "ModifyTerrain"; 
            default: return "Unknown";
        }
    }
} // namespace

godot::Dictionary GodotSimulation::getItemRegistry() const {
    godot::Dictionary result;
    const auto& registry = world_grid_.getItemRegistry();

    for (const auto& [id, item] : registry) {
        godot::Dictionary data;
        data["iID"] = static_cast<int64_t>(item.iID);
        data["name"] = godot::String(item.name.c_str());
        data["description"] = godot::String(item.description.c_str());
        data["category"] = godot::String(itemCategoryName(item.category));
        data["max_stack"] = static_cast<int64_t>(item.max_stack);
        data["can_go_hotbar"] = item.can_go_hotbar;
        data["weight"] = item.weight;
        data["max_durability"] = static_cast<int64_t>(item.max_durability);
        data["icon"] = godot::String(item.icon.c_str());
        godot::Dictionary sheet;
        sheet["path"] = godot::String(item.sprite_sheet.path.c_str());
        sheet["frame_width"] = static_cast<int64_t>(item.sprite_sheet.frame_width_px);
        sheet["frame_height"] = static_cast<int64_t>(item.sprite_sheet.frame_height_px);
        sheet["icon_frame"] = static_cast<int64_t>(item.sprite_sheet.icon_frame);
        data["sprite_sheet"] = sheet;
        data["world_sprite"] = godot::String(item.world_sprite.c_str());
        data["world_size"] = godot::Vector2(item.world_size.x, item.world_size.y);
        data["weapon_model"] = item.weapon
            ? godot::String(item.weapon->model.c_str())
            : godot::String("");
        data["structure_id"] = static_cast<int64_t>(item.structure_id);
        data["generated_from_structure"] = item.structure_id != 0;

        godot::Dictionary animations;
        for (const auto& [name, a] : item.animations) {
            godot::Dictionary anim;
            anim["name"] = godot::String(a.name.c_str());
            anim["source"] = godot::String(a.source.c_str());
            anim["clip"] = godot::String(a.clip.c_str());
            anim["start_frame"] = static_cast<int64_t>(a.start_frame);
            anim["end_frame"] = static_cast<int64_t>(a.end_frame);
            godot::Array frame_sequence;
            for (uint32_t frame : a.frame_sequence)
                frame_sequence.append(static_cast<int64_t>(frame));
            anim["frame_sequence"] = frame_sequence;
            anim["duration"] = a.duration;
            anim["loop"] = a.loop;
            anim["hand_offset"] = godot::Vector2(a.hand_offset.x, a.hand_offset.y);
            animations[godot::String(name.c_str())] = anim;
        }
        data["animations"] = animations;

        godot::Array actions;
        for (const auto& a : item.actions) {
            godot::Dictionary act;
            act["type"] = godot::String(itemActionName(a.type));
            act["range"] = a.range;
            act["cooldown"] = a.cooldown;
            act["animation"] = godot::String(a.animation.c_str());
            act["input"] = godot::String(a.input.c_str());
            act["armor_piercing"] = a.armor_piercing;
            act["hitbox_frame_count"] = static_cast<int64_t>(a.hitbox_frame_count);
            act["damage"] = a.damage;
            act["knockback"] = a.knockback;
            act["density_change"] = a.density_change;
            act["radius"] = a.radius;
            act["terrain_material_id"] = a.terrain_material_id;
            act["place_type_id"] = static_cast<int64_t>(a.place_type_id);
            act["projectile_type_id"] = static_cast<int64_t>(a.projectile_type_id);
            act["consume_count"] = static_cast<int64_t>(a.consume_count);
            act["durability_cost"] = static_cast<int64_t>(a.durability_cost);
            godot::Array events;
            for (const auto& e : a.events) {
                godot::Dictionary ev;
                ev["type"] = godot::String(itemEventName(e.type));
                ev["normalized_time"] = e.normalized_time;
                ev["resource_id"] = godot::String(e.resource_id.c_str());
                events.append(ev);
            }
            act["events"] = events;
            godot::Array boxes;
            for (const ItemHitboxFrame& frame : a.hitbox_frames)
            {
                godot::Dictionary box;
                box["frame"] = static_cast<int64_t>(frame.frame);
                box["size"] = godot::Vector2(frame.size.x, frame.size.y);
                box["offset_r"] = godot::Vector2(frame.offset_r.x, frame.offset_r.y);
                box["angle_deg"] = frame.angle_deg;
                boxes.append(box);
            }
            act["hitbox"] = boxes;
            actions.append(act);
        }
        data["actions"] = actions;
        result[static_cast<int64_t>(id)] = data;
    }
    return result;
}

void GodotSimulation::update_godot_mesh_signal()
{
    emit_signal("update_godot_mesh_event");
}

void GodotSimulation::setEntityRenderConfigs(
        const godot::Dictionary& configs)
{
    entity_render_configs_ = configs.duplicate(true);
}

// Writes one 2D instance:
// 8 transform floats + 4 custom-data floats.
//
// Requires:
// MultiMesh.TRANSFORM_2D
// use_colors = false
// use_custom_data = true
static void writeEntityInstance(
        float* dst,
        const Entity& entity,
        const godot::Dictionary& config)
{
    const auto& et = entity.getType();
    const auto& s = entity.getEntityState();

    const float frame_w =
        static_cast<float>(config.get("frame_width_px", 1.0));

    const float frame_h =
        static_cast<float>(config.get("frame_height_px", 1.0));

    const float pixels_per_cell = std::max(
            0.0001f,
            static_cast<float>(
                config.get("visual_pixels_per_cell", 30.0)
                )
            );

    const godot::Vector2 pivot =
        config.get("visual_pivot", godot::Vector2(0.5f, 0.0f));

    const int cols = std::max(
            1, static_cast<int>(config.get("cols", 1))
            );

    const int rows = std::max(
            1, static_cast<int>(config.get("rows", 1))
            );

    // Sprite dimensions in world cells.
    const float visual_w = frame_w / pixels_per_cell;
    const float visual_h = frame_h / pixels_per_cell;

    const float physical_w = static_cast<float>(et->width);

    const float grid_x = static_cast<float>(s.x_smooth);
    const float grid_y = static_cast<float>(s.y_smooth);

    const bool facing_right = entity.isFacingRight();

    // Physical horizontal center plus visual pivot adjustment.
    const float direction = facing_right ? 1.0f : -1.0f;

    const float center_x =
        grid_x + physical_w * 0.5f +
        direction * (0.5f - pivot.x) * visual_w;

    // Physical bottom is grid_y + 1.
    // Negative Y is upward in the existing entity convention.
    const float center_y =
        grid_y + 1.0f -
        (0.5f - pivot.y) * visual_h;

    const float scale_x = direction * visual_w;

    const float scale_y = -visual_h;

    // Transform2D packed in Godot's required row-major layout.
    dst[0] = scale_x;
    dst[1] = 0.0f;
    dst[2] = 0.0f; // padding
    dst[3] = center_x;

    dst[4] = 0.0f;
    dst[5] = scale_y;
    dst[6] = 0.0f; // padding
    dst[7] = center_y;

    // Animation frame selection.
    const int total_frames = cols * rows;

    const float phase =
        static_cast<float>(entity.getAnimProgress());

    int frame = static_cast<int>(
            std::floor(phase * total_frames)
            );

    frame = ((frame % total_frames) + total_frames)
        % total_frames;

    const int frame_col = frame % cols;
    const int frame_row = frame / cols;

    // INSTANCE_CUSTOM = (col, row, cols, rows)
    dst[8]  = static_cast<float>(frame_col);
    dst[9]  = static_cast<float>(frame_row);
    dst[10] = static_cast<float>(cols);
    dst[11] = static_cast<float>(rows);
}


godot::Dictionary
GodotSimulation::getEntityRenderBuffers() const
{
    godot::Dictionary result;

    const auto& entities = world_grid_.getEntities();

    const bool debug_enabled = debug_enabled_;


    godot::PackedFloat32Array debug_buffer;
    float* debug_dst = nullptr;
    size_t debug_index = 0;

    float debug_min_x = std::numeric_limits<float>::max();
    float debug_min_y = std::numeric_limits<float>::max();
    float debug_max_x = std::numeric_limits<float>::lowest();
    float debug_max_y = std::numeric_limits<float>::lowest();

    if (debug_enabled && !entities.empty())
    {
        debug_buffer.resize(entities.size() * 12);
        debug_dst = debug_buffer.ptrw();
    }
    const float MARGIN =
        GameSettings::Instance().rendering.entity_culling_margin;

    std::unordered_map<
        std::string,
        std::vector<const Entity*>
            > groups;

    // Group entities by type and animation state.
    for (const auto& [uid, entity] : entities)
    {
        const auto& et = entity.getType();
        const auto& s = entity.getEntityState();

        const std::string key =
            std::to_string(et->entityTypeID) +
            "_" + entity.getState();

        groups[key].push_back(&entity);
        if (debug_dst)
        {
            const float x = s.x_smooth;
            const float y = s.y_smooth;
            const float w = static_cast<float>(et->width);
            const float h = static_cast<float>(et->height);

            float* dst = debug_dst + debug_index * 12;
            ++debug_index;

            // Physical hitbox transform (centered 1x1 quad)
            dst[0] = w;
            dst[1] = 0.0f;
            dst[2] = 0.0f;
            dst[3] = x + w * 0.5f;

            dst[4] = 0.0f;
            dst[5] = -h;
            dst[6] = 0.0f;
            dst[7] = y + 1.0f - h * 0.5f;

            // Red, semi-transparent hitbox
            dst[8]  = 1.0f;
            dst[9]  = 0.0f;
            dst[10] = 0.0f;
            dst[11] = 0.25f;

            debug_min_x = std::min(debug_min_x, x);
            debug_min_y = std::min(debug_min_y, y + 1.0f - h);
            debug_max_x = std::max(debug_max_x, x + w);
            debug_max_y = std::max(debug_max_y, y + 1.0f);
        }
    }

    for (const auto& [key, group] : groups)
    {
        const godot::String godot_key(key.c_str());

        if (!entity_render_configs_.has(godot_key))
            continue;

        const godot::Dictionary config =
            entity_render_configs_[godot_key];

        const int64_t count =
            static_cast<int64_t>(group.size());

        godot::PackedFloat32Array buffer;
        buffer.resize(count * 12);

        float* dst = buffer.ptrw();

        float min_x = std::numeric_limits<float>::max();
        float min_y = std::numeric_limits<float>::max();
        float max_x = std::numeric_limits<float>::lowest();
        float max_y = std::numeric_limits<float>::lowest();

        for (int64_t i = 0; i < count; ++i)
        {
            float* instance = dst + i * 12;

            writeEntityInstance(
                    instance,
                    *group[i],
                    config
                    );

            // Packed Transform2D:
            // [0] = scale X
            // [5] = scale Y
            // [3] = translation X
            // [7] = translation Y

            // Assumes the mesh is a centered 1x1 quad.
            const float half_w =
                std::abs(instance[0]) * 0.5f;

            const float half_h =
                std::abs(instance[5]) * 0.5f;

            const float x = instance[3];
            const float y = instance[7];

            min_x = std::min(min_x, x - half_w);
            max_x = std::max(max_x, x + half_w);

            min_y = std::min(min_y, y - half_h);
            max_y = std::max(max_y, y + half_h);
        }


        godot::AABB bounds(
                godot::Vector3(
                    min_x - MARGIN,
                    min_y - MARGIN,
                    -1.0f
                    ),
                godot::Vector3(
                    max_x - min_x + MARGIN * 2.0f,
                    max_y - min_y + MARGIN * 2.0f,
                    2.0f
                    )
                );

        godot::Dictionary group_data;
        group_data["buffer"] = buffer;
        group_data["aabb"] = bounds;

        result[godot_key] = group_data;
    }

    if (debug_dst)
    {
        constexpr float MARGIN = 2.0f;

        godot::Dictionary debug_data;

        debug_data["buffer"] = debug_buffer;

        debug_data["aabb"] = godot::AABB(
                godot::Vector3(
                    debug_min_x - MARGIN,
                    debug_min_y - MARGIN,
                    -1.0f
                    ),
                godot::Vector3(
                    debug_max_x - debug_min_x + 2.0f * MARGIN,
                    debug_max_y - debug_min_y + 2.0f * MARGIN,
                    2.0f
                    )
                );

        result["__debug"] = debug_data;
    }
    return result;
}

void GodotSimulation::_process(double delta)
{
    using Clock = std::chrono::steady_clock;
    const auto& perf = GameSettings::Instance().performance;
    const bool profiling_enabled = perf.profiling_enabled;

    static double simulation_total = 0.0;
    static double dictionary_total = 0.0;
    static double signal_total = 0.0;
    static int samples = 0;

    const auto t0 = profiling_enabled
        ? Clock::now() : Clock::time_point{};

    uint32_t flags = world_grid_.tick(delta);
    /*
       const auto s = world_grid_.getBucketStats();
       godot::String tmp = godot::String("flags={0} tick_ents={1} map_ents={2} buckets={3} split={4} max={5} active={6}")
       .format(godot::Array::make((int64_t)flags, (int64_t)s.tick_entities, (int64_t)s.entities_map,
       (int64_t)s.buckets, (int64_t)s.split_buckets, (int64_t)s.max_in_bucket, s.active));
       emit_signal("test_signal_event", tmp);
       */


    const auto t1 = profiling_enabled
        ? Clock::now() : Clock::time_point{};

    if (flags & TickFlags::MESH_UPDATE)
    {
        update_godot_mesh_signal();
    }

    const bool show_buckets = debug_enabled_ && (flags & TickFlags::ENTITY_BUCKET_UPDATE) != 0;
    if (show_buckets)
    {

        const std::unordered_map<Coord, Bucket, CoordHash>& buckets = world_grid_.getBuckets();

        godot::Array data;
        for (const auto& [c, b] : buckets)
        {
            if (b.entities.empty() && !b.split) continue;

            const float size = WorldGrid::BASE_CELL * static_cast<float>(1 << c.level);

            godot::Dictionary bucket;
            bucket["rect"]  = godot::Rect2(c.x * size, c.y * size, size, size);
            bucket["level"] = c.level;
            bucket["count"] = static_cast<int64_t>(b.entities.size());
            bucket["split"] = b.split;
            data.push_back(bucket);

        }
        emit_signal("bucket_debug_event", data);
    }
    else if (bucket_debug_was_active_)
    {
        emit_signal("bucket_debug_event", godot::Array());   // clears the overlay
    }
    bucket_debug_was_active_ = show_buckets;


    const auto t2 = profiling_enabled
        ? Clock::now() : Clock::time_point{};

    if (flags & TickFlags::ENTITY_UPDATE)
    {
        godot::Dictionary data =
            getEntityRenderBuffers();


        const auto t3 = profiling_enabled
            ? Clock::now() : Clock::time_point{};

        emit_signal("update_entities_event", data);
        if(profiling_enabled)
        {

            const auto t4 = profiling_enabled
                ? Clock::now() : Clock::time_point{};

            auto ms = [](auto a, auto b)
            {
                return std::chrono::duration<double, std::milli>(
                        b - a
                        ).count();
            };

            simulation_total += ms(t0, t1);
            dictionary_total += ms(t2, t3);
            signal_total += ms(t3, t4);

            ++samples;

            if (samples >= perf.profiling_sample_count)
            {
                emit_signal(
                        "test_signal_event",
                        godot::vformat(
                            "--- Entity Performance ---\n"
                            "WorldGrid tick: %.3f ms\n"
                            "Render buffer creation: %.3f ms\n"
                            "Signal + GDScript: %.3f ms",
                            simulation_total / samples,
                            dictionary_total / samples,
                            signal_total / samples
                            )
                        );

                simulation_total = 0.0;
                dictionary_total = 0.0;
                signal_total = 0.0;
                samples = 0;
            }
        }


    }


}
godot::Dictionary
GodotSimulation::getEntityTransformsForRendering() const
{
    godot::Dictionary batch_data;

    const auto& entities = world_grid_.getEntities();

    for (const auto& [uID, entity] : entities)
    {
        const auto& et = entity.getType();
        const auto& s = entity.getEntityState();

        godot::Dictionary pos_dict;

        pos_dict["x_smooth"] = s.x_smooth;
        pos_dict["y_smooth"] = s.y_smooth;

        pos_dict["entityTypeID"] = et->entityTypeID;

        pos_dict["width"] = et->width;
        pos_dict["height"] = et->height;

        pos_dict["state"] =
            entity.getState().c_str();

        pos_dict["animPhase"] =
            entity.getAnimProgress();

        pos_dict["facingRight"] =
            entity.isFacingRight();

        batch_data[uID] = pos_dict;
    }

    return batch_data;
}

namespace
{
    std::string toStdString(const godot::String& str)
    {
        return std::string(str.utf8().get_data());
    }

    double readNumber(
            const godot::Variant& value,
            double fallback
            )
    {
        if (value.get_type() == godot::Variant::INT ||
                value.get_type() == godot::Variant::FLOAT)
        {
            return static_cast<double>(value);
        }

        return fallback;
    }

    double readNumber(
            const godot::Dictionary& dict,
            const char* key,
            double fallback
            )
    {
        return readNumber(dict.get(key, fallback), fallback);
    }

    Vec2 readVec2(
            const godot::Variant& value,
            Vec2 fallback
            )
    {
        // Godot Vector2
        if (value.get_type() == godot::Variant::VECTOR2)
        {
            godot::Vector2 v = value;
            return Vec2{v.x, v.y};
        }

        // JSON object: {"x": 320, "y": 10}
        if (value.get_type() == godot::Variant::DICTIONARY)
        {
            godot::Dictionary d = value;

            return Vec2{
                static_cast<float>(
                        readNumber(d, "x", fallback.x)
                        ),
                    static_cast<float>(
                            readNumber(d, "y", fallback.y)
                            )
            };
        }

        // JSON array: [320, 10]
        if (value.get_type() == godot::Variant::ARRAY)
        {
            godot::Array a = value;

            if (a.size() >= 2)
            {
                return Vec2{
                    static_cast<float>(
                            readNumber(a[0], fallback.x)
                            ),
                        static_cast<float>(
                                readNumber(a[1], fallback.y)
                                )
                };
            }
        }

        return fallback;
    }
}
void GodotSimulation::createPlayer(godot::Dictionary data)
{
    PlayerSettings settings;

    // General
    if (data.has("name"))
    {
        godot::String name = data["name"];
        settings.name = toStdString(name);
    }

    settings.spawnPosition = readVec2(
            data.get("spawnPosition", godot::Variant()),
            settings.spawnPosition
            );
    // player starting inv
    godot::Variant inv_value = data.get("startingInventory", godot::Array());
    if (inv_value.get_type() == godot::Variant::ARRAY)
    {
        godot::Array entries = inv_value;
        for (int i = 0; i < entries.size(); ++i)
        {
            if (entries[i].get_type() != godot::Variant::DICTIONARY) continue;
            godot::Dictionary e = entries[i];

            auto readUInt = [&](const char* key, double fallback, double max) -> double
            {
                const double v = readNumber(e.get(key, fallback), fallback);
                const bool ok = std::isfinite(v) && v >= 0.0 && v < max && std::floor(v) == v;
                return ok ? v : -1.0;
            };

            const double slot = readUInt("slot", -1.0, 100000);
            const double id   = readUInt("id",   -1.0, 10000);
            if (slot < 0 || id <= 0) continue;           // slot and id are required; id 0 is "empty"

            const double count = readUInt("count", 1.0, 1000000);
            const double dur   = readUInt("durability", -1.0, 1000000000);
            const double uid   = readUInt("uid", 0.0, 9007199254740992.0);

            StartingSlot s;
            s.slot             = static_cast<size_t>(slot);
            s.stack.item_id    = static_cast<uint32_t>(id);
            s.stack.count      = count < 1 ? 1u : static_cast<uint32_t>(count);
            s.stack.durability = dur < 0 ? UINT32_MAX : static_cast<uint32_t>(dur);
            s.stack.instance_uid = static_cast<uint64_t>(uid < 0 ? 0 : uid);
            settings.startingInventory.push_back(s);
        }
    }

    // Health
    settings.maxHealth = readNumber(
            data, "maxHealth", settings.maxHealth
            );

    // Movement
    settings.maxMoveSpeed = readNumber(
            data, "maxMoveSpeed", settings.maxMoveSpeed
            );

    settings.jumpSpeed = readNumber(
            data, "jumpSpeed", settings.jumpSpeed
            );

    settings.maxFallSpeed = readNumber(
            data, "maxFallSpeed", settings.maxFallSpeed
            );

    // Physics
    settings.size = readVec2(
            data.get("size", godot::Variant()),
            settings.size
            );

    settings.gravity = readNumber(
            data, "gravity", settings.gravity
            );



    // Sprite settings
    godot::Variant sprites_value = data.get(
            "sprites", godot::Dictionary()
            );

    if (sprites_value.get_type() == godot::Variant::DICTIONARY)
    {
        godot::Dictionary sprites = sprites_value;
        godot::Array states = sprites.keys();

        for (int i = 0; i < states.size(); ++i)
        {
            godot::Variant key = states[i];

            if (key.get_type() != godot::Variant::STRING)
                continue;

            godot::String state_name = key;

            godot::Variant sprite_value = sprites[key];

            if (sprite_value.get_type() != godot::Variant::DICTIONARY)
                continue;

            godot::Dictionary sprite_data = sprite_value;

            PlayerSpriteSettings sprite;

            godot::Variant filename_value = sprite_data.get(
                    "filename", godot::String("")
                    );

            if (filename_value.get_type() != godot::Variant::STRING)
                continue;

            godot::String filename = filename_value;
            sprite.filename = toStdString(filename);

            sprite.columns = std::max(
                    1,
                    static_cast<int>(
                        readNumber(sprite_data, "columns", 1)
                        )
                    );

            sprite.rows = std::max(
                    1,
                    static_cast<int>(
                        readNumber(sprite_data, "rows", 1)
                        )
                    );

            sprite.animationSpeed = readNumber(
                    sprite_data, "animationSpeed", 1.0
                    );

            godot::Variant hitboxes_value = sprite_data.get("hitbox", godot::Array());

            if (hitboxes_value.get_type() == godot::Variant::ARRAY)
            {
                godot::Array hitboxes = hitboxes_value;
                const int frame_count = sprite.columns * sprite.rows;

                for (int j =0; j < hitboxes.size(); j ++)
                {
                    if (hitboxes[j].get_type() != godot::Variant::DICTIONARY)
                    {
                        continue;
                    }

                    godot::Dictionary entry = hitboxes[j];
                    const int frame = static_cast<int>(readNumber(entry, "frame", -1));

                    if (frame < 0 || frame >= frame_count)
                    {
                        continue;
                    }

                    const Vec2 size = readVec2(
                            entry.get("size", godot::Variant()), Vec2{1.f, 1.f}
                            );
                    const Vec2 offset = readVec2(
                            entry.get("offset_r", godot::Variant()), Vec2{}
                            );

                    if (size.x <= 0.f || size.y <= 0.f)
                    {
                        continue;
                    }

                    sprite.frameHitboxes[frame].push_back(
                            AttackHitboxData{offset.x, offset.y, size.x, size.y}
                            );


                }
            }


            settings.sprites.emplace(
                    toStdString(state_name),
                    std::move(sprite)
                    );
        }
    }

    // Create player
    world_grid_.createPlayer(std::move(settings));
}
void GodotSimulation::updatePlayerPosition(float x, float y) {
    world_grid_.updatePlayerPosition(x, y);
}
void GodotSimulation::movePlayer(Vector2 input, bool jump_pressed, double deltaTime) 
{
    world_grid_.movePlayer(Vec2{input.x, input.y}, jump_pressed, deltaTime);
}
void GodotSimulation::processPlayerInputs(const godot::Dictionary& input)
{
    PlayerInput pi{};

    // Variables
    pi.deltaTime = static_cast<double>(
            input.get("deltaTime", 0.0)
            );

    godot::Vector2 movement = input.get("moveInput", godot::Vector2(0, 0));

    pi.moveInput = Vec2{
        movement.x,
            movement.y
    };

    pi.selectedHotbarSlot = static_cast<int>(
            input.get("selectedHotbarSlot", -1)
            );

    pi.hasJumpInput = static_cast<bool>(
            input.get("hasJumpInput", false)
            );

    // Checks
    pi.hasMoveInput = static_cast<bool>(
            input.get("hasMoveInput", false)
            );

    pi.hasPrimaryAttackInput = static_cast<bool>(
            input.get("hasPrimaryAttackInput", false)
            );

    pi.hasSecondaryAttackInput = static_cast<bool>(
            input.get("hasSecondaryAttackInput", false)
            );

    pi.swappedHotbar = static_cast<bool>(
            input.get("swappedHotbar", false)
            );

    // Pass to WorldGrid
    world_grid_.processPlayerInputs(pi);
}

godot::Dictionary GodotSimulation::getPlayerData() const
{
    godot::Dictionary data;

    const auto& player = world_grid_.getPlayer();

    const Vec2& pos = player.getPosition();
    const Vec2& vel = player.getVelocity();
    const Vec2& size = player.getSize();

    // Position
    data["x_smooth"] = pos.x;
    data["y_smooth"] = pos.y;

    // Dimensions
    data["width"] = size.x;
    data["height"] = size.y;

    // Velocity
    data["velocity_x"] = vel.x;
    data["velocity_y"] = vel.y;

    // Physics
    data["isGrounded"] = player.isGrounded();

    // Health
    data["currentHealth"] = player.getCurrentHealth();
    data["maxHealth"] = player.getMaxHealth();

    // Movement
    data["currentMoveSpeed"] = player.getCurrentMoveSpeed();
    data["maxMoveSpeed"] = player.getMaxMoveSpeed();

    // Rendering
    data["sprite"] = player.getSprite().c_str();
    data["state"] = player.getState().c_str();
    data["animPhase"] = player.getAnimProgress();
    data["facingRight"] = player.isFacingRight();
    const ItemAnimation* attack_animation = player.getActiveAttackAnimation(world_grid_.getItemRegistry());
    data["attackAnimationSource"] = attack_animation ? godot::String(attack_animation->source.c_str()) : godot::String("");
    data["attackAnimationClip"] = attack_animation ? godot::String(attack_animation->clip.c_str()) : godot::String("");

    godot::Array attackHitboxes;

    const auto &registry = world_grid_.getItemRegistry();

    for (const AttackHitBoxBounds& hitbox : player.getAttackHitboxBounds(registry))
    {
        godot::Dictionary bounds;

        bounds["bottomLeft"] = godot::Vector2(
                hitbox.bottomLeft.x,
                hitbox.bottomLeft.y);

        bounds["topRight"] = godot::Vector2(
                hitbox.topRight.x,
                hitbox.topRight.y);

        bounds["center"] = godot::Vector2(
                hitbox.center.x,
                hitbox.center.y);
        bounds["size"] = godot::Vector2(hitbox.size.x, hitbox.size.y);
        bounds["angle_deg"] = godot::Variant(hitbox.angle_deg);

        attackHitboxes.append(bounds);
    }

    data["attackHitboxActive"] = player.hasAttackHitboxBounds(registry);
    data["attackHitboxes"] = attackHitboxes;
    // Equipped weapon
    const uint32_t equipped_id = player.getEquippedItemId(registry);

    data["equippedItemId"] = static_cast<int64_t>(equipped_id);

    // Default weapon rendering properties
    data["weaponModel"] = godot::String("");
    data["weaponPositionOffset"] = godot::Vector3(0.f, 0.f, 0.f);
    data["weaponRotationOffset"] = godot::Vector3(0.f, 0.f, 0.f);
    data["weaponScale"] = 1.f;

    const auto item = registry.find(equipped_id);

    if (item != registry.end() && item->second.weapon.has_value())
    {
        const WeaponInfo& weapon = item->second.weapon.value();

        data["weaponModel"] = godot::String(weapon.model.c_str());

        data["weaponPositionOffset"] = godot::Vector3(
                weapon.position_offset[0],
                weapon.position_offset[1],
                weapon.position_offset[2]
                );

        data["weaponRotationOffset"] = godot::Vector3(
                weapon.rotation_offset[0],
                weapon.rotation_offset[1],
                weapon.rotation_offset[2]
                );

        data["weaponScale"] = weapon.scale;
    }



    return data;
}


void GodotSimulation::createWorld(int world_x, int world_y, int g_size, float threshold)
{

    world_grid_ = WorldGrid(); 
    world_grid_.init(world_x, world_y, g_size,threshold );

}

godot::Dictionary GodotSimulation::getStructureRegistry() const {
    godot::Dictionary registry_dict;
    auto const& sr = world_grid_.getStructureRegistry();

    for (auto it = sr.begin(); it != sr.end(); ++it) {
        auto const& st = it->second.getTemplate();

        godot::Dictionary st_dict;
        st_dict["id"] = st.structureID;
        st_dict["width"] = st.x_width;
        st_dict["height"] = st.y_width;
        st_dict["can_tick"] = st.canTick;
        st_dict["processing_time"] = st.processing_time;
        st_dict["isBuilding"] = st.isBuilding;
        st_dict["blockType"] = st.blockType;
        st_dict["sprite"] = godot::String(st.sprite.c_str());
        godot::Array input_arr;
        godot::Array output_arr;
        for (const auto& ri : st.resource_input) {
            godot::Dictionary req;
            req["objectID"] = ri.rID;
            req["count"] = ri.count;
            input_arr.append(req);
        }
        st_dict["resource_input"] = input_arr;
        for (const auto& ro : st.resource_output) {
            godot::Dictionary req;
            req["objectID"] = ro.rID;
            req["count"] = ro.count;
            output_arr.append(req);
        }
        st_dict["resource_output"] = output_arr;

        // Use the structure ID as the dictionary key
        registry_dict[st.structureID] = st_dict;
    }

    return registry_dict;
}
godot::Dictionary GodotSimulation::getEntityRegistry() const {
    godot::Dictionary registry_dict;
    auto const& er = world_grid_.getEntityRegistry(); // Or entity_registry_, depending on where it's stored

    for (auto it = er.begin(); it != er.end(); ++it) {
        auto const& et = it->second;

        godot::Dictionary et_dict;
        et_dict["entityTypeID"] = et->entityTypeID;
        et_dict["name"] = godot::String(et->name.c_str());
        et_dict["sprite"] = godot::String(et->sprite.c_str());
        et_dict["entity_class"] = godot::String(et->entity_class.c_str());
        et_dict["behavior_type"] = godot::String(et->behavior_type.c_str());
        et_dict["max_health"] = et->max_health;
        et_dict["move_speed"] = et->move_speed;
        et_dict["is_pickupable"] = et->is_pickupable;
        et_dict["width"] = et->width;
        et_dict["height"] = et->height;

        // Serialize attack patterns
        godot::Array patterns_arr;
        for (const auto& ap : et->attack_patterns) {
            godot::Dictionary ap_dict;
            ap_dict["name"] = godot::String(ap.name.c_str());

            godot::Array attacks_arr;
            for (const auto& atk : ap.attacks) {
                godot::Dictionary atk_dict;
                atk_dict["name"] = godot::String(atk.name.c_str());
                atk_dict["damage"] = atk.damage;
                atk_dict["range"] = atk.range;

                // Convert attack_type enum to string for Godot readability
                const char* at_str = "DIRECT";
                switch (atk.at) {
                    case DIRECT: at_str = "DIRECT"; break;
                    case ARC:    at_str = "ARC"; break;
                    case LINE:   at_str = "LINE"; break;
                    case AEO:    at_str = "AEO"; break;
                    case HEAL:   at_str = "HEAL"; break;
                }
                atk_dict["attack_type"] = godot::String(at_str);
                atk_dict["cooldownBeforeNextAttack"] = atk.cooldownBeforeNextAttack;

                attacks_arr.append(atk_dict);
            }
            ap_dict["attacks"] = attacks_arr;
            patterns_arr.append(ap_dict);
        }
        et_dict["attack_patterns"] = patterns_arr;

        // Use the entityTypeID as the dictionary key
        registry_dict[et->entityTypeID] = et_dict;
    }

    return registry_dict;
}

auto build_mesh_dict = [](const MeshData& mesh_data) -> Dictionary {
    PackedVector2Array vertices;
    PackedVector2Array uvs;
    PackedInt32Array indices;
    PackedInt32Array type_ids;
    PackedColorArray colors;

    vertices.resize(static_cast<int64_t>(mesh_data.vertices.size()));
    uvs.resize(static_cast<int64_t>(mesh_data.vertices.size()));
    indices.resize(static_cast<int64_t>(mesh_data.indices.size()));
    type_ids.resize(static_cast<int64_t>(mesh_data.vertices.size()));
    colors.resize(static_cast<int64_t>(mesh_data.vertices.size()));

    for (size_t i = 0; i < mesh_data.vertices.size(); ++i) {
        const auto& vertex = mesh_data.vertices[i];

        vertices[static_cast<int32_t>(i)] =
            Vector2(vertex.position.x, vertex.position.y);

        uvs[static_cast<int32_t>(i)] =
            Vector2(vertex.uv.x, vertex.uv.y);

        type_ids[static_cast<int32_t>(i)] =
            static_cast<int32_t>(vertex.type_id);

        colors[static_cast<int32_t>(i)] = Color(
                vertex.weights.x,
                vertex.weights.y,
                static_cast<float>(vertex.type_id),
                static_cast<float>(vertex.other_type_id)
                );
    }

    for (size_t i = 0; i < mesh_data.indices.size(); ++i) {
        indices[static_cast<int32_t>(i)] =
            static_cast<int32_t>(mesh_data.indices[i]);
    }

    Dictionary dict;
    dict["vertices"] = vertices;
    dict["colors"] = colors;
    dict["uvs"] = uvs;
    dict["indices"] = indices;
    dict["type_ids"] = type_ids;
    return dict;
};

Dictionary GodotSimulation::getMeshData()
{
    Dictionary chunk_map;
    const auto& all_native_meshes = world_grid_.getMeshData();
    int num_chunk_x = world_grid_.get_num_chunk_x();

    for (size_t chunk_idx = 0; chunk_idx < all_native_meshes.size(); chunk_idx++) {
        Vector2i key(static_cast<int>(chunk_idx) % num_chunk_x, static_cast<int>(chunk_idx) / num_chunk_x);

        const ChunkMeshData& chunk_data = all_native_meshes[chunk_idx];
        Dictionary chunk_dict;
        chunk_dict["terrain"] = build_mesh_dict(chunk_data.terrain_mesh);
        chunk_dict["structure"] = build_mesh_dict(chunk_data.structure_mesh);

        chunk_map[key] = chunk_dict;
    }

    return chunk_map;
}

Array GodotSimulation::updateMeshData()
{
    Array updated_chunks;
    auto updated_native_meshes = world_grid_.updateMesh();

    for (const auto& item : updated_native_meshes) {
        const std::array<int, 2>& coords = item.first;
        const ChunkMeshData& chunk_data = item.second;

        Dictionary chunk_dict;
        chunk_dict["chunk_pos"] = Vector2i(coords[0], coords[1]);
        chunk_dict["terrain"] = build_mesh_dict(chunk_data.terrain_mesh);
        chunk_dict["structure"] = build_mesh_dict(chunk_data.structure_mesh);

        updated_chunks.append(chunk_dict);
    }

    return updated_chunks;
}

void GodotSimulation::setDensity(int x, int y, float radius, float strength, uint16_t type_id)
{
    world_grid_.set_density(x,y,radius, strength, type_id);
}

void GodotSimulation::fillCell(int x, int y, uint16_t type_id, bool negativeFill)
{
    world_grid_.fill_cell(x,y, type_id, negativeFill);
}


void GodotSimulation::placeStructure(int x, int y, int structureID)
{
    world_grid_.placeStructure(x,y,structureID);
}


void GodotSimulation::placeEntity(int x, int y, int entityID)
{
    world_grid_.placeEntity(x,y, entityID);
}
void GodotSimulation::selectStructure(int x, int y)
{
    struct_template st = world_grid_.selectStructure(x,y);

    godot::String dump = "--- Selected Structure Dump ---\n";

    char buffer[256];

    snprintf(buffer, sizeof(buffer), "ID: %u | Size: %dx%d | Tick: %s | Time: %.1f | Type: %s\n",
            st.structureID, st.x_width, st.y_width, 
            (st.canTick ? "yes" : "no"), st.processing_time,
            (st.isBuilding ? "Building": "Block"));

    dump += godot::String(buffer);
    trigger_test_signal(dump);

} 

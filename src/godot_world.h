

// exposes world to ClassDB bindings to GDScript
// translate raw cpp into godot resources

#ifndef GODOT_WORLD_H
#define GODOT_WORLD_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/array.hpp>
#include <vector>

#include "world_grid.h" // Includes pure C++ header

namespace godot {

class GodotSimulation : public Node {
    GDCLASS(GodotSimulation, Node)

private:
    WorldGrid world_grid_; // Holds your pure C++ object
    godot::Dictionary entity_render_configs_;
    bool bucket_debug_was_active_ = false; // temporary
    bool debug_enabled_ = false;

protected:
    static void _bind_methods();

public:
    GodotSimulation();
    ~GodotSimulation();

    void setDebugEnabled(bool enabled) {debug_enabled_ = enabled;}

    void _process(double delta) override;
    
    // Exposed wrapper methods
    void createWorld(int world_x, int world_y, int g_size, float threshold);
    Dictionary getMeshData();
    Array updateMeshData();
    void setDensity(int x, int y, float radius, float strength, uint16_t type_id);
    void fillCell(int x,int y, uint16_t type_id, bool negativeFill =false);
    void trigger_test_signal(const godot::String &msg);
    void update_godot_mesh_signal();
    Dictionary getStructureRegistry() const;
    Dictionary getEntityRegistry() const;
    void placeStructure(int x, int y, int structureID);
    void placeEntity(int x, int y, int entityID);
    void selectStructure(int x, int y);
    Vector2 resolveCollision(Vector2 current_pos, Vector2 velocity, float width, float height, double delta);
    void updatePlayerPosition(float x, float y);

    void movePlayer(Vector2 input, bool jump_pressed, double deltaTime);
    void processPlayerInputs(const godot::Dictionary& input);

    godot::Dictionary getPlayerData() const;

    Dictionary getEntityTransformsForRendering() const;
    void createPlayer(godot::Dictionary ps);
    void setEntityRenderConfigs(const godot::Dictionary& configs);

    godot::Dictionary getEntityRenderBuffers() const;

    godot::Dictionary getWorldDefaults() const;

    godot::Dictionary getItemRegistry() const;

};

} // namespace godot

#endif

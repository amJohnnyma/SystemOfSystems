#include "entity.h"
#include "math_types.h"
#include "world_types.h"
#include <random>

void Entity::on_tick(EntityTickContext etx)
{
    const float dt = static_cast<float>(etx.deltaTime);

    if (dt <= 0.0f)
        return;

    // 1. Construct movement state
    MovementState motion;

    motion.position = {
        s_.x_smooth,
        s_.y_smooth
    };

    motion.velocity = s_.velocity;

    motion.size = {
        static_cast<float>(type_->width),
        static_cast<float>(type_->height)
    };

    motion.isGrounded = s_.grounded;
    
    motion.maxStepHeight = 1.0f;

    // 2. Set movement target (temporary: player)
    Vec2 target = etx.playerPos;

    // Determine desired horizontal velocity
    EntityMovementManager::moveTowards(
        motion,
        target,
        s_.move_speed,
        dt
    );

    // 3. Apply gravity
    EntityMovementManager::applyGravity(
        motion,        
        type_->gravity,
        type_->maxFallSpeed, // Temporary max fall speed
        dt
    );

    // 4. Build world context
    MovementWorld world{
        etx.world_cells,
        etx.world_x,
        etx.world_y,
        etx.threshold
    };

    // 5. Resolve collision and movement
    MovementResult result =
        EntityMovementManager::resolve(
            motion,
            world,
            dt
        );

    // 6. Apply movement result
    s_.x_smooth = result.state.position.x;
    s_.y_smooth = result.state.position.y;

    s_.velocity = result.state.velocity;
    s_.grounded = result.state.isGrounded;

    // Update integer origins for rendering / other systems
   // alignPosition();

    // 7. Handle collision behavior
    // Preserve previous automatic wall-jump behavior.
    if (result.hitWall && s_.grounded)
    {
        s_.velocity.y = -type_->jumpStrength;
        s_.grounded = false;
    }

    // 8. Update facing direction
    if (s_.velocity.x > 0.001f)
    {
        s_.facingRight = true;
    }
    else if (s_.velocity.x < -0.001f)
    {
        s_.facingRight = false;
    }

    // 9. Update animation state
    if (std::abs(s_.velocity.x) > 0.001f)
    {
        changeState("walk");
    }
    else
    {
        changeState("idle");
    }

    // 10. Animation progression
    auto it = type_->animations.find(s_.state);

    if (it != type_->animations.end())
    {
        const double animation_speed =
            it->second.animationSpeed;

        s_.animationProgress +=
            etx.deltaTime * animation_speed;

        if (s_.animationProgress >= 1.0)
        {
            s_.animationProgress =
                std::fmod(s_.animationProgress, 1.0);
        }
    }
}

void Entity::changeState(std::string new_state) 
{
    if (s_.state != new_state) 
    {
        s_.state = new_state;
        s_.animationProgress = 0.0; // Only reset when transitioning to a different state!
    }
}


void Entity::do_attack()
{
}

std::size_t Entity::getMemoryUsage() const
{
    std::size_t bytes = sizeof(*this);

    /*
    // Memory owned by entity_template
    bytes += MemoryUsage::dynamic(type_);

    // Entity-specific animation state string
    bytes += MemoryUsage::heap(s_);

    */
    return bytes;
}

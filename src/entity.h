#ifndef ENTITY_H
#define ENTITY_H


#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <iostream>
#include <algorithm>
#include "world_types.h"
#include "entity_movement_manager.h"
//#include "memory_usage.h"

struct EntityBounds {float min_x, min_y, max_x, max_y;};



class Entity
{
    private:
        //entity_template et_;
        std::shared_ptr<const EntityType> type_;
        EntityState s_;



    public:
        Entity(std::shared_ptr<const EntityType> t) : type_(std::move(t)) 
    {
        s_.health = type_->max_health;
        s_.move_speed = type_->move_speed;

    }
        ~Entity() = default;
        void on_tick(EntityTickContext etx);
        void do_attack(); // cycles attack patterns, changes which attack pattern to follow
        const std::shared_ptr<const EntityType> getType() const {return type_;}
        //void alignPosition();
        std::string getState() const {return s_.state;}
        const EntityState getEntityState() const {return s_;}
        double getAnimProgress() const {return s_.animationProgress;}
        bool isFacingRight() const {return s_.facingRight;}
        void changeState(std::string state); 
        std::size_t getMemoryUsage() const;
        HitResult takeHit() {return HitResult::Killed;}

        EntityBounds getBounds() const
        {
            const float w = static_cast<float>(type_->width);
            const float h = static_cast<float>(type_->height);
            return { s_.x_smooth,     s_.y_smooth + 1.0f - h,
                s_.x_smooth + w, s_.y_smooth + 1.0f };   // min_x, min_y, max_x, max_y
        }

        void setInstanceID(int id)
        {
            s_.instanceID = id;
        }
        void setSmoothPos(const Vec2 pos)
        {
            s_.x_smooth = pos.x;
            s_.y_smooth = pos.y;
        }


};

#endif

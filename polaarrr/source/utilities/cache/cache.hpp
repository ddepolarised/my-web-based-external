#pragma once

#include <chrono>
#include <engine/engine.hpp>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

namespace cache
{
    struct entity_bone_t
    {
        std::string name;
        engine::primitive_t prim;
    };

    struct entity_t
    {
        std::string name;
        entity_bone_t root;
        std::vector< entity_bone_t > bones;
        std::uint64_t humanoid = 0;
        float health = 0.0f;
        float max_health = 100.0f;
        float distance = 0.0f;
        bool self = false;

        
        math::vector3 velocity{ 0.0f, 0.0f, 0.0f };
        math::vector3 previous_pos{ 0.0f, 0.0f, 0.0f };
        std::chrono::steady_clock::time_point previous_time{ };
    };

    struct humanoid_t
    {
        std::uint8_t pad_0[ Offsets::Humanoid::Health ];
        float health;
        std::uint8_t pad_1[ Offsets::Humanoid::MaxHealth - ( Offsets::Humanoid::Health + 4 ) ];
        float max_health;
    };

    inline std::mutex mutex;
    inline std::vector< entity_t > identities;

    inline std::shared_mutex shared_mutex;
    inline std::vector< entity_t > entities;

    void update_identities( );
    void update_entity( entity_t& entity );
    void update_entities( );

    std::vector< entity_t > get_entities( );
}  

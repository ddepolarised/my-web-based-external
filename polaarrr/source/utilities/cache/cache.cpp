#include "cache.hpp"

#include <engine/initialize/initialize.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>

namespace
{
    int last_identity_count = -1;
    int last_entity_count = -1;

    bool is_body_part( const std::string& class_name )
    {
        return class_name == "Part" || class_name == "MeshPart" || class_name == "UnionOperation" ||
               class_name == "TrussPart" || class_name == "WedgePart" || class_name == "SpawnLocation" ||
               class_name == "Seat" || class_name == "VehicleSeat";
    }

    
    
    
    
    
    void collect_body_parts( const engine::instance_t& parent, std::vector< engine::instance_t >& out, int depth )
    {
        if ( depth > 6 || out.size( ) > 128 )
            return;

        for ( const auto& child : parent.get_children( ) )
        {
            if ( !g_memory->isv( child.address ) )
                continue;

            if ( is_body_part( child.get_class_name( ) ) )
                out.push_back( child );

            collect_body_parts( child, out, depth + 1 );
        }
    }
}

void cache::update_identities( )
{
    while ( task->run.load( ) )
    {
        if ( !engine::state.load( ) )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 500 ) );
            continue;
        }

        
        
        std::uint64_t players_address = 0;
        std::uint64_t local_player_address = 0;

        {
            std::lock_guard lock( globals->game_mutex );
            players_address = game->players.address;
            local_player_address = game->local_player.address;
        }

        if ( !g_memory->isv( players_address ) )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 500 ) );
            continue;
        }

        std::vector< entity_t > local_identities{ };

        const auto players = engine::instance_t( players_address ).get_children( );

        for ( const auto& player : players )
        {
            if ( !g_memory->isv( player.address ) )
                continue;

            auto character =
                engine::instance_t( g_memory->simple_read< std::uint64_t >( player.address + Offsets::Player::ModelInstance ) );
            if ( !g_memory->isv( character.address ) )
                continue;

            
            
            std::vector< engine::instance_t > body_parts;
            collect_body_parts( character, body_parts, 0 );

            if ( body_parts.empty( ) )
                continue;

            
            std::uint64_t humanoid_address = 0;
            for ( const auto& child : character.get_children( ) )
            {
                if ( child.get_class_name( ) == "Humanoid" )
                {
                    humanoid_address = child.address;
                    break;
                }
            }

            if ( !g_memory->isv( humanoid_address ) )
                continue;

            
            engine::instance_t root_part;
            for ( const auto& part : body_parts )
            {
                if ( part.get_name( ) == "HumanoidRootPart" )
                {
                    root_part = part;
                    break;
                }
            }

            if ( !g_memory->isv( root_part.address ) )
            {
                const auto root = g_memory->simple_read< std::uint64_t >( humanoid_address + Offsets::Humanoid::HumanoidRootPart );
                if ( g_memory->isv( root ) )
                    root_part = engine::instance_t( root );
            }

            if ( !g_memory->isv( root_part.address ) )
                continue;

            auto root_primitive =
                engine::primitive_t( g_memory->simple_read< std::uint64_t >( root_part.address + Offsets::BasePart::Primitive ) );
            if ( !g_memory->isv( root_primitive.address ) )
                continue;

            entity_t entity;
            entity.root.prim = root_primitive;
            entity.root.name = "HumanoidRootPart";
            entity.humanoid = humanoid_address;

            for ( const auto& part : body_parts )
            {
                auto primitive =
                    engine::primitive_t( g_memory->simple_read< std::uint64_t >( part.address + Offsets::BasePart::Primitive ) );
                if ( !g_memory->isv( primitive.address ) )
                    continue;

                entity_bone_t bone;
                bone.name = part.get_name( );
                bone.prim = primitive;

                entity.bones.emplace_back( bone );
            }

            if ( entity.bones.size( ) <= 1 )
                continue;

            entity.name = player.get_name( );

            auto humanoid_data = g_memory->simple_read< humanoid_t >( entity.humanoid );
            entity.health = humanoid_data.health;
            entity.max_health = humanoid_data.max_health;
            entity.self = player.address == local_player_address;

            
            {
                std::lock_guard lock( mutex );
                for ( const auto& existing : identities )
                {
                    if ( existing.humanoid == entity.humanoid )
                    {
                        entity.velocity = existing.velocity;
                        entity.previous_pos = existing.previous_pos;
                        entity.previous_time = existing.previous_time;
                        break;
                    }
                }
            }

            if ( !entity.previous_pos.valid( ) )
            {
                entity.previous_pos = entity.root.prim.object.pos;
                entity.previous_time = std::chrono::steady_clock::now( );
            }

            local_identities.emplace_back( entity );
        }

        int identity_count = 0;
        {
            std::lock_guard lock( mutex );
            identities.swap( local_identities );
            identity_count = static_cast< int >( identities.size( ) );
        }

        if ( identity_count != last_identity_count )
        {
            last_identity_count = identity_count;
            console::print( console::print_type_t::debug, "tracked %d player(s)\n", last_identity_count );
        }

        std::this_thread::sleep_for( std::chrono::milliseconds( 500 ) );
    }
}

void cache::update_entity( entity_t& entity )
{
    entity.root.prim.update( );

    auto humanoid_data = g_memory->simple_read< humanoid_t >( entity.humanoid );
    entity.health = humanoid_data.health;
    entity.max_health = humanoid_data.max_health;

    for ( auto& bone : entity.bones )
    {
        bone.prim.update( );
    }

    
    auto now = std::chrono::steady_clock::now( );
    float dt = std::chrono::duration< float >( now - entity.previous_time ).count( );

    math::vector3 current_pos = entity.root.prim.object.pos;

    if ( dt >= 0.005f && dt <= 0.5f && current_pos.valid( ) && entity.previous_pos.valid( ) )
    {
        math::vector3 delta = current_pos - entity.previous_pos;
        math::vector3 instant_vel = delta / dt;

        
        if ( instant_vel.length( ) < 250.0f )
        {
            entity.velocity = math::vector3::lerp( entity.velocity, instant_vel, 0.45f );
        }

        entity.previous_pos = current_pos;
        entity.previous_time = now;
    }
    else if ( dt > 0.5f || !entity.previous_pos.valid( ) )
    {
        entity.previous_pos = current_pos;
        entity.previous_time = now;
    }
}

void cache::update_entities( )
{
    while ( task->run.load( ) )
    {
        if ( !engine::state.load( ) )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
            continue;
        }

        {
            std::lock_guard lock( globals->game_mutex );
            game->visual_engine.update( );
        }

        
        {
            std::lock_guard lock( globals->game_mutex );
            const auto dims = game->visual_engine.object.dimensions;
            static float last_w = -1.0f, last_h = -1.0f;
            if ( dims.x != last_w || dims.y != last_h )
            {
                last_w = dims.x;
                last_h = dims.y;
                console::print( console::print_type_t::debug, "cache: visual_engine dims = %.0fx%.0f\n", dims.x, dims.y );
            }
        }

        std::vector< entity_t > snapshot;
        {
            std::lock_guard lock( mutex );
            snapshot = identities;
        }

        
        
        bool has_self = false;
        math::vector3 self_pos{ };

        for ( auto& entity : snapshot )
        {
            if ( !entity.self )
                continue;

            update_entity( entity );
            entity.distance = 0.f;
            self_pos = entity.root.prim.object.pos;
            has_self = self_pos.valid( );
            break;
        }

        for ( auto& entity : snapshot )
        {
            if ( entity.self )
            {
                entity.distance = 0.f;
                continue;
            }

            update_entity( entity );

            if ( has_self )
                entity.distance = ( self_pos - entity.root.prim.object.pos ).length( );
            else
                entity.distance = 0.f;
        }

        int entity_count = 0;
        {
            std::unique_lock lock( shared_mutex );
            entities.swap( snapshot );
            entity_count = static_cast< int >( entities.size( ) );
        }

        if ( entity_count != last_entity_count )
        {
            last_entity_count = entity_count;
            console::print( console::print_type_t::debug, "entity cache holds %d entr(ies)\n", last_entity_count );
        }

        std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
    }
}

std::vector< cache::entity_t > cache::get_entities( )
{
    std::shared_lock lock( shared_mutex );
    return std::vector< entity_t >( entities.begin( ), entities.end( ) );
}

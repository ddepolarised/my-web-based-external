#pragma once

#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <engine/structs/structs.hpp>
#include <memory/memory.hpp>
#include <vector>

namespace engine
{
    template< typename T >
    struct class_base_t
    {
        T object{ };
        std::uint64_t address = 0;

        class_base_t( ) = default;
        class_base_t( std::uint64_t address ) : address( address )
        {
            if ( g_memory->isv( address ) )
                object = g_memory->simple_read< T >( address );
            else
                std::memset( &object, 0, sizeof( T ) );
        }

        bool valid( ) const
        {
            return address != 0 && g_memory->isv( address );
        }

        void update( )
        {
            if ( !g_memory->isv( address ) )
            {
                std::memset( &object, 0, sizeof( T ) );
                return;
            }

            object = g_memory->simple_read< T >( address );
        }
    };

    template< typename T >
    std::size_t get_count( const std::uint64_t& first, const std::uint64_t& end )
    {
        return ( end - first ) / sizeof( T );
    }

    struct instance_t : class_base_t< structs::instance_base_t >
    {
        using class_base_t::class_base_t;

        std::vector< instance_t > get_children( ) const;

        std::string get_name( ) const;
        std::string get_class_name( ) const;

        instance_t find_first_child( std::string_view name ) const;
        instance_t find_first_child_of_class( std::string_view name ) const;

        template< typename T >
        T get_value( ) const
        {
            return g_memory->simple_read< T >( address + Offsets::Misc::Value );
        }
    };

    struct datamodel_t : instance_t
    {
        using instance_t::instance_t;

        std::uint64_t get_place_id( );
        std::uint64_t get_game_id( );

        bool is_game_loaded( );
        bool is_in_game( );
        instance_t get_workspace( );
    };

    struct visual_engine_t : class_base_t< structs::visual_engine_base_t >
    {
        using class_base_t::class_base_t;

        bool world_to_screen( math::vector3 pos, math::vector2& out );
    };

    struct primitive_t : class_base_t< structs::primitive_base_t >
    {
        using class_base_t::class_base_t;
    };

}  
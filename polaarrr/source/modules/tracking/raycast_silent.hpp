#pragma once

#include <engine/math/math.hpp>
#include <cstdint>




namespace Cheat
{
    namespace Features
    {
        namespace RaycastSilent
        {
            using Vector3 = math::vector3;

            bool Install( );
            void Remove( );

            
            
            void Ensure( bool want = true );

            void SetActive( bool on, const Vector3& world_target = { }, bool wallbang = false );

            bool Ready( );
            bool Aiming( );
            bool WallbangMode( );
            std::uintptr_t OriginalHandler( );
        }  
    }  
}  




namespace raycast_silent
{
    bool install( );
    void remove( );

    void set_active( bool on, const math::vector3& world_target = { }, bool wallbang = false );
    void set_origin( const math::vector3& camera_position ); 

    bool ready( );
    bool aiming( );
    bool wallbang_mode( );

    std::uintptr_t original_handler( );

    struct status_t
    {
        bool installed = false;
        bool active = false;
        std::uint64_t calls = 0;      
        std::uint64_t redirects = 0;
        std::uint64_t handler = 0;
        std::uint64_t stub = 0;
        std::uint32_t mode = 0;       
        char failure[ 128 ]{ };
    };

    status_t status( );

    
    void set_safety_disabled( const char* reason );
    void reset_safety( );
    bool safety_disabled( );
    bool available( );
}  

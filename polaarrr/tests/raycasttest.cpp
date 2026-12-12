

#include <Windows.h>

#include <cstdio>

#include <engine/offsets/offsets.hpp>
#include <modules/tracking/raycast_silent.hpp>

static int g_failures = 0;

static void check( bool condition, const char* what )
{
    printf( "  [%s] %s\n", condition ? " ok " : "FAIL", what );
    if ( !condition )
        g_failures++;
}

int main( )
{
    printf( "polar raycast silent aim test\n" );
    printf( "---------------------\n" );

    
    check( Offsets::WorldRoot::RaycastBoundDesc == 0x858FBE0, "raycast descriptor rva matches the supplied offsets" );
    check( Offsets::WorldRoot::RaycastBoundFn == 0xB0, "raycast bound fn offset matches the supplied offsets" );
    check( Offsets::WorldRoot::RaycastBoundFnRva == 0xCA0EF0, "raycast bound fn rva matches the supplied offsets" );
    check( Offsets::ClientVersion == "version-2c6fd5e09aaf4cfa", "client version matches the supplied offsets" );

    
    check( raycast_silent::available( ), "hook is available on startup" );
    check( !raycast_silent::ready( ), "hook is not ready before install" );
    check( !raycast_silent::aiming( ), "hook is not aiming before install" );
    check( raycast_silent::original_handler( ) == 0, "no original handler before install" );

    
    check( Cheat::Features::RaycastSilent::Ready( ) == raycast_silent::ready( ), "attached Ready() interface forwards" );
    check( Cheat::Features::RaycastSilent::Aiming( ) == raycast_silent::aiming( ), "attached Aiming() interface forwards" );
    check( Cheat::Features::RaycastSilent::OriginalHandler( ) == raycast_silent::original_handler( ),
           "attached OriginalHandler() interface forwards" );

    
    check( !Cheat::Features::RaycastSilent::Install( ), "install fails cleanly while detached" );
    const auto diagnostic = raycast_silent::status( );
    check( !diagnostic.installed, "status reports not installed" );
    check( diagnostic.failure[ 0 ] != '\0', "a failure reason is published" );
    check( !raycast_silent::ready( ), "hook stays not ready after a failed install" );

    
    raycast_silent::set_active( true, math::vector3{ 1.f, 2.f, 3.f } );
    check( !raycast_silent::aiming( ), "set_active is a no-op while not installed" );
    raycast_silent::set_active( false );
    raycast_silent::remove( );
    check( !raycast_silent::ready( ), "remove is safe while not installed" );

    
    raycast_silent::set_safety_disabled( "test lockout" );
    check( raycast_silent::safety_disabled( ), "watchdog lockout is reported" );
    check( !raycast_silent::available( ), "hook is unavailable while locked out" );
    check( !Cheat::Features::RaycastSilent::Install( ), "install refuses to run while locked out" );
    raycast_silent::reset_safety( );
    check( raycast_silent::available( ), "reset_safety re-enables the hook" );

    Cheat::Features::RaycastSilent::Remove( );

    printf( "---------------------\n" );
    printf( "all checks passed (%d failures)\n", g_failures );
    return g_failures == 0 ? 0 : 1;
}

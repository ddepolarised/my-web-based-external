

#include <Windows.h>

#include <cmath>
#include <cstdio>

#include <engine/engine.hpp>
#include <engine/math/math.hpp>
#include <utilities/globals/globals.hpp>

static int g_failures = 0;

static void check( bool condition, const char* what )
{
    printf( "  [%s] %s\n", condition ? " ok " : "FAIL", what );
    if ( !condition )
        g_failures++;
}

static bool close( float a, float b, float epsilon = 0.001f )
{
    return std::abs( a - b ) < epsilon;
}

int main( )
{
    printf( "polar math test\n" );
    printf( "---------------------\n" );

    
    {
        math::matrix3 m{ };
        
        m.m[ 0 ][ 0 ] = 1.0f;
        m.m[ 1 ][ 0 ] = 0.0f;
        m.m[ 2 ][ 0 ] = 0.0f;

        m.m[ 0 ][ 1 ] = 0.0f;
        m.m[ 1 ][ 1 ] = 1.0f;
        m.m[ 2 ][ 1 ] = 0.0f;

        m.m[ 0 ][ 2 ] = 0.0f;
        m.m[ 1 ][ 2 ] = 0.0f;
        m.m[ 2 ][ 2 ] = 1.0f;

        check( m.right( ).x == 1.0f && m.right( ).y == 0.0f && m.right( ).z == 0.0f, "right() reads column 0" );
        check( m.up( ).x == 0.0f && m.up( ).y == 1.0f && m.up( ).z == 0.0f, "up() reads column 1" );
        check( close( m.forward( ).x, 0.0f ) && close( m.forward( ).y, 0.0f ) && close( m.forward( ).z, -1.0f ),
               "forward() is the negated back vector" );

        
        const auto rotated = m * math::vector3{ 1.0f, 2.0f, 3.0f };
        check( close( rotated.x, 1.0f ) && close( rotated.y, 2.0f ) && close( rotated.z, 3.0f ),
               "operator* transforms a local vector" );
    }

    
    {
        const math::vector3 cam{ 0.0f, 0.0f, 0.0f };
        const math::vector3 target{ 10.0f, 0.0f, -10.0f };

        const auto rot = math::lookat( cam, target );

        const auto fwd = rot.forward( );
        const auto expected = ( target - cam ).normalized( );

        check( close( fwd.x, expected.x ) && close( fwd.y, expected.y ) && close( fwd.z, expected.z ),
               "lookat() forward points at the target" );

        const auto right = rot.right( );
        check( close( right.length( ), 1.0f ), "lookat() right is normalized" );
        check( close( right.dot( fwd ), 0.0f ), "lookat() right is perpendicular to forward" );

        const auto up = rot.up( );
        check( close( up.length( ), 1.0f ), "lookat() up is normalized" );
        check( close( up.dot( fwd ), 0.0f ), "lookat() up is perpendicular to forward" );

        
        const auto down = math::lookat( cam, math::vector3{ 0.0f, -10.0f, 0.0f } );
        check( close( down.forward( ).y, -1.0f ), "lookat() handles a straight down target" );
        check( close( down.right( ).length( ), 1.0f ), "lookat() straight down right is still normalized" );
    }

    
    {
        
        
        const float screen_width = static_cast< float >( GetSystemMetrics( SM_CXSCREEN ) );
        const float screen_height = static_cast< float >( GetSystemMetrics( SM_CYSCREEN ) );

        engine::visual_engine_t visual_engine;
        visual_engine.object.dimensions.x = screen_width;
        visual_engine.object.dimensions.y = screen_height;

        
        
        auto& m = visual_engine.object.view_projection.m;
        for ( int i = 0; i < 4; i++ )
            for ( int j = 0; j < 4; j++ )
                m[ i ][ j ] = 0.0f;

        m[ 0 ][ 0 ] = 1.0f;  
        m[ 1 ][ 1 ] = 1.0f;  
        m[ 2 ][ 2 ] = -1.0f; 
        m[ 3 ][ 2 ] = -1.0f; 

        math::vector2 screen{ };

        check( visual_engine.world_to_screen( math::vector3{ 0.0f, 0.0f, -10.0f }, screen ), "a point in front projects" );
        check( close( screen.x, screen_width / 2.0f, 0.5f ), "the centre of the screen is (width/2, height/2)" );

        check( visual_engine.world_to_screen( math::vector3{ 1.0f, 0.0f, -10.0f }, screen ), "a point to the right projects" );
        check( screen.x > screen_width / 2.0f, "a point to the right is on the right of the screen" );

        check( visual_engine.world_to_screen( math::vector3{ 0.0f, 1.0f, -10.0f }, screen ), "a point above projects" );
        check( screen.y < screen_height / 2.0f, "a point above is above the centre of the screen" );

        check( !visual_engine.world_to_screen( math::vector3{ 0.0f, 0.0f, 10.0f }, screen ), "a point behind the camera is rejected" );
    }

    printf( "---------------------\n" );
    printf( g_failures ? "%d CHECK(S) FAILED\n" : "all checks passed (%d failures)\n", g_failures );

    return g_failures ? 1 : 0;
}

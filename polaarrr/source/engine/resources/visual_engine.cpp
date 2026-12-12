#include "../engine.hpp"

#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>

bool engine::visual_engine_t::world_to_screen( math::vector3 pos, math::vector2& out )
{
    const auto& m = object.view_projection.m;

    
    
    const float w = ( pos.x * m[ 3 ][ 0 ] ) + ( pos.y * m[ 3 ][ 1 ] ) + ( pos.z * m[ 3 ][ 2 ] ) + m[ 3 ][ 3 ];
    if ( w < 0.001f )
        return false;

    const float x = ( pos.x * m[ 0 ][ 0 ] ) + ( pos.y * m[ 0 ][ 1 ] ) + ( pos.z * m[ 0 ][ 2 ] ) + m[ 0 ][ 3 ];
    const float y = ( pos.x * m[ 1 ][ 0 ] ) + ( pos.y * m[ 1 ][ 1 ] ) + ( pos.z * m[ 1 ][ 2 ] ) + m[ 1 ][ 3 ];

    
    
    float width = object.dimensions.x;
    float height = object.dimensions.y;

    int client_width = 0;
    int client_height = 0;
    const bool have_client = globals->get_client_size( client_width, client_height );

    
    
    if ( width <= 0.0f || height <= 0.0f || width > 100000.0f || height > 100000.0f ||
         ( have_client && ( std::abs( width - static_cast< float >( client_width ) ) > static_cast< float >( client_width ) * 0.5f ||
                            std::abs( height - static_cast< float >( client_height ) ) > static_cast< float >( client_height ) * 0.5f ) ) )
    {
        if ( have_client )
        {
            width = static_cast< float >( client_width );
            height = static_cast< float >( client_height );
        }
    }

    if ( have_client && width > 0.0f && height > 0.0f &&
         ( std::abs( width - static_cast< float >( client_width ) ) > 1.0f ||
           std::abs( height - static_cast< float >( client_height ) ) > 1.0f ) )
    {
        
        
        
        const float scale_x = static_cast< float >( client_width ) / width;
        const float scale_y = static_cast< float >( client_height ) / height;

        out.x = ( width / 2.f ) + ( x / w ) * ( width / 2.f );
        out.y = ( height / 2.f ) - ( y / w ) * ( height / 2.f );

        out.x *= scale_x;
        out.y *= scale_y;

        return true;
    }

    if ( width <= 0.0f || height <= 0.0f )
        return false;

    out.x = ( width / 2.f ) + ( x / w ) * ( width / 2.f );
    out.y = ( height / 2.f ) - ( y / w ) * ( height / 2.f );

    return true;
}

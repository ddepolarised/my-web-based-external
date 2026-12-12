#include "globals.hpp"

bool globals_t::get_client_size( int& width, int& height ) const
{
    width = 0;
    height = 0;

    if ( process_wnd && IsWindow( process_wnd ) )
    {
        RECT rect{ };
        if ( GetClientRect( process_wnd, &rect ) )
        {
            width = rect.right - rect.left;
            height = rect.bottom - rect.top;
        }
    }

    if ( width <= 0 || height <= 0 )
    {
        if ( overlay_wnd && IsWindow( overlay_wnd ) )
        {
            RECT rect{ };
            if ( GetClientRect( overlay_wnd, &rect ) )
            {
                width = rect.right - rect.left;
                height = rect.bottom - rect.top;
            }
        }
    }

    if ( width <= 0 || height <= 0 )
    {
        width = GetSystemMetrics( SM_CXSCREEN );
        height = GetSystemMetrics( SM_CYSCREEN );
    }

    return width > 0 && height > 0;
}

#include <engine/initialize/initialize.hpp>
#include <graphics/overlay/overlay.hpp>
#include <memory/memory.hpp>
#include <modules/tracking/tracking.hpp>
#include <utilities/cache/cache.hpp>
#include <utilities/console/console.hpp>
#include <utilities/task/task.hpp>
#include <utilities/web/web.hpp>

#include <conio.h>

#include <iostream>
#include <string>

int main( )
{
    console::initialize( );

    
    
    web::restore_settings( );

    task->create( engine::initialize );
    task->create( cache::update_identities );
    task->create( cache::update_entities );
    task->create( [ ]( ) { tracking->run( ); } );
    task->create( [ ]( ) { tracking->silent_run( ); } );
    task->create( overlay::run );
    task->create( web::run );

    console::print( console::print_type_t::info, "press enter to quit\n" );

    
    
    const HANDLE stdin_handle = GetStdHandle( STD_INPUT_HANDLE );
    DWORD console_mode = 0;
    const bool interactive = stdin_handle && GetConsoleMode( stdin_handle, &console_mode );

    while ( task->run.load( ) )
    {
        if ( interactive )
        {
            if ( _kbhit( ) )
            {
                const int key = _getch( );
                if ( key == '\r' || key == '\n' )
                    break;
            }
        }
        else
        {
            DWORD available = 0;
            if ( PeekNamedPipe( stdin_handle, nullptr, 0, nullptr, &available, nullptr ) )
            {
                if ( available > 0 )
                {
                    std::string line;
                    std::getline( std::cin, line );
                    break;
                }
            }
            else if ( GetLastError( ) == ERROR_BROKEN_PIPE )
            {
                break;
            }
        }

        Sleep( 50 );
    }

    console::print( console::print_type_t::info, "shutting down...\n" );

    task->run = false;

    
    
    task->workers.clear( );

    if ( web::cleanup_requested.load( ) || web::cleanup_on_exit.load( ) )
    {
        engine::state = false;
        g_memory->detach( );
        if ( !tracking_t::remove_fast_flags( ) )
            console::print( console::print_type_t::warning, "could not restore all fastflags files\n" );
    }

    console::stop_title_randomizer( );
    console::close_log_file( );

    return 0;
}

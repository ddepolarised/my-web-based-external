#include "console.hpp"

#include <Windows.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <random>
#include <thread>

#pragma comment( lib, "winmm.lib" )

namespace
{
    std::mutex g_console_mutex;
    std::atomic< bool > g_verbose{ true };
    std::atomic< bool > g_random_title{ false };
    FILE* g_log_file = nullptr;

    const char* type_tag( console::print_type_t type )
    {
        switch ( type )
        {
            case console::print_type_t::info: return "info";
            case console::print_type_t::warning: return "warning";
            case console::print_type_t::error: return "error";
            case console::print_type_t::success: return "+";
            case console::print_type_t::debug: return "debug";
            case console::print_type_t::normal:
            default: return "polar";
        }
    }

    WORD type_color( console::print_type_t type )
    {
        switch ( type )
        {
            case console::print_type_t::info: return FOREGROUND_BLUE;
            case console::print_type_t::warning: return FOREGROUND_RED | FOREGROUND_GREEN;
            case console::print_type_t::error: return FOREGROUND_RED;
            case console::print_type_t::success: return FOREGROUND_GREEN;
            case console::print_type_t::debug: return FOREGROUND_BLUE | FOREGROUND_GREEN;
            case console::print_type_t::normal:
            default: return FOREGROUND_GREEN | FOREGROUND_BLUE;
        }
    }

    void write_log_file( const char* text )
    {
        if ( !g_log_file )
            return;

        fputs( text, g_log_file );
        fflush( g_log_file );
    }
}  

void console::set_title( std::string_view title )
{
    SetConsoleTitleA( std::string( title ).c_str( ) );
}

void console::start_title_randomizer( )
{
    if ( g_random_title.exchange( true ) )
        return;

    std::thread( [ ]( ) {
        
        
        timeBeginPeriod( 1 );

        std::random_device seed;
        std::mt19937_64 rng( static_cast< std::uint64_t >( seed( ) ) ^
                             static_cast< std::uint64_t >( std::chrono::steady_clock::now( )
                                                               .time_since_epoch( )
                                                               .count( ) ) );

        constexpr std::string_view alphabet = "abcdefghijklmnopqrstuvwxyz"
                                              "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                              "0123456789"
                                              "./\\_-+~!@#$%^&*()[]{}<>?=,;:";

        std::string title( 32, '\0' );

        while ( g_random_title.load( ) )
        {
            for ( char& c : title )
                c = alphabet[ rng( ) % alphabet.size( ) ];

            SetConsoleTitleA( title.c_str( ) );
            std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
        }

        timeEndPeriod( 1 );
    } ).detach( );
}

void console::stop_title_randomizer( )
{
    g_random_title.store( false );
}

void console::set_color( int color )
{
    SetConsoleTextAttribute( GetStdHandle( STD_OUTPUT_HANDLE ), static_cast< WORD >( color ) );
}

void console::set_font( std::wstring_view font_name, int font_size )
{
    HANDLE handle = GetStdHandle( STD_OUTPUT_HANDLE );
    CONSOLE_FONT_INFOEX cfi{ };
    cfi.cbSize = sizeof( CONSOLE_FONT_INFOEX );

    if ( !GetCurrentConsoleFontEx( handle, FALSE, &cfi ) )
        return;

    cfi.dwFontSize.Y = static_cast< SHORT >( font_size );
    wcsncpy_s( cfi.FaceName, font_name.data( ), _TRUNCATE );
    SetCurrentConsoleFontEx( handle, FALSE, &cfi );
}

void console::printv( print_type_t type, const char* text, std::va_list args )
{
    if ( type == print_type_t::debug )
        return;

    char buffer[ 1024 ]{ };
    vsnprintf( buffer, sizeof( buffer ), text, args );

    std::lock_guard lock( g_console_mutex );

    const HANDLE handle = GetStdHandle( STD_OUTPUT_HANDLE );

    SetConsoleTextAttribute( handle, type_color( type ) );
    printf( "[%s] ", type_tag( type ) );
    SetConsoleTextAttribute( handle, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE );

    printf( "%s", buffer );
    fflush( stdout );

    char log_line[ 1200 ]{ };
    snprintf( log_line, sizeof( log_line ), "[%s] %s", type_tag( type ), buffer );
    write_log_file( log_line );
}

void console::print( print_type_t type, const char* text, ... )
{
    va_list args;
    va_start( args, text );
    printv( type, text, args );
    va_end( args );
}

void console::clear( )
{
    std::lock_guard lock( g_console_mutex );

    const HANDLE handle = GetStdHandle( STD_OUTPUT_HANDLE );
    CONSOLE_SCREEN_BUFFER_INFO info{ };

    if ( !GetConsoleScreenBufferInfo( handle, &info ) )
        return;

    const DWORD written = static_cast< DWORD >( info.dwSize.X * info.dwSize.Y );
    FillConsoleOutputCharacterA( handle, ' ', written, COORD{ 0, 0 }, nullptr );
    FillConsoleOutputAttribute( handle, info.wAttributes, written, COORD{ 0, 0 }, nullptr );
    SetConsoleCursorPosition( handle, COORD{ 0, 0 } );
}

void console::set_verbose( bool enabled )
{
    g_verbose.store( enabled );
}

bool console::verbose( )
{
    return g_verbose.load( );
}

void console::set_log_file( std::string_view path )
{
    std::lock_guard lock( g_console_mutex );

    close_log_file( );

    const std::string file_path = std::string( path );

    FILE* file = nullptr;
    if ( fopen_s( &file, file_path.c_str( ), "a" ) != 0 || !file )
    {
        g_log_file = nullptr;
        return;
    }

    g_log_file = file;
    fprintf( g_log_file, "---- polar log opened ----\n" );
}

void console::close_log_file( )
{
    if ( !g_log_file )
        return;

    fprintf( g_log_file, "---- polar log closed ----\n" );
    fclose( g_log_file );
    g_log_file = nullptr;
}

void console::initialize( )
{
    set_title( "MOON" );
    set_font( L"Consolas", 14 );
    #if 0
    printf(
        "                                                                                          \n"
        "       mm     mmmm                       mmmmmm              mmmm                         \n"
            "      ##    ##\"\"\"\"#              ##      ##\"\"\"\"#m            \"\"\"\"\"##                         \n"
        "     ##    ##         m####m   #######   ##    ##   m####m     ##       m#####m   ##m#### \n"
        "    ##     ##  mmmm  ##mmmm##    ##      ######\\"   ##\\"  \\"\\"##    ##       \\" mmm##   ##\\"     \\n"
        "   m#\\"     ##  \\"\\"\\"##  ##\\"\\"\\"\\"\\"\\"    ##      ##        ##    ##    ##      m##\\"\\"\\"##   ##      \\n"
        "  m#\\"       ##mmm##  \\"##mmmm#    ##mmm   ##        \\"##mm##\\"    ##mmm   ##mmm###   ##      \\n"
        " m#\\"          \\"\\"\\"\\"\\"     \\"\\"\\"\\"      \\"\\"\\"\\"   \\"\\"\\"       \\"\\"\\"\\"    \\"\\"\\" \\"\\"\\"   \\"\\"\\"      \\n"
        "                                                                                          \n\n" );

    
    #endif
    printf( R"banner(                                                                                          
       mm     mmmm                       mmmmmm              mmmm                         
      ##    ##""""#              ##      ##""""#m            """""##                         
     ##    ##         m####m   #######   ##    ##   m####m     ##       m#####m   ##m#### 
    ##     ##  mmmm  ##mmmm##    ##      ######"   ##"  "##    ##       " mmm##   ##"     
   m#"     ##  ""##  ##""""""    ##      ##        ##    ##    ##      m##"""##   ##      
  m#"       ##mmm##  "##mmmm#    ##mmm   ##        "##mm##"    ##mmm   ##mmm###   ##      
 m#"          """"     """"      """"   ""          """"       """"    """" ""   ""      
                                                                                          

)banner" );

    if ( HWND console_window = GetConsoleWindow( ) )
    {
        ::SetWindowLongPtr( console_window, GWL_EXSTYLE,
                            ::GetWindowLongPtr( console_window, GWL_EXSTYLE ) | WS_EX_LAYERED );
        ::SetLayeredWindowAttributes( console_window, 0, 210, LWA_ALPHA );
    }

    start_title_randomizer( );
}
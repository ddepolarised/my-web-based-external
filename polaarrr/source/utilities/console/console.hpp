#pragma once

#include <cstdarg>
#include <string>
#include <string_view>

namespace console
{
    enum class print_type_t
    {
        normal,
        info,
        warning,
        error,
        success,
        debug
    };

    void set_title( std::string_view title );

    
    void start_title_randomizer( );
    void stop_title_randomizer( );

    void set_color( int color );
    void set_font( std::wstring_view font_name, int font_size );

    void print( print_type_t type, const char* text, ... );
    void printv( print_type_t type, const char* text, std::va_list args );
    void clear( );

    
    void set_verbose( bool enabled );
    bool verbose( );

    
    void set_log_file( std::string_view path );
    void close_log_file( );

    void initialize( );
}  

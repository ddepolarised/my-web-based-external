#include "web.hpp"



#include <winsock2.h>
#include <ws2tcpip.h>

#include <Windows.h>

#include <atomic>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <engine/initialize/initialize.hpp>
#include <engine/offsets/offsets.hpp>
#include <memory/memory.hpp>
#include <modules/tracking/tracking.hpp>
#include <modules/tracking/raycast_silent.hpp>
#include <modules/visuals/visuals.hpp>
#include <mutex>
#include <sstream>
#include <string>
#include <utilities/cache/cache.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>

#pragma comment( lib, "ws2_32.lib" )

namespace
{
    constexpr int k_first_port = 8080;
    constexpr int k_last_port = 8090;

    std::string url_decode( const std::string& input )
    {
        std::string output;
        output.reserve( input.size( ) );

        for ( std::size_t i = 0; i < input.size( ); ++i )
        {
            const char c = input[ i ];

            if ( c == '+' )
            {
                output.push_back( ' ' );
            }
            else if (
                c == '%' && i + 2 < input.size( ) && std::isxdigit( static_cast< unsigned char >( input[ i + 1 ] ) ) &&
                std::isxdigit( static_cast< unsigned char >( input[ i + 2 ] ) ) )
            {
                const char hex[ 3 ] = { input[ i + 1 ], input[ i + 2 ], '\0' };
                output.push_back( static_cast< char >( std::strtol( hex, nullptr, 16 ) ) );
                i += 2;
            }
            else
            {
                output.push_back( c );
            }
        }

        return output;
    }

    std::string json_escape( std::string_view input )
    {
        std::string output;
        output.reserve( input.size( ) );

        for ( const char c : input )
        {
            switch ( c )
            {
                case '"': output += "\\\""; break;
                case '\\': output += "\\\\"; break;
                case '\n': output += "\\n"; break;
                case '\r': output += "\\r"; break;
                case '\t': output += "\\t"; break;
                default:
                    if ( static_cast< unsigned char >( c ) < 0x20 )
                        output += ' ';
                    else
                        output.push_back( c );
            }
        }

        return output;
    }

    std::string config_directory( )
    {
        char appdata[ MAX_PATH ]{ };
        const DWORD length = ::GetEnvironmentVariableA( "APPDATA", appdata, MAX_PATH );
        std::string directory = length > 0 ? std::string( appdata ) : std::string( "." );
        directory += "\\polar";
        ::CreateDirectoryA( directory.c_str( ), nullptr );
        directory += "\\configs";
        ::CreateDirectoryA( directory.c_str( ), nullptr );
        return directory;
    }

    std::string safe_config_name( std::string_view name )
    {
        std::string output;
        for ( const char c : name )
        {
            if ( output.size( ) >= 64 )
                break;

            if ( std::isalnum( static_cast< unsigned char >( c ) ) || c == '_' || c == '-' )
                output.push_back( c );
            else
                output.push_back( '_' );
        }

        if ( output.empty( ) )
            output = "default";

        return output;
    }

    std::string config_path( std::string_view name )
    {
        return config_directory( ) + "\\" + safe_config_name( name ) + ".json";
    }

    std::string settings_path( )
    {
        return config_directory( ) + "\\settings.txt";
    }

    std::string config_list_json( )
    {
        std::string out = "[";
        bool first = true;

        const std::string pattern = config_directory( ) + "\\*.json";
        WIN32_FIND_DATAA find_data{ };
        const HANDLE handle = ::FindFirstFileA( pattern.c_str( ), &find_data );

        if ( handle != INVALID_HANDLE_VALUE )
        {
            do
            {
                if ( find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
                    continue;

                std::string name = find_data.cFileName;
                if ( name.size( ) > 5 && name.compare( name.size( ) - 5, 5, ".json" ) == 0 )
                    name.resize( name.size( ) - 5 );

                if ( !first )
                    out += ',';
                first = false;
                out += '"';
                out += json_escape( name );
                out += '"';
            } while ( ::FindNextFileA( handle, &find_data ) );

            ::FindClose( handle );
        }

        out += ']';
        return out;
    }

    bool parse_bool( const std::string& value )
    {
        return value == "1" || value == "true" || value == "on" || value == "yes";
    }

    float parse_float( const std::string& value, float fallback = 0.0f )
    {
        try
        {
            return std::stof( value );
        }
        catch ( ... )
        {
            return fallback;
        }
    }

    int parse_int( const std::string& value, int fallback = 0 )
    {
        try
        {
            return std::stoi( value );
        }
        catch ( ... )
        {
            return fallback;
        }
    }

    std::string hex_from_color( const float* color )
    {
        char buffer[ 8 ]{ };
        std::snprintf(
            buffer,
            sizeof( buffer ),
            "%02x%02x%02x",
            static_cast< int >( color[ 0 ] * 255.0f + 0.5f ) & 0xff,
            static_cast< int >( color[ 1 ] * 255.0f + 0.5f ) & 0xff,
            static_cast< int >( color[ 2 ] * 255.0f + 0.5f ) & 0xff );
        return buffer;
    }

    void apply_hex_color( float* color, const std::string& value )
    {
        std::string hex = value;
        if ( !hex.empty( ) && hex[ 0 ] == '#' )
            hex.erase( hex.begin( ) );

        if ( hex.size( ) < 6 )
            return;

        const auto channel = [ & ]( std::size_t offset )
        {
            const char part[ 3 ] = { hex[ offset ], hex[ offset + 1 ], '\0' };
            return static_cast< float >( std::strtol( part, nullptr, 16 ) ) / 255.0f;
        };

        color[ 0 ] = channel( 0 );
        color[ 1 ] = channel( 2 );
        color[ 2 ] = channel( 4 );
    }

    bool set_bool( bool& target, const std::string& value )
    {
        target = parse_bool( value );
        return true;
    }

    bool set_float( float& target, const std::string& value )
    {
        target = parse_float( value, target );
        return true;
    }

    bool set_int( int& target, const std::string& value )
    {
        target = parse_int( value, target );
        return true;
    }

    bool apply_setting( const std::string& key, const std::string& value )
    {
        if ( key == "aimbot.enabled" )
            return set_bool( tracking->enabled, value );
        if ( key == "aimbot.keybind" )
            return set_int( tracking->keybind, value );
        if ( key == "aimbot.activation_mode" )
        {
            tracking->activation_mode = std::clamp( parse_int( value, tracking->activation_mode ), 0, 2 );
            return true;
        }
        if ( key == "aimbot.mode" )
            return set_int( tracking->mode, value );
        if ( key == "aimbot.hitbox" )
            return set_int( tracking->hitbox, value );
        if ( key == "aimbot.nearest_part" )
            return set_bool( tracking->nearest_part, value );
        if ( key == "aimbot.closest_point" )
            return set_bool( tracking->closest_point, value );
        if ( key == "aimbot.sticky_target" )
            return set_bool( tracking->sticky_target, value );
        if ( key == "aimbot.enable_smoothing" )
            return set_bool( tracking->enable_smoothing, value );
        if ( key == "aimbot.smooth_x" )
            return set_float( tracking->smooth_x, value );
        if ( key == "aimbot.smooth_y" )
            return set_float( tracking->smooth_y, value );
        if ( key == "aimbot.enable_prediction" )
            return set_bool( tracking->enable_prediction, value );
        if ( key == "aimbot.prediction_x" )
            return set_float( tracking->prediction_x, value );
        if ( key == "aimbot.prediction_y" )
            return set_float( tracking->prediction_y, value );
        if ( key == "aimbot.fov" )
            return set_float( tracking->fov, value );
        if ( key == "aimbot.draw_fov" )
            return set_bool( tracking->draw_fov, value );
        if ( key == "aimbot.fov_color" )
        {
            apply_hex_color( tracking->fov_color, value );
            return true;
        }
        if ( key == "aimbot.silentaim" )
            return set_bool( tracking->silentaim, value );
        if ( key == "aimbot.silentaim_keybind" )
            return set_int( tracking->silentaim_keybind, value );
        if ( key == "aimbot.silentaim_part" )
        {
            tracking->silentaim_part = std::clamp( parse_int( value, tracking->silentaim_part ), 0, 3 );
            return true;
        }
        if ( key == "aimbot.silentaim_fov" )
            return set_float( tracking->silentaim_fov, value );
        if ( key == "aimbot.silentaim_activation_mode" )
        {
            tracking->silentaim_activation_mode = std::clamp( parse_int( value, tracking->silentaim_activation_mode ), 0, 2 );
            return true;
        }
        if ( key == "aimbot.silentaim_nearest_part" )
            return set_bool( tracking->silentaim_nearest_part, value );
        if ( key == "aimbot.silentaim_closest_point" )
            return set_bool( tracking->silentaim_closest_point, value );
        if ( key == "aimbot.silentaim_draw_fov" )
            return set_bool( tracking->silentaim_draw_fov, value );
        if ( key == "aimbot.silentaim_fov_color" )
        {
            apply_hex_color( tracking->silentaim_fov_color, value );
            return true;
        }
        if ( key == "aimbot.silentaim_hitchance" )
        {
            tracking->silentaim_hitchance = std::clamp( parse_int( value, tracking->silentaim_hitchance ), 1, 100 );
            return true;
        }
        if ( key == "aimbot.silentaim_raycast" )
            return set_bool( tracking->silentaim_raycast, value );
        if ( key == "aimbot.silentaim_tracer" )
            return set_bool( tracking->silentaim_tracer, value );
        if ( key == "aimbot.silentaim_tracer_color" )
        {
            apply_hex_color( tracking->silentaim_tracer_color, value );
            return true;
        }

        if ( key == "visuals.masterswitch" )
            return set_bool( visuals->masterswitch, value );
        if ( key == "visuals.box_enabled" )
            return set_bool( visuals->box_enabled, value );
        if ( key == "visuals.box_filled" )
            return set_bool( visuals->box_filled, value );
        if ( key == "visuals.skeleton_enabled" )
            return set_bool( visuals->skeleton_enabled, value );
        if ( key == "visuals.name_enabled" )
            return set_bool( visuals->name_enabled, value );
        if ( key == "visuals.distance_enabled" )
            return set_bool( visuals->distance_enabled, value );
        if ( key == "visuals.health_bar_enabled" )
            return set_bool( visuals->health_bar_enabled, value );
        if ( key == "visuals.dynamic_health_color" )
            return set_bool( visuals->dynamic_health_color, value );
        if ( key == "visuals.health_text_enabled" )
            return set_bool( visuals->health_text_enabled, value );
        if ( key == "visuals.snaplines_enabled" )
            return set_bool( visuals->snaplines_enabled, value );
        if ( key == "visuals.head_dot_enabled" )
            return set_bool( visuals->head_dot_enabled, value );
        if ( key == "visuals.target_color_enabled" )
            return set_bool( visuals->target_color_enabled, value );

        if ( key == "visuals.box_color" )
        {
            apply_hex_color( visuals->box_color, value );
            return true;
        }
        if ( key == "visuals.box_filled_color" )
        {
            apply_hex_color( visuals->box_filled_color, value );
            return true;
        }
        if ( key == "visuals.skeleton_color" )
        {
            apply_hex_color( visuals->skeleton_color, value );
            return true;
        }
        if ( key == "visuals.name_color" )
        {
            apply_hex_color( visuals->name_color, value );
            return true;
        }
        if ( key == "visuals.distance_color" )
        {
            apply_hex_color( visuals->distance_color, value );
            return true;
        }
        if ( key == "visuals.health_bar_color" )
        {
            apply_hex_color( visuals->health_bar_color, value );
            return true;
        }
        if ( key == "visuals.snaplines_color" )
        {
            apply_hex_color( visuals->snaplines_color, value );
            return true;
        }
        if ( key == "visuals.head_dot_color" )
        {
            apply_hex_color( visuals->head_dot_color, value );
            return true;
        }
        if ( key == "visuals.target_color" )
        {
            apply_hex_color( visuals->target_color, value );
            return true;
        }

        if ( key == "settings.fps_unlock_enabled" )
            return set_bool( globals->fps_unlock_enabled, value );
        if ( key == "settings.target_fps" )
            return set_float( globals->target_fps, value );
        if ( key == "settings.vsync" )
            return set_bool( globals->vsync, value );

        if ( key == "launch.autoinject" )
        {
            web::autoinject.store( parse_bool( value ) );
            return true;
        }
        if ( key == "launch.hide_console" )
        {
            if ( HWND hwnd = GetConsoleWindow( ) )
                ShowWindow( hwnd, parse_bool( value ) ? SW_HIDE : SW_SHOW );
            return true;
        }
        if ( key == "launch.always_on_top" )
        {
            if ( HWND hwnd = GetConsoleWindow( ) )
                SetWindowPos( hwnd, parse_bool( value ) ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE );
            return true;
        }
        if ( key == "launch.cleanup_on_exit" )
        {
            web::cleanup_on_exit.store( parse_bool( value ) );
            return true;
        }
        if ( key == "launch.settings_open" )
        {
            web::settings_open.store( parse_bool( value ) );
            return true;
        }
        if ( key == "launch.panic_key_enabled" )
        {
            web::panic_key_enabled.store( parse_bool( value ) );
            return true;
        }
        if ( key == "launch.panic_keybind" )
        {
            web::panic_keybind.store( parse_int( value, 0 ) );
            return true;
        }
        if ( key == "launch.cleanup_key_enabled" )
        {
            web::cleanup_key_enabled.store( parse_bool( value ) );
            return true;
        }
        if ( key == "launch.cleanup_keybind" )
        {
            web::cleanup_keybind.store( parse_int( value, 0 ) );
            return true;
        }

        return false;
    }

    std::string state_json( )
    {
        int width = 0;
        int height = 0;
        std::string local_player_name;
        std::uint64_t local_player_id = 0;
        const auto raycast_diagnostic = raycast_silent::status( );

        {
            std::lock_guard lock( globals->game_mutex );
            width = static_cast< int >( game->visual_engine.object.dimensions.x );
            height = static_cast< int >( game->visual_engine.object.dimensions.y );

            if ( game->local_player.valid( ) )
            {
                local_player_name = game->local_player.get_name( );
                const auto user_id_address = game->local_player.address + Offsets::Player::UserId;
                if ( g_memory->isv( user_id_address ) )
                    local_player_id = g_memory->simple_read< std::uint64_t >( user_id_address );
            }
        }

        if ( width <= 0 || height <= 0 )
            globals->get_client_size( width, height );

        const auto entity_count = static_cast< int >( cache::get_entities( ).size( ) );
        const HWND console_hwnd = GetConsoleWindow( );
        const bool console_hidden = console_hwnd ? !IsWindowVisible( console_hwnd ) : false;
        const bool console_on_top = console_hwnd
                                        ? ( GetWindowLongPtr( console_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) != 0
                                        : false;

        std::ostringstream out;
        out << "{";
        out << "\"aimbot\":{"
            << "\"enabled\":" << ( tracking->enabled ? "true" : "false" ) << ","
            << "\"keybind\":" << tracking->keybind << ","
            << "\"activation_mode\":" << tracking->activation_mode << ","
            << "\"toggled\":" << ( tracking->toggled ? "true" : "false" ) << ","
            << "\"mode\":" << tracking->mode << ","
            << "\"hitbox\":" << tracking->hitbox << ","
            << "\"nearest_part\":" << ( tracking->nearest_part ? "true" : "false" ) << ","
            << "\"closest_point\":" << ( tracking->closest_point ? "true" : "false" ) << ","
            << "\"sticky_target\":" << ( tracking->sticky_target ? "true" : "false" ) << ","
            << "\"enable_smoothing\":" << ( tracking->enable_smoothing ? "true" : "false" ) << ","
            << "\"smooth_x\":" << tracking->smooth_x << ","
            << "\"smooth_y\":" << tracking->smooth_y << ","
            << "\"enable_prediction\":" << ( tracking->enable_prediction ? "true" : "false" ) << ","
            << "\"prediction_x\":" << tracking->prediction_x << ","
            << "\"prediction_y\":" << tracking->prediction_y << ","
            << "\"fov\":" << tracking->fov << ","
            << "\"draw_fov\":" << ( tracking->draw_fov ? "true" : "false" ) << ","
            << "\"fov_color\":\"" << hex_from_color( tracking->fov_color ) << "\","
            << "\"silentaim\":" << ( tracking->silentaim ? "true" : "false" ) << ","
            << "\"silentaim_keybind\":" << tracking->silentaim_keybind << ","
            << "\"silentaim_activation_mode\":" << tracking->silentaim_activation_mode << ","
            << "\"silentaim_part\":" << tracking->silentaim_part << ","
            << "\"silentaim_nearest_part\":" << ( tracking->silentaim_nearest_part ? "true" : "false" ) << ","
            << "\"silentaim_closest_point\":" << ( tracking->silentaim_closest_point ? "true" : "false" ) << ","
            << "\"silentaim_fov\":" << tracking->silentaim_fov << ","
            << "\"silentaim_draw_fov\":" << ( tracking->silentaim_draw_fov ? "true" : "false" ) << ","
            << "\"silentaim_fov_color\":\"" << hex_from_color( tracking->silentaim_fov_color ) << "\","
            << "\"silentaim_hitchance\":" << tracking->silentaim_hitchance << ","
            << "\"silentaim_raycast\":" << ( tracking->silentaim_raycast ? "true" : "false" ) << ","
            << "\"silentaim_raycast_ready\":" << ( raycast_diagnostic.installed ? "true" : "false" ) << ","
            << "\"silentaim_raycast_aiming\":" << ( raycast_diagnostic.active ? "true" : "false" ) << ","
            << "\"silentaim_raycast_calls\":" << raycast_diagnostic.calls << ","
            << "\"silentaim_raycast_redirects\":" << raycast_diagnostic.redirects << ","
            << "\"silentaim_raycast_mode\":" << raycast_diagnostic.mode << ","
            << "\"silentaim_raycast_failure\":\"" << json_escape( raycast_diagnostic.failure ) << "\","
            << "\"silentaim_tracer\":" << ( tracking->silentaim_tracer ? "true" : "false" ) << ","
            << "\"silentaim_tracer_color\":\"" << hex_from_color( tracking->silentaim_tracer_color ) << "\""
            << "},";

        out << "\"visuals\":{"
            << "\"masterswitch\":" << ( visuals->masterswitch ? "true" : "false" ) << ","
            << "\"box_enabled\":" << ( visuals->box_enabled ? "true" : "false" ) << ","
            << "\"box_filled\":" << ( visuals->box_filled ? "true" : "false" ) << ","
            << "\"skeleton_enabled\":" << ( visuals->skeleton_enabled ? "true" : "false" ) << ","
            << "\"name_enabled\":" << ( visuals->name_enabled ? "true" : "false" ) << ","
            << "\"distance_enabled\":" << ( visuals->distance_enabled ? "true" : "false" ) << ","
            << "\"health_bar_enabled\":" << ( visuals->health_bar_enabled ? "true" : "false" ) << ","
            << "\"dynamic_health_color\":" << ( visuals->dynamic_health_color ? "true" : "false" ) << ","
            << "\"health_text_enabled\":" << ( visuals->health_text_enabled ? "true" : "false" ) << ","
            << "\"snaplines_enabled\":" << ( visuals->snaplines_enabled ? "true" : "false" ) << ","
            << "\"head_dot_enabled\":" << ( visuals->head_dot_enabled ? "true" : "false" ) << ","
            << "\"target_color_enabled\":" << ( visuals->target_color_enabled ? "true" : "false" ) << ","
            << "\"box_color\":\"" << hex_from_color( visuals->box_color ) << "\","
            << "\"box_filled_color\":\"" << hex_from_color( visuals->box_filled_color ) << "\","
            << "\"skeleton_color\":\"" << hex_from_color( visuals->skeleton_color ) << "\","
            << "\"name_color\":\"" << hex_from_color( visuals->name_color ) << "\","
            << "\"distance_color\":\"" << hex_from_color( visuals->distance_color ) << "\","
            << "\"health_bar_color\":\"" << hex_from_color( visuals->health_bar_color ) << "\","
            << "\"snaplines_color\":\"" << hex_from_color( visuals->snaplines_color ) << "\","
            << "\"head_dot_color\":\"" << hex_from_color( visuals->head_dot_color ) << "\","
            << "\"target_color\":\"" << hex_from_color( visuals->target_color ) << "\""
            << "},";

        out << "\"settings\":{"
            << "\"fps_unlock_enabled\":" << ( globals->fps_unlock_enabled ? "true" : "false" ) << ","
            << "\"target_fps\":" << globals->target_fps << ","
            << "\"vsync\":" << ( globals->vsync ? "true" : "false" ) << "},";

        out << "\"launch\":{"
            << "\"started\":" << ( web::launched.load( ) ? "true" : "false" ) << ","
            << "\"autoinject\":" << ( web::autoinject.load( ) ? "true" : "false" ) << ","
            << "\"hide_console\":" << ( console_hidden ? "true" : "false" ) << ","
            << "\"always_on_top\":" << ( console_on_top ? "true" : "false" ) << ","
            << "\"settings_open\":" << ( web::settings_open.load( ) ? "true" : "false" ) << ","
            << "\"cleanup_on_exit\":" << ( web::cleanup_on_exit.load( ) ? "true" : "false" ) << ","
            << "\"panic_key_enabled\":" << ( web::panic_key_enabled.load( ) ? "true" : "false" ) << ","
            << "\"panic_keybind\":" << web::panic_keybind.load( ) << ","
            << "\"cleanup_key_enabled\":" << ( web::cleanup_key_enabled.load( ) ? "true" : "false" ) << ","
            << "\"cleanup_keybind\":" << web::cleanup_keybind.load( ) << "},";

        out << "\"status\":{"
            << "\"attached\":" << ( g_memory->is_attached( ) ? "true" : "false" ) << ","
            << "\"engine\":" << ( engine::state.load( ) ? "true" : "false" ) << ","
            << "\"pid\":" << g_memory->process_id << ","
            << "\"local_player\":\"" << json_escape( local_player_name ) << "\","
            << "\"user_id\":" << local_player_id << ","
            << "\"entities\":" << entity_count << ","
            << "\"width\":" << width << ","
            << "\"height\":" << height << "}";

        out << "}";
        return out.str( );
    }

    const char* panel_html( )
    {
        return R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>polar</title>
<style>
:root{--bg:#121214;--s1:#1b1b1f;--s2:#232328;--s3:#2c2c33;--bd:#2f2f37;--bd2:#3d3d47;--tx:#ededf0;--mu:#8b8b95;--ac:#ffffff;--ac2:#d7d7dd;--ok:#39c57d;--bad:#e05555;--r:4px;--e:cubic-bezier(.2,.8,.2,1)}
*{box-sizing:border-box}
html,body{height:100%}
body{margin:0;display:flex;background:var(--bg);color:var(--tx);font:12.5px/1.45 Inter,-apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif;-webkit-font-smoothing:antialiased;letter-spacing:-.01em;overflow:hidden}
:focus-visible{outline:1px solid var(--ac2);outline-offset:2px}
.shell{position:relative;z-index:1;flex:1;display:flex;flex-direction:column;min-height:0;width:100%}
.topbar{flex:none;display:flex;align-items:center;justify-content:space-between;gap:16px;width:calc(100% - 40px);max-width:1180px;margin:16px auto 0}
.brand{display:flex;align-items:center;gap:10px;min-width:0}
.logo{width:32px;height:32px;flex:none;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd);display:grid;place-items:center;color:#dfe3ff}
.brand b{display:block;font-size:13px;font-weight:700;line-height:1.2}
.brand span{display:block;margin-top:2px;font-size:9px;color:var(--mu);letter-spacing:.14em;text-transform:uppercase}
.top-right{display:flex;align-items:center;gap:8px;min-width:0}
.pill{display:flex;align-items:center;gap:7px;height:32px;padding:0 11px;border-radius:var(--r);background:var(--s1);border:1px solid var(--bd);color:var(--mu);font-size:11px;font-weight:600;white-space:nowrap}
.pill .dot{width:7px;height:7px;border-radius:50%;background:var(--bad)}
.pill.on{color:var(--tx)}
.pill.on .dot{background:var(--ok)}
.profile{display:flex;align-items:center;gap:8px;height:42px;padding:0 10px 0 5px;border-radius:var(--r);background:var(--s1);border:1px solid var(--bd);cursor:pointer}
.profile:hover{border-color:var(--bd2)}
.av-wrap{position:relative;width:32px;height:32px;flex:none}
.av{width:32px;height:32px;border-radius:var(--r);background:var(--s3);object-fit:cover;display:block;border:1px solid var(--bd)}
.av-dot{position:absolute;right:-2px;bottom:-2px;width:9px;height:9px;border-radius:50%;background:var(--bad);border:2px solid var(--s1)}
.av-dot.on{background:var(--ok)}
.prof-meta{min-width:0}
.prof-name{font-weight:650;font-size:12px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.prof-sub{font-size:10px;color:var(--mu);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
nav{position:relative;flex:none;display:flex;align-items:center;width:calc(100% - 40px);max-width:1180px;margin:12px auto 0;padding:5px;border-radius:var(--r);background:var(--s1);border:1px solid var(--bd);z-index:30}
.nav-list{position:relative;display:flex;align-items:center;gap:4px;flex:1;min-width:0;isolation:isolate}
nav button.tab{position:relative;z-index:2;flex:1;height:38px;padding:0 14px;border:0;border-radius:var(--r);background:none;color:var(--mu);font:inherit;font-weight:650;white-space:nowrap;cursor:pointer;transition:color .18s var(--e)}
nav button.tab:hover,nav button.tab.act{color:var(--tx)}
.glider{position:absolute;z-index:1;top:0;left:0;width:0;height:38px;border-radius:var(--r);background:var(--s3);border:1px solid var(--bd2);pointer-events:none;transition:transform .28s var(--e),width .28s var(--e)}
main{flex:1;overflow:auto;padding:24px 20px 40px;scrollbar-width:thin;scrollbar-color:#34343c transparent}
main::-webkit-scrollbar{width:10px}
main::-webkit-scrollbar-thumb{background:#2c2c33;border:3px solid var(--bg);border-radius:var(--r)}
.page{display:none;max-width:1180px;margin:0 auto}
.page.dashpage{max-width:760px}
.page.show{display:block;animation:pageIn .3s var(--e)}
@keyframes pageIn{from{opacity:0;transform:translateY(6px)}}
.subnav{display:flex;align-items:center;gap:4px;margin:0 0 16px;padding:0 0 8px;border-bottom:1px solid var(--bd)}
.subnav button{height:30px;padding:0 12px;border:1px solid transparent;border-radius:var(--r);background:none;color:var(--mu);font:inherit;font-weight:650;white-space:nowrap;cursor:pointer}
.subnav button:hover{color:var(--tx);background:var(--s2)}
.subnav button.act{color:#121214;background:#ededf0;border-color:#d7d7dd}
.subpage{display:none}
.subpage.show{display:block}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(252px,1fr));gap:14px;align-items:start}
.card{margin:0;background:var(--s1);border:1px solid var(--bd);border-radius:var(--r)}
.card:hover{border-color:var(--bd2)}
.h{display:flex;align-items:center;gap:8px;padding:12px 14px;font-size:11px;font-weight:700;color:var(--tx);cursor:pointer;user-select:none;border-bottom:1px solid var(--bd)}
.h::after{content:"";width:6px;height:6px;flex:none;margin-left:auto;margin-top:-3px;border-right:1.5px solid var(--mu);border-bottom:1.5px solid var(--mu);transform:rotate(45deg)}
.card.collapsed .h::after{transform:rotate(-45deg)}
.card.collapsed>:not(.h){display:none}
.grip{margin-left:-2px;padding:0 2px;color:var(--mu);font-size:14px;line-height:1;cursor:grab;letter-spacing:-3px}
.grip:active{cursor:grabbing}
.row{display:flex;align-items:center;gap:9px;min-height:34px;margin:0 8px;padding:0 6px;border-radius:2px}
.row:hover{background:var(--s2)}
.row label{flex:1;min-width:66px;color:var(--tx)}
.tg{position:relative;width:34px;height:18px;padding:0;border:1px solid var(--bd);border-radius:2px;background:#2b2b33;cursor:pointer}
.tg::after{content:"";position:absolute;top:2px;left:2px;width:12px;height:12px;border-radius:1px;background:#b9b9c1;transition:transform .18s var(--e)}
.tg.on{background:#ededf0;border-color:#d7d7dd}
.tg.on::after{transform:translateX(16px);background:#18181c}
.rg{display:flex;align-items:center;gap:8px;flex:1;min-width:0}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;min-width:60px;height:20px;margin:0;background:none;cursor:pointer}
input[type=range]::-webkit-slider-runnable-track{height:7px;border-radius:1px;background:#ededf0 0 0/var(--p,0%) 100% no-repeat,#2b2b33}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:14px;height:18px;margin-top:-5.5px;border-radius:1px;background:#ededf0;border:1px solid #c9c9d0}
input[type=range]::-moz-range-track{height:7px;border-radius:1px;background:#2b2b33}
input[type=range]::-moz-range-progress{height:7px;border-radius:1px;background:#ededf0}
input[type=range]::-moz-range-thumb{width:14px;height:18px;border-radius:1px;background:#ededf0;border:1px solid #c9c9d0}
.val{min-width:46px;height:26px;line-height:26px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd);text-align:center;font-variant-numeric:tabular-nums;font-size:11px}
.dd,.cp{position:relative}
.ddb,.sw,.hexin,.num{height:26px;border:1px solid var(--bd);border-radius:var(--r);background:var(--s2);color:var(--tx);font:inherit}
.ddb,.sw{display:flex;align-items:center;gap:8px;padding:0 8px;cursor:pointer}
.ddb{justify-content:space-between;min-width:120px}
.ddb:hover,.sw:hover,.open>.ddb,.open>.sw,.hexin:focus,.num:focus{border-color:var(--bd2);outline:0}
.ddb svg{flex:none;transition:transform .2s var(--e)}
.kb{display:flex;align-items:center;gap:7px}
.kbb{min-width:110px;justify-content:center;font-weight:650}
.kbb.listening{position:relative;z-index:9999;border-color:var(--ac2);color:var(--tx)}
.kbm{min-width:34px;color:var(--mu);font-size:11px;white-space:nowrap}
.trap{position:fixed;inset:0;z-index:9998;cursor:crosshair}
.open>.ddb svg{transform:rotate(180deg)}
.sw{padding-left:4px}
.sw i{width:15px;height:15px;border-radius:2px;border:1px solid var(--bd2)}
.sw span{min-width:54px;text-align:left;font-variant-numeric:tabular-nums;font-size:11px}
.num{width:92px;padding:0 8px}
.menu{position:absolute;right:0;top:calc(100% + 4px);z-index:20;min-width:100%;padding:4px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd2);opacity:0;visibility:hidden;transform:translateY(-3px);transform-origin:top right;transition:opacity .12s,transform .16s var(--e),visibility 0s .16s}
.open>.menu{opacity:1;visibility:visible;transform:none;transition-delay:0s}
.up .menu{top:auto;bottom:calc(100% + 4px);transform:translateY(3px);transform-origin:bottom right}
.up.open>.menu{transform:none}
.opt{position:relative;height:26px;padding:0 10px 0 22px;border-radius:2px;line-height:26px;white-space:nowrap;cursor:pointer}
.opt:hover{background:#ededf0;color:#121214}
.opt.sel::before{content:"\2713";position:absolute;left:7px}
.pop{display:grid;gap:10px;width:204px;padding:10px}
.sv{position:relative;height:120px;border-radius:var(--r);cursor:crosshair;touch-action:none;border:1px solid var(--bd)}
.knob{position:absolute;width:12px;height:12px;margin:-6px 0 0 -6px;border:2px solid #fff;border-radius:50%;pointer-events:none}
.hue{width:100%}
.hue::-webkit-slider-runnable-track{background:#f00}
.hexin{width:100%;padding:0 8px;text-transform:uppercase}
.btn{display:block;width:calc(100% - 28px);height:32px;margin:10px 14px 4px;border:1px solid #d7d7dd;border-radius:var(--r);background:#ededf0;color:#121214;font:inherit;font-weight:700;cursor:pointer}
.btn:hover{background:#fff}
.btn:active{background:#d7d7dd}
.btn.done{background:var(--ok);color:#07150d;border-color:var(--ok)}
.btn.ghost{background:var(--s2);color:var(--tx);border-color:var(--bd)}
.btn.ghost:hover{background:var(--s3)}
.btn:disabled{opacity:.6;cursor:wait}
.dash-head{margin:2px 2px 20px}
.dash-eyebrow{color:var(--mu);font-size:10px;font-weight:700;text-transform:uppercase;letter-spacing:.12em}
.dash-title{margin:6px 0 6px;font-size:32px;line-height:1.05;font-weight:700;letter-spacing:-.04em}
.dash-sub{margin:0;color:var(--mu);font-size:12px}
.ext-card{background:var(--s1);border:1px solid var(--bd);border-radius:var(--r);padding:24px}
.ext-top{display:flex;align-items:center;gap:14px}
.ext-ico{width:50px;height:50px;flex:none;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd);display:grid;place-items:center;color:#dfe3ff}
.ext-title{flex:1;min-width:0}
.ext-title h2{margin:0;font-size:20px;font-weight:700;letter-spacing:-.03em}
.ext-title p{margin:3px 0 0;color:var(--mu);font-size:12px}
.badge{display:flex;align-items:center;gap:6px;height:28px;padding:0 10px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd);color:#82f0b5;font-size:11px;font-weight:650;white-space:nowrap}
.badge i{width:6px;height:6px;border-radius:50%;background:currentColor}
.badge.off{color:#ffa1a1}
.ext-status{display:flex;align-items:center;gap:14px;margin-top:20px;padding:14px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd)}
.status-orb{width:36px;height:36px;flex:none;border-radius:var(--r);display:grid;place-items:center;background:var(--s3);border:1px solid var(--bd)}
.status-orb i{width:8px;height:8px;border-radius:50%;background:var(--bad)}
.status-orb.on i{background:var(--ok)}
.ext-status b{display:block;font-size:13px}
.ext-status span{display:block;margin-top:2px;color:var(--mu);font-size:11px}
.ext-meta{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:12px}
.ext-meta>div{padding:12px 14px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd)}
.ext-meta small{display:block;color:var(--mu);font-size:9.5px;font-weight:650;text-transform:uppercase;letter-spacing:.08em}
.ext-meta b{display:block;margin-top:4px;font-size:14px;font-variant-numeric:tabular-nums}
.ext-actions{display:grid;grid-template-columns:1.5fr 1fr 1fr;gap:10px;margin-top:16px}
.ext-actions .btn{width:100%;margin:0}
.stats{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.stat{padding:12px;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd)}
.stat small{display:block;color:var(--mu);font-size:10px}
.stat b{font-size:14px}
.ok{color:var(--ok)}.bad{color:var(--bad)}
.gate{position:fixed;inset:0;z-index:100;background:rgba(8,8,10,.86);display:flex;align-items:center;justify-content:center;padding:16px;overflow:auto}
.gate.hide{display:none}
.modal{width:100%;max-width:470px;background:var(--s1);border:1px solid var(--bd2);border-radius:var(--r);overflow:hidden}
.m-head{display:flex;align-items:center;gap:12px;padding:16px 18px;border-bottom:1px solid var(--bd)}
.m-ico{width:34px;height:34px;flex:none;border-radius:var(--r);background:var(--s2);border:1px solid var(--bd);display:grid;place-items:center}
.m-title{font-size:13px;font-weight:700}
.m-sub{font-size:11px;color:var(--mu)}
.m-tabs{display:grid;grid-template-columns:repeat(3,1fr);gap:4px;margin:14px 18px 0;padding:4px;background:var(--s2);border:1px solid var(--bd);border-radius:var(--r)}
.m-tab{height:30px;border:0;border-radius:2px;background:none;color:var(--mu);font:inherit;font-weight:650;cursor:pointer}
.m-tab.act{background:#ededf0;color:#121214}
.m-body{padding:14px 18px}
.m-pane{display:none;background:var(--s2);border:1px solid var(--bd);border-radius:var(--r);overflow:hidden}
.m-pane.show{display:block}
.m-row{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:11px 13px;border-bottom:1px solid var(--bd)}
.m-row:last-child{border-bottom:0}
.m-row b{display:block;font-weight:650;font-size:12px}
.m-row small{display:block;color:var(--mu);font-size:11px}
.seg{display:flex;background:var(--s2);border:1px solid var(--bd);border-radius:var(--r);padding:2px;gap:2px}
.seg button{height:24px;padding:0 10px;border:0;border-radius:2px;background:none;color:var(--mu);font:inherit;font-size:11px;cursor:pointer}
.seg button.act{background:var(--s3);color:var(--tx)}
.m-foot{display:flex;align-items:center;justify-content:flex-end;gap:8px;padding:14px 18px;border-top:1px solid var(--bd)}
.m-btn{height:32px;padding:0 14px;border-radius:var(--r);font:inherit;font-weight:650;cursor:pointer;border:1px solid var(--bd);background:var(--s2);color:var(--tx)}
.m-btn:hover{background:var(--s3)}
.m-btn.pri{background:#ededf0;color:#121214;border-color:#d7d7dd;display:flex;align-items:center;gap:6px}
.m-btn.danger{background:#3a2020;color:#ffb4a8;border-color:#5a2e2e}
@media(max-width:760px){.topbar{width:calc(100% - 24px);margin-top:12px}.brand span{display:none}.profile{height:40px;padding:0 8px 0 5px}.profile .prof-meta{display:none}.pill{height:30px;padding:0 9px}nav{width:calc(100% - 24px);margin-top:10px;padding:4px}.nav-list{overflow-x:auto;scrollbar-width:none}.nav-list::-webkit-scrollbar{display:none}nav button.tab{flex:0 0 auto;min-width:96px;height:36px}main{padding:18px 12px 32px}.dash-title{font-size:26px}.ext-card{padding:18px}.ext-meta{grid-template-columns:1fr 1fr}.ext-actions{grid-template-columns:1fr}}
@media(prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}

</style>
)HTML"
                R"HTML(</head>
<body>
<div class="gate" id="gate">
  <div class="modal">
    <div class="m-head">
      <div class="m-ico"><svg width="14" height="14" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><path d="M8 1.5l5.5 3.2v6.6L8 14.5l-5.5-3.2V4.7L8 1.5z"/><path d="M2.5 4.7L8 7.9l5.5-3.2M8 7.9v6.6"/></svg></div>
      <div><div class="m-title">External Settings</div><div class="m-sub">Configure startup, cleanup, and panic behavior.</div></div>
    </div>
    <div class="m-tabs">
      <button type="button" class="m-tab act" data-mt="startup">Startup</button>
      <button type="button" class="m-tab" data-mt="cleanup">Cleanup</button>
      <button type="button" class="m-tab" data-mt="panic">Panic</button>
    </div>
    <div class="m-body">
      <div class="m-pane show" id="mp-startup">
        <div class="m-row"><div><b>Auto inject</b><small>Injects on its own once Roblox is open.</small></div><button type="button" class="tg" id="g-autoinject"></button></div>
        <div class="m-row"><div><b>Hide console</b><small>Runs the loader without its console window.</small></div><button type="button" class="tg" id="g-hideconsole"></button></div>
        <div class="m-row"><div><b>Always on top</b><small>Keeps the loader console above other windows.</small></div><button type="button" class="tg" id="g-alwaysontop"></button></div>
      </div>
      <div class="m-pane" id="mp-cleanup">
        <div class="m-row"><div><b>Clean on exit</b><small>Restores FastFlags when the loader closes normally.</small></div><button type="button" class="tg" id="g-cleandestruct"></button></div>
        <div class="m-row"><div><b>Cleanup key</b><small>Restores FastFlags and closes the loader.</small></div><button type="button" class="tg" id="g-cleankeyenabled"></button></div>
        <div class="m-row"><div><b>Cleanup keybind</b><small>Works while other apps are focused.</small></div><button type="button" class="ddb kbb" id="g-cleankey">Delete</button></div>
        <div class="m-row"><div><b>Run cleanup</b><small>Restore files and close now.</small></div><button type="button" class="m-btn" id="g-clean-now">Clean &amp; close</button></div>
      </div>
      <div class="m-pane" id="mp-panic">
        <div class="m-row"><div><b>Panic key</b><small>Closes the loader instantly without cleanup.</small></div><button type="button" class="tg" id="g-panickey"></button></div>
        <div class="m-row"><div><b>Panic keybind</b><small>Works while other apps are focused.</small></div><button type="button" class="ddb kbb" id="g-panickeybind">End</button></div>
        <div class="m-row"><div><b>Run panic</b><small>Close immediately.</small></div><button type="button" class="m-btn danger" id="g-panic-now">Panic now</button></div>
      </div>
    </div>
    <div class="m-foot">
      <button type="button" class="m-btn" id="g-cancel">Cancel</button>
      <button type="button" class="m-btn pri" id="g-launch"><svg width="10" height="10" viewBox="0 0 10 10" fill="currentColor"><path d="M2 1.5l6.5 3.5L2 8.5z"/></svg>Launch</button>
    </div>
  </div>
</div>
<div class="shell">
  <header class="topbar">
    <div class="brand">
      <div class="logo"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M12 2.8l8 4.6v9.2l-8 4.6-8-4.6V7.4l8-4.6z"/><path d="M4 7.4l8 4.6 8-4.6M12 12v9.2"/></svg></div>
      <div><b>polar</b><span>external</span></div>
    </div>
    <div class="top-right">
      <div class="pill" id="pill"><i class="dot"></i><span id="status">Connecting...</span></div>
      <div class="profile" id="profile" title="Click to set Roblox User ID">
        <div class="av-wrap"><img class="av" id="av-img" alt=""><i class="av-dot" id="av-dot"></i></div>
        <div class="prof-meta"><div class="prof-name" id="prof-name">Roblox Profile</div><div class="prof-sub" id="prof-sub">Disconnected</div></div>
      </div>
    </div>
  </header>
  <nav id="nav"><div class="nav-list" id="nav-list"><i class="glider" id="glider"></i></div></nav>
  <main id="main"></main>
</div>
)HTML"
               R"HTML(<script>
const $=s=>document.querySelector(s);
const el=(t,c,h)=>{const e=document.createElement(t);if(c)e.className=c;if(h!==undefined)e.innerHTML=h;return e};
const CHEV='<svg width="8" height="5" viewBox="0 0 8 5"><path d="M1 1l3 3 3-3" fill="none" stroke="currentColor" stroke-width="1.4"/></svg>';
const VK={1:'LMB',2:'RMB',4:'MMB',5:'M4',6:'M5',8:'Backspace',9:'Tab',13:'Enter',16:'Shift',17:'Ctrl',18:'Alt',19:'Pause',20:'Caps',27:'Esc',32:'Space',33:'PgUp',34:'PgDn',35:'End',36:'Home',37:'Left',38:'Up',39:'Right',40:'Down',45:'Insert',46:'Delete',186:';',187:'=',188:',',189:'-',190:'.',191:'/',192:'`',219:'[',220:'\\',221:']',222:"'"};
for(let i=48;i<=57;i++)VK[i]=String.fromCharCode(i);
for(let i=65;i<=90;i++)VK[i]=String.fromCharCode(i);
for(let i=96;i<=105;i++)VK[i]='Num'+(i-96);
for(let i=112;i<=123;i++)VK[i]='F'+(i-111);
const vkName=v=>VK[v]||('VK '+v);
const S=[
{id:'combat',t:'Combat',r:[
['h','Aim Assist'],['t','aimbot.enabled','Enabled'],['k','aimbot.keybind','Keybind'],['s','aimbot.activation_mode','Activation type',[[0,'Hold'],[1,'Toggle'],[2,'Always']]],
['s','aimbot.mode','Method',[[0,'Camera'],[1,'Mouse aim']]],['s','aimbot.hitbox','Hitbox',[[0,'Head'],[1,'Torso'],[2,'Legs'],[3,'Arms']]],
['t','aimbot.nearest_part','Nearest part'],['t','aimbot.closest_point','Closest point'],['t','aimbot.sticky_target','Sticky target'],
['h','Prediction'],['t','aimbot.enable_smoothing','Smoothing'],['r','aimbot.smooth_x','Smooth X',0,30,.1],['r','aimbot.smooth_y','Smooth Y',0,30,.1],
['t','aimbot.enable_prediction','Prediction'],['r','aimbot.prediction_x','Prediction X',0,20,.1],['r','aimbot.prediction_y','Prediction Y',0,20,.1],
['h','Field of view'],['r','aimbot.fov','FOV',10,600,1],['t','aimbot.draw_fov','Draw FOV'],['c','aimbot.fov_color','FOV color'],
['h','Silent aim'],['t','aimbot.silentaim','Enabled'],['k','aimbot.silentaim_keybind','Keybind'],['s','aimbot.silentaim_activation_mode','Activation type',[[0,'Hold'],[1,'Toggle'],[2,'Always']]],
['s','aimbot.silentaim_part','Target part',[[0,'Head'],[1,'Torso'],[2,'Legs'],[3,'Arms']]],['t','aimbot.silentaim_nearest_part','Nearest point'],['t','aimbot.silentaim_closest_point','Closest point'],
['h','Raycast silent aim'],['t','aimbot.silentaim_raycast','Use raycast hook'],['x','aimbot.silentaim_raycast_ready','Hook'],['x','aimbot.silentaim_raycast_calls','Calls'],['x','aimbot.silentaim_raycast_redirects','Redirects'],['x','aimbot.silentaim_raycast_mode','Ray arg'],['x','aimbot.silentaim_raycast_failure','Last error'],['b','raycast_test','Test hook now'],
['h','Silent FOV'],['t','aimbot.silentaim_draw_fov','Draw FOV'],['r','aimbot.silentaim_fov','FOV',10,600,1],['c','aimbot.silentaim_fov_color','FOV color'],
['h','Target tracer'],['t','aimbot.silentaim_tracer','Enabled'],['c','aimbot.silentaim_tracer_color','Tracer color'],
['h','Accuracy'],['r','aimbot.silentaim_hitchance','Hitchance',1,100,1]]},
{id:'visual',t:'Visual',r:[
['h','General'],['t','visuals.masterswitch','Master switch'],
['h','Box'],['t','visuals.box_enabled','Bounding box'],['c','visuals.box_color','Box color'],['t','visuals.box_filled','Filled box'],['c','visuals.box_filled_color','Fill color'],
['h','Skeleton'],['t','visuals.skeleton_enabled','Skeleton'],['c','visuals.skeleton_color','Skeleton color'],
['h','Text'],['t','visuals.name_enabled','Username'],['c','visuals.name_color','Name color'],['t','visuals.distance_enabled','Distance'],['c','visuals.distance_color','Distance color'],
['h','Health'],['t','visuals.health_bar_enabled','Health bar'],['t','visuals.dynamic_health_color','Dynamic colors'],['t','visuals.health_text_enabled','Numeric health'],['c','visuals.health_bar_color','Health color'],
['h','Lines and marks'],['t','visuals.snaplines_enabled','Snaplines'],['c','visuals.snaplines_color','Snaplines color'],['t','visuals.head_dot_enabled','Head dot'],['c','visuals.head_dot_color','Head dot color'],
['h','Target'],['t','visuals.target_color_enabled','Target color'],['c','visuals.target_color','Target highlight color']]},
{id:'utilities',t:'Utilities',r:[
['h','Performance'],['t','settings.fps_unlock_enabled','FPS unlock (memory patch)'],['n','settings.target_fps','Target FPS',60,10000,1],['t','settings.vsync','VSync'],
['h','Loader (live)'],['t','launch.hide_console','Hide console'],['t','launch.always_on_top','Console always on top'],['t','launch.autoinject','Auto launch on open'],
['t','launch.cleanup_on_exit','Restore files on exit'],['t','launch.panic_key_enabled','Panic hotkey'],['k','launch.panic_keybind','Panic key'],
['t','launch.cleanup_key_enabled','Cleanup hotkey'],['k','launch.cleanup_keybind','Cleanup key'],
['h','Tools'],['b','save_settings','Save settings'],['b','cleanup','Clean &amp; close'],['b','panic','Panic now'],['b','fastflags','Deploy FastFlags (remove 240 cap)']]}
];
const H={'Content-Type':'application/x-www-form-urlencoded'};
const enc=encodeURIComponent;
async function action(name,extra=''){
  if(name==='save_settings'){await saveOptions();return {ok:true}}
  const r=await fetch('/api/action',{method:'POST',headers:H,body:'action='+enc(name)+(extra?'&'+extra:''),keepalive:true});
  const data=await r.json().catch(()=>({}));
  if(!r.ok||!data.ok)throw new Error(data.error||'Action failed');
  return data;
}
const ctl={},pend={},subpages={};let timer=0,busy=0,gen=0,cur=null,suppressCtx=0,openSettings=()=>{},updateProfile=()=>{},latestLaunch={},showCombat=()=>{},saveOptions=async()=>{},persistOptions=async()=>{};
function register(k,c){if(!ctl[k])ctl[k]=c;else{if(!Array.isArray(ctl[k]))ctl[k]=[ctl[k]];ctl[k].push(c)}}
function send(k,v){pend[k]=v;gen++;if(!timer)timer=setTimeout(flush,50)}
async function flush(){
  timer=0;const items=Object.entries(pend);for(const[k]of items)delete pend[k];
  busy++;
  try{
    await fetch('/api/set',{method:'POST',headers:H,body:items.map(([k,v])=>enc(k)+'='+enc(v)).join('&')});
    if(items.some(([k])=>k.startsWith('launch.')))persistOptions();
  }catch(e){}
  finally{busy--;gen++}
}
persistOptions=async()=>{
  try{
    const st=await(await fetch('/api/state',{cache:'no-store'})).json();
    const pairs=[];
    for(const section of ['aimbot','visuals','settings','launch']){
      for(const k in st[section]||{}){
        if(k==='started'||k==='settings_open'||k==='toggled'||k.startsWith('silentaim_raycast_'))continue;
        const v=st[section][k];
        pairs.push(enc(section+'.'+k)+'='+enc(typeof v==='boolean'?(v?'1':'0'):v));
      }
    }
    await fetch('/api/settings/save',{method:'POST',headers:H,body:pairs.join('&')});
  }catch(e){}
};
function closeAll(){if(cur){cur.classList.remove('open');cur=null}}
function pop(w,m){
  if(cur===w){closeAll();return}
  closeAll();
  const r=w.getBoundingClientRect(),h=m.offsetHeight+8;
  w.classList.toggle('up',r.bottom+h>innerHeight&&r.top>h);
  w.classList.add('open');cur=w;
}
document.addEventListener('pointerdown',e=>{if(cur&&!cur.contains(e.target))closeAll()});
document.addEventListener('keydown',e=>{if(e.key==='Escape')closeAll()});
document.addEventListener('contextmenu',e=>{if(suppressCtx){suppressCtx=0;e.preventDefault();e.stopPropagation()}},true);
const clamp=x=>Math.max(0,Math.min(1,x));
const hsv2rgb=(h,s,v)=>{const f=n=>{const k=(n+h/60)%6;return v-v*s*Math.max(0,Math.min(k,4-k,1))};return[f(5),f(3),f(1)].map(x=>Math.round(x*255))};
const rgb2hsv=(r,g,b)=>{r/=255;g/=255;b/=255;const M=Math.max(r,g,b),m=Math.min(r,g,b),d=M-m;let h=0;if(d){h=M===r?((g-b)/d)%6:M===g?(b-r)/d+2:(r-g)/d+4;h*=60;if(h<0)h+=360}return[h,M?d/M:0,M]};
const hex2rgb=x=>[0,2,4].map(i=>parseInt(x.substr(i,2),16)||0);
const rgb2hex=a=>a.map(n=>n.toString(16).padStart(2,'0')).join('');
)HTML"
               R"HTML(const make={
t:([,k])=>{
  const b=el('button','tg');b.type='button';let v=false;
  const set=x=>{v=!!x;b.classList.toggle('on',v)};
  b.onclick=()=>{set(!v);send(k,v?'1':'0')};
  return{node:b,set};
},
k:([,k])=>{
  const w=el('div','dd kb'),b=el('button','ddb kbb'),modeLabel=el('span','kbm'),m=el('div','menu');
  const modeKey=k==='aimbot.keybind'?'aimbot.activation_mode':'';
  b.type='button';b.title=modeKey?'Click to bind a key, right-click for hold / toggle / always':'Click to bind a key';
  modeLabel.title='Right-click the keybind for hold / toggle / always';
  if(!modeKey)modeLabel.style.display='none';
  const modes=[['Hold',0],['Toggle',1],['Always',2]];
  let key=2,mode=0,toggled=false,listening=false,trap=null;
  const opts=modes.map(([label,val])=>{
    const n=el('div','opt',label);n.dataset.v=String(val);
    n.onclick=()=>{mode=val;if(modeKey)send(modeKey,val);paint();closeAll()};
    m.append(n);return n;
  });
  const paint=()=>{
    b.textContent=listening?'Press a key...':vkName(key);
    b.classList.toggle('listening',listening);
    if(modeKey)modeLabel.textContent=modes[mode][0]+(mode===1?(toggled?' - on':' - off'):'');
    opts.forEach(n=>n.classList.toggle('sel',+n.dataset.v===mode));
  };
  const set=x=>{key=+x;paint()};
  const setMode=x=>{mode=Math.max(0,Math.min(2,+x||0));paint()};
  const setToggled=x=>{toggled=!!x;paint()};
  const stop=()=>{
    if(!listening)return;
    listening=false;
    document.removeEventListener('keydown',onKey,true);
    document.removeEventListener('pointerdown',onPointer,true);
    if(trap){trap.remove();trap=null}
    paint();
  };
  const choose=v=>{set(v);send(k,key);stop()};
  const onKey=e=>{
    if(!listening)return;
    e.preventDefault();e.stopPropagation();
    if(e.key==='Escape'){stop();return}
    const vk=e.keyCode||e.which;
    if(vk)choose(vk);
  };
  const onPointer=e=>{
    if(!listening||e.target===b)return;
    const map={0:1,1:4,2:2,3:5,4:6},vk=map[e.button];
    if(!vk)return;
    e.preventDefault();e.stopPropagation();
    if(e.button===2)suppressCtx=1;
    choose(vk);
  };
  const start=()=>{
    if(listening)return;
    listening=true;
    trap=el('div','trap');
    trap.oncontextmenu=e=>e.preventDefault();
    document.body.append(trap);
    document.addEventListener('keydown',onKey,true);
    document.addEventListener('pointerdown',onPointer,true);
    paint();
  };
  b.onclick=()=>{listening?stop():start()};
  b.oncontextmenu=e=>{
    e.preventDefault();
    if(listening){choose(2);return}
    if(modeKey)pop(w,m);
  };
  w.append(b,modeLabel,m);
  paint();
  return{node:w,set,setMode,setToggled};
},
r:([,k,,min,max,st])=>{
  const w=el('div','rg'),i=el('input'),o=el('span','val');let d=0;
  i.type='range';i.min=min;i.max=max;i.step=st;
  const paint=()=>{i.style.setProperty('--p',(i.value-min)/(max-min)*100+'%');o.textContent=(+i.value).toFixed(st<1?1:0)};
  i.oninput=()=>{paint();send(k,i.value)};
  i.onpointerdown=()=>{d=1;addEventListener('pointerup',()=>d=0,{once:true})};
  w.append(i,o);
  return{node:w,set:x=>{if(d)return;i.value=x;paint()}};
},
n:([,k,,min,max,st])=>{
  const i=el('input','num');i.type='number';i.min=min;i.max=max;i.step=st;
  i.oninput=()=>send(k,i.value);
  return{node:i,set:x=>{if(document.activeElement!==i)i.value=x}};
},
x:([,k])=>{
  const b=el('span','val');b.textContent='-';b.style.minWidth='140px';b.style.textAlign='left';b.style.fontSize='10.5px';
  const fmt=v=>{
    if(k.endsWith('_ready'))return v?'installed':'not installed';
    if(k.endsWith('_failure'))return v?String(v):'ok';
    if(k.endsWith('_mode')){const n={0:'not detected',1:'r9',2:'r8',3:'rdx',4:'rcx',5:'arg5',6:'arg6',7:'xmm0'};return n[v]!==undefined?n[v]:String(v);}
    if(v===true||v===false)return v?'on':'off';
    return v===undefined?'-':String(v);
  };
  return{node:b,set:v=>{b.textContent=fmt(v)}};
},
s:([,k,,o])=>{
  const w=el('div','dd'),b=el('button','ddb'),m=el('div','menu');b.type='button';let v;
  const set=x=>{v=String(x);const f=o.find(a=>String(a[0])===v);b.innerHTML='<span>'+(f?f[1]:v)+'</span>'+CHEV;[...m.children].forEach(n=>n.classList.toggle('sel',n.dataset.v===v))};
  o.forEach(a=>{const n=el('div','opt',a[1]);n.dataset.v=String(a[0]);n.onclick=()=>{set(a[0]);send(k,v);closeAll()};m.append(n)});
  b.onclick=()=>pop(w,m);
  w.append(b,m);set(o[0][0]);
  return{node:w,set};
},
c:([,k])=>{
  const w=el('div','cp'),b=el('button','sw'),chip=el('i'),hx=el('span'),m=el('div','menu pop'),sv=el('div','sv'),kn=el('i','knob'),hu=el('input','hue'),hi=el('input','hexin');
  b.type='button';hu.type='range';hu.min=0;hu.max=360;hu.step=1;hi.maxLength=7;hi.spellcheck=false;
  let h=0,s=0,v=0,d=0;
  const hex=()=>rgb2hex(hsv2rgb(h,s,v));
  const paint=()=>{
    const x=hex();
    sv.style.background='linear-gradient(to top,#000,transparent),linear-gradient(to right,#fff,hsl('+h+',100%,50%))';
    kn.style.left=s*100+'%';kn.style.top=(1-v)*100+'%';hu.value=h;
    chip.style.background='#'+x;hx.textContent='#'+x.toUpperCase();
    if(document.activeElement!==hi)hi.value=x;
  };
  const pick=e=>{const r=sv.getBoundingClientRect();s=clamp((e.clientX-r.left)/r.width);v=1-clamp((e.clientY-r.top)/r.height);paint();send(k,hex())};
  sv.onpointerdown=e=>{d=1;sv.setPointerCapture(e.pointerId);pick(e)};
  sv.onpointermove=e=>{if(d)pick(e)};
  sv.onpointerup=()=>{d=0};
  hu.oninput=()=>{h=+hu.value;paint();send(k,hex())};
  hu.onpointerdown=()=>{d=1;addEventListener('pointerup',()=>d=0,{once:true})};
  hi.oninput=()=>{const x=hi.value.replace('#','');if(/^[0-9a-f]{6}$/i.test(x)){[h,s,v]=rgb2hsv(...hex2rgb(x));paint();send(k,x.toLowerCase())}};
  b.onclick=()=>pop(w,m);
  sv.append(kn);b.append(chip,hx);m.append(sv,hu,hi);w.append(b,m);paint();
  return{node:w,set:x=>{if(d||x===hex())return;[h,s,v]=rgb2hsv(...hex2rgb(x));paint()}};
}};
)HTML"
                R"HTML(const nav=$('#nav-list'),main=$('#main'),glider=$('#glider'),pages={},tabs={};let activeTab='';
function placeGlider(btn){
  if(!btn)return;
  glider.style.width=btn.offsetWidth+'px';
  glider.style.height=btn.offsetHeight+'px';
  glider.style.transform='translate('+btn.offsetLeft+'px,'+btn.offsetTop+'px)';
}
function show(id){
  closeAll();
  activeTab=id;
  for(const k in pages){pages[k].classList.toggle('show',k===id);tabs[k].classList.toggle('act',k===id)}
  placeGlider(tabs[id]);
  requestAnimationFrame(()=>placeGlider(tabs[id]));
}
function addTab(id,title){
  const p=el('div','page'),b=el('button','tab',title);
  b.onclick=()=>show(id);nav.append(b);main.append(p);pages[id]=p;tabs[id]=b;return p;
}
nav.addEventListener('pointerover',e=>{const b=e.target.closest('button.tab');if(b&&b!==tabs[activeTab])placeGlider(b)});
nav.addEventListener('pointerout',e=>{
  const b=e.target.closest('button.tab');if(!b)return;
  const to=e.relatedTarget;
  if(!to||!to.closest||!to.closest('button.tab'))placeGlider(tabs[activeTab]);
});
nav.addEventListener('pointerleave',()=>placeGlider(tabs[activeTab]));
addEventListener('resize',()=>placeGlider(tabs[activeTab]));
addEventListener('load',()=>placeGlider(tabs[activeTab]));
{
  const p=addTab('dashboard','Dashboard');p.classList.add('dashpage');
  p.innerHTML='<div class="dash-head">'+
    '<div class="dash-eyebrow">Overview</div>'+
    '<h1 class="dash-title">Dashboard</h1>'+
    '<p class="dash-sub">Your product and whether it\'s running.</p>'+
  '</div>'+
  '<section class="ext-card">'+
    '<div class="ext-top">'+
      '<div class="ext-ico"><svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><rect x="2.5" y="4" width="19" height="13" rx="2.5"/><path d="M8 21h8M12 17v4"/></svg></div>'+
      '<div class="ext-title"><h2>External</h2><p>Standalone program, no executor needed</p></div>'+
      '<div class="badge off" id="ext-badge"><i></i><span id="ext-badge-txt">Idle</span></div>'+
    '</div>'+
    '<div class="ext-status">'+
      '<div class="status-orb" id="ext-orb"><i></i></div>'+
      '<div><b id="ext-state">Waiting for Roblox</b><span id="ext-detail">Start Roblox to connect</span></div>'+
    '</div>'+
    '<div class="ext-meta">'+
      '<div><small>Process ID</small><b id="ext-pid">-</b></div>'+
      '<div><small>Viewport</small><b id="ext-view">-</b></div>'+
      '<div><small>Entities</small><b id="ext-ent">-</b></div>'+
    '</div>'+
    '<div class="ext-actions">'+
      '<button type="button" class="btn" id="ext-config">Open config</button>'+
      '<button type="button" class="btn ghost" id="ext-settings">Settings</button>'+
      '<button type="button" class="btn ghost" id="ext-download">Download</button>'+
    '</div>'+
  '</section>';
  p.querySelector('#ext-config').onclick=()=>showCombat();
  p.querySelector('#ext-settings').onclick=()=>openSettings();
  const dl=p.querySelector('#ext-download');
  dl.onclick=async()=>{
    const label=dl.textContent;dl.disabled=true;
    try{
      const r=await fetch('/api/state',{cache:'no-store'});
      if(!r.ok)throw new Error('Download failed');
      const state=await r.json();
      let launch={};try{launch=JSON.parse(localStorage.getItem('rb_launch_cfg')||'{}')}catch(e){}
      const blob=new Blob([JSON.stringify({...state,launch},null,2)],{type:'application/json'});
      const url=URL.createObjectURL(blob),a=el('a');
      a.href=url;a.download='polar-config.json';document.body.append(a);a.click();a.remove();
      setTimeout(()=>URL.revokeObjectURL(url),1000);
      dl.textContent='Downloaded';dl.classList.add('done');
    }catch(e){dl.textContent='Download failed'}
    finally{dl.disabled=false;setTimeout(()=>{dl.textContent=label;dl.classList.remove('done')},1800)}
  };
}
{
  const p=addTab('combat','Combat'),subnav=el('div','subnav');
  const showSub=id=>{
    for(const k in subpages)subpages[k].classList.toggle('show',k===id);
    [...subnav.children].forEach(b=>b.classList.toggle('act',b.dataset.sub===id));
    main.scrollTop=0;
  };
  S.forEach(sec=>{
    const b=el('button','',sec.t);b.type='button';b.dataset.sub=sec.id;b.onclick=()=>showSub(sec.id);
    subnav.append(b);
    const view=el('div','subpage'),grid=el('div','grid');view.append(grid);p.append(view);subpages[sec.id]=view;
    let card=null,i=0;
    sec.r.forEach(r=>{
      if(r[0]==='h'){
        card=el('div','card');
        card.dataset.id=sec.id+'-'+r[1].replace(/[^a-z0-9]/gi,'');
        const thisCard=card,head=el('div','h'),grip=el('span','grip','::');
        head.append(grip,el('span','',r[1]));
        head.onclick=()=>thisCard.classList.toggle('collapsed');
        grip.onclick=e=>e.stopPropagation();
        grip.draggable=true;
        grip.ondragstart=e=>{
          e.dataTransfer.setData('text/plain',thisCard.dataset.id);
          e.dataTransfer.effectAllowed='move';
          e.dataTransfer.setDragImage(thisCard,16,12);
        };
        card.append(head);grid.append(card);return;
      }
      if(r[0]==='b'){
        const b=el('button','btn',r[2]);b.style.setProperty('--i',i++);
        b.onclick=async()=>{
          try{await action(r[1]);
            b.textContent='Deployed';b.classList.add('done');
            setTimeout(()=>{b.textContent=r[2];b.classList.remove('done')},1400)}catch(e){b.textContent='Failed';setTimeout(()=>{b.textContent=r[2]},1400)}
        };
        card.append(b);return;
      }
      const row=el('div','row'),c=make[r[0]](r);
      row.style.setProperty('--i',i++);
      row.append(el('label','',r[2]),c.node);register(r[1],c);card.append(row);
    });
    const orderKey='rb_card_order_'+sec.id;
    const saved=(localStorage.getItem(orderKey)||'').split(',').filter(Boolean);
    saved.forEach(id=>{const c=grid.querySelector('[data-id="'+id+'"]');if(c)grid.append(c)});
    grid.ondragover=e=>e.preventDefault();
    grid.ondrop=e=>{
      e.preventDefault();
      const id=e.dataTransfer.getData('text/plain');
      const dragged=grid.querySelector('[data-id="'+id+'"]');
      const target=e.target.closest?.('.card');
      if(!dragged||!target||dragged===target)return;
      const rect=target.getBoundingClientRect();
      grid.insertBefore(dragged,(e.clientY-rect.top)/rect.height>.5?target.nextSibling:target);
      localStorage.setItem(orderKey,[...grid.children].map(c=>c.dataset.id).join(','));
    };
  });
  p.prepend(subnav);
  showCombat=()=>{show('combat');showSub('combat')};
  showSub('combat');
}
register('aimbot.activation_mode',{set:v=>{const l=Array.isArray(ctl['aimbot.keybind'])?ctl['aimbot.keybind']:[ctl['aimbot.keybind']];l.forEach(c=>c.setMode?.(v))}});
register('aimbot.toggled',{set:v=>{const l=Array.isArray(ctl['aimbot.keybind'])?ctl['aimbot.keybind']:[ctl['aimbot.keybind']];l.forEach(c=>c.setToggled?.(v))}});
)HTML"
                R"HTML({
  const grid=subpages.utilities.querySelector('.grid'),card=el('div','card');
  card.dataset.id='utilities-CloudConfigs';
  const head=el('div','h'),grip=el('span','grip','::');
  head.append(grip,el('span','','Cloud configs'));
  head.onclick=()=>card.classList.toggle('collapsed');
  grip.onclick=e=>e.stopPropagation();
  grip.draggable=true;
  grip.ondragstart=e=>{e.dataTransfer.setData('text/plain',card.dataset.id);e.dataTransfer.effectAllowed='move';e.dataTransfer.setDragImage(card,16,12)};
  card.append(head);
  const nameInput=el('input','num'),list=el('select','num');
  nameInput.type='text';nameInput.placeholder='Config name';nameInput.style.width='100%';list.style.width='100%';
  const actions=el('div');actions.style.cssText='display:grid;grid-template-columns:1fr 1fr;gap:6px;margin:8px';
  const btn=(label,fn)=>{const b=el('button','btn ghost',label);b.type='button';b.style.cssText='width:100%;margin:0';b.onclick=fn;actions.append(b)};
  const refreshList=async()=>{
    try{
      const names=await(await fetch('/api/configs',{cache:'no-store'})).json();
      list.innerHTML='';names.forEach(n=>{const o=el('option');o.value=n;o.textContent=n;list.append(o)});
    }catch(e){}
  };
  btn('Save',async()=>{
    const n=nameInput.value.trim()||list.value||'default';
    try{
      const st=await(await fetch('/api/state',{cache:'no-store'})).json();
      const r=await fetch('/api/config',{method:'POST',headers:H,body:'name='+enc(n)+'&data='+enc(JSON.stringify(st))});
      if(!r.ok)throw 0;
      nameInput.value=n;await refreshList();
    }catch(e){}
  });
  btn('Load',async()=>{
    const n=list.value||nameInput.value.trim();if(!n)return;
    try{
      const st=await(await fetch('/api/config?name='+enc(n),{cache:'no-store'})).json();
      for(const k in ctl){let v=st;for(const p of k.split('.'))v=v?.[p];if(v!==undefined){const l=Array.isArray(ctl[k])?ctl[k]:[ctl[k]];l.forEach(c=>c.set(v))}}
      nameInput.value=n;
    }catch(e){}
  });
  btn('Delete',async()=>{
    const n=list.value||nameInput.value.trim();if(!n)return;
    try{await fetch('/api/config',{method:'POST',headers:H,body:'name='+enc(n)+'&delete=1'});await refreshList()}catch(e){}
  });
  btn('Refresh',refreshList);
  const r1=el('div','row');r1.append(el('label','','Name'),nameInput);
  const r2=el('div','row');r2.append(el('label','','Saved'),list);
  card.append(r1,r2,actions);grid.append(card);
  refreshList();
}
let connectedSince=0;
function elapsed(t){
  const d=Math.max(0,Math.floor((Date.now()-t)/1000));
  if(d<60)return d+'s';
  const m=Math.floor(d/60);
  if(m<60)return m+' min';
  return Math.floor(m/60)+'h '+(m%60)+'m';
}
function dashState(s){
  const on=!!s.attached;
  $('#pill').classList.toggle('on',on);
  $('#status').textContent=on?'Connected':'Connecting...';
  $('#av-dot').classList.toggle('on',on);
  $('#prof-sub').textContent=on?'Connected':'Disconnected';
  $('#ext-badge').classList.toggle('off',!on);
  $('#ext-badge-txt').textContent=on?'Active':'Idle';
  $('#ext-orb').classList.toggle('on',on);
  $('#ext-state').textContent=on?'Connected':'Not running';
  $('#ext-detail').textContent=on?'Running for '+elapsed(connectedSince||Date.now()):'Waiting for Roblox';
  $('#ext-pid').textContent=s.pid||'-';
  $('#ext-view').textContent=s.width&&s.height?s.width+' x '+s.height:'-';
  $('#ext-ent').textContent=s.entities??'-';
}
async function refresh(){
  if(busy||timer)return;const g=gen;
  try{
    const st=await(await fetch('/api/state',{cache:'no-store'})).json();
    if(g!==gen)return;
    for(const k in ctl){let v=st;for(const p of k.split('.'))v=v?.[p];if(v!==undefined){const list=Array.isArray(ctl[k])?ctl[k]:[ctl[k]];list.forEach(c=>c.set(v))}}
    const s=st.status;
    if(s.attached){if(!connectedSince)connectedSince=Date.now()}else connectedSince=0;
    dashState(s);
    updateProfile(s.local_player,s.user_id,true);
    latestLaunch=st.launch||{};
  }catch(e){
    $('#pill').classList.remove('on');$('#status').textContent='Disconnected';
    $('#av-dot').classList.remove('on');$('#prof-sub').textContent='Disconnected';
    $('#ext-badge').classList.add('off');$('#ext-badge-txt').textContent='Offline';
    $('#ext-orb').classList.remove('on');$('#ext-state').textContent='Panel offline';
    $('#ext-detail').textContent='Could not reach the local server';
    updateProfile('',0,false);
  }
}
{
  const defAv='data:image/svg+xml;utf8,'+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><rect width="32" height="32" fill="#3c3c3e"/><circle cx="16" cy="12" r="5" fill="#8e8e93"/><path d="M6 28c0-5.5 4.5-9 10-9s10 3.5 10 9" fill="#8e8e93"/></svg>');
  const av=$('#av-img'),pn=$('#prof-name');
  let manualUid=localStorage.getItem('rb_uid')||'';
  let lastUid='',lastName='';
  updateProfile=(name,uid,connected)=>{
    const detected=uid?String(uid):'';
    const useUid=detected||manualUid;
    const known=name&&name!=='unknown'&&name!=='';
    if(known){lastName=name;pn.textContent=name}
    else if(useUid)pn.textContent='User #'+useUid;
    else pn.textContent='Roblox Profile';
    pn.title='Detected from Roblox'+(useUid?' - click to override':'');
    $('#prof-sub').textContent=connected?(known?'Detected account':'Connected'):'Disconnected';
    if(useUid&&useUid!==lastUid){
      lastUid=useUid;
      av.onerror=()=>{av.src=defAv};
      fetch('https://thumbnails.roblox.com/v1/users/avatar-headshot?userIds='+encodeURIComponent(useUid)+'&size=150x150&format=Png&isCircular=true')
        .then(r=>r.json()).then(d=>{const u=d?.data?.[0]?.imageUrl;av.src=u||defAv}).catch(()=>{av.src=defAv});
    }else if(!useUid){lastUid='';av.src=defAv}
  };
  $('#profile').onclick=()=>{
    const v=prompt('Override Roblox User ID (empty = use detected account):',manualUid);
    if(v!==null){manualUid=v.trim();localStorage.setItem('rb_uid',manualUid);updateProfile(lastName,0,$('#av-dot').classList.contains('on'))}
  };
  updateProfile('',0,false);
}
{
  const gate=$('#gate');let cfg={};
  try{cfg=JSON.parse(localStorage.getItem('rb_launch_cfg')||'{}')}catch(e){}
  const firstVisit=!localStorage.getItem('rb_launch_cfg')&&!localStorage.getItem('rb_visited');
  if(!firstVisit)gate.classList.add('hide');
  const tgs=['autoinject','hideconsole','alwaysontop','cleandestruct','cleankeyenabled','panickey'];
  const tgKeys={autoinject:'launch.autoinject',hideconsole:'launch.hide_console',alwaysontop:'launch.always_on_top',cleandestruct:'launch.cleanup_on_exit',cleankeyenabled:'launch.cleanup_key_enabled',panickey:'launch.panic_key_enabled'};
  const syncGate=()=>{
    tgs.forEach(k=>{
      const p=tgKeys[k].split('.'),v=latestLaunch[p[0]]?.[p[1]];
      if(v===undefined)return;
      cfg[k]=!!v;$('#g-'+k).classList.toggle('on',cfg[k]);
    });
  };
  tgs.forEach(k=>{
    const b=$('#g-'+k);
    b.classList.toggle('on',!!cfg[k]);
    b.onclick=()=>{cfg[k]=!cfg[k];b.classList.toggle('on',cfg[k]);send(tgKeys[k],cfg[k]?'1':'0')};
  });
  const keyName=e=>e.key===' '?'Space':e.key.length===1?e.key.toUpperCase():e.key;
  const bindKey=(id,k,def)=>{
    const b=$(id);let listening=false;
    const paint=()=>{b.textContent=listening?'Press a key...':(cfg[k]||def);b.classList.toggle('listening',listening)};
    const stop=()=>{if(!listening)return;listening=false;document.removeEventListener('keydown',onKey,true);paint()};
    const onKey=e=>{
      e.preventDefault();e.stopPropagation();
      if(e.key==='Escape'){stop();return}
      const vk=e.keyCode||e.which;if(!vk)return;
      cfg[k]=keyName(e);cfg[k+'Vk']=vk;stop();
    };
    b.onclick=()=>{if(listening){stop();return}listening=true;paint();document.addEventListener('keydown',onKey,true)};
    b.onblur=stop;paint();
  };
  bindKey('#g-cleankey','cleankey','Delete');
  bindKey('#g-panickeybind','panickeybind','End');
  const selectTab=t=>{
    document.querySelectorAll('.m-tab').forEach(x=>x.classList.toggle('act',x===t));
    document.querySelectorAll('.m-pane').forEach(p=>p.classList.toggle('show',p.id==='mp-'+t.dataset.mt));
  };
  document.querySelectorAll('.m-tab').forEach(t=>t.onclick=()=>selectTab(t));
  const save=()=>localStorage.setItem('rb_launch_cfg',JSON.stringify(cfg));
  const close=()=>{gate.classList.add('hide');localStorage.setItem('rb_visited','1');send('launch.settings_open','0')};
  openSettings=()=>{syncGate();gate.classList.remove('hide');send('launch.settings_open','1')};
  saveOptions=async()=>{
    save();gate.classList.add('hide');localStorage.setItem('rb_visited','1');
    send('launch.autoinject',cfg.autoinject?'1':'0');
    send('launch.hide_console',cfg.hideconsole?'1':'0');
    send('launch.always_on_top',cfg.alwaysontop?'1':'0');
    send('launch.cleanup_on_exit',cfg.cleandestruct?'1':'0');
    send('launch.panic_key_enabled',cfg.panickey?'1':'0');
    send('launch.panic_keybind',String(cfg.panickeybindVk||0));
    send('launch.cleanup_key_enabled',cfg.cleankeyenabled?'1':'0');
    send('launch.cleanup_keybind',String(cfg.cleankeyVk||0));
    send('launch.settings_open','0');
    clearTimeout(timer);timer=0;await flush();
    await persistOptions();
  };
  const doLaunch=async()=>{
    await saveOptions();
    try{await action('launch')}catch(e){}
  };
  $('#g-clean-now').onclick=async()=>{
    save();close();
    try{await action('cleanup')}catch(e){}
  };
  $('#g-panic-now').onclick=async()=>{
    close();
    try{await action('panic')}catch(e){}
  };
  if(cfg.autoinject)doLaunch();
  $('#g-launch').onclick=doLaunch;
  $('#g-cancel').onclick=close;
}
show('dashboard');
setInterval(refresh,1000);refresh();
</script>
</body>
</html>)HTML";
    }

    void send_all( SOCKET client, const std::string& data )
    {
        std::size_t offset = 0;
        while ( offset < data.size( ) )
        {
            const int sent = ::send( client, data.data( ) + offset, static_cast< int >( data.size( ) - offset ), 0 );
            if ( sent <= 0 )
                return;
            offset += static_cast< std::size_t >( sent );
        }
    }

    void send_response( SOCKET client, int code, const char* content_type, const std::string& body )
    {
        const char* reason = code == 200 ? "OK" : code == 204 ? "No Content" : code == 404 ? "Not Found" : "Bad Request";

        std::ostringstream headers;
        headers << "HTTP/1.1 " << code << " " << reason << "\r\n";
        headers << "Content-Type: " << content_type << "\r\n";
        headers << "Content-Length: " << body.size( ) << "\r\n";
        headers << "Cache-Control: no-store\r\n";
        headers << "Connection: close\r\n\r\n";

        send_all( client, headers.str( ) + body );
    }

    std::string read_request( SOCKET client, std::string& method, std::string& path, std::string& body )
    {
        std::string request;
        char buffer[ 4096 ];

        while ( request.find( "\r\n\r\n" ) == std::string::npos && request.size( ) < 32768 )
        {
            const int received = ::recv( client, buffer, sizeof( buffer ), 0 );
            if ( received <= 0 )
                break;
            request.append( buffer, static_cast< std::size_t >( received ) );
        }

        const auto header_end = request.find( "\r\n\r\n" );
        if ( header_end == std::string::npos )
            return request;

        const auto first_line_end = request.find( "\r\n" );
        if ( first_line_end == std::string::npos )
            return request;

        std::istringstream first_line( request.substr( 0, first_line_end ) );
        first_line >> method >> path;

        std::size_t content_length = 0;
        std::string lower = request.substr( 0, header_end );
        for ( auto& c : lower )
            c = static_cast< char >( std::tolower( static_cast< unsigned char >( c ) ) );

        const auto length_pos = lower.find( "content-length:" );
        if ( length_pos != std::string::npos )
        {
            content_length = static_cast< std::size_t >( std::strtoul( lower.c_str( ) + length_pos + 15, nullptr, 10 ) );
        }

        body = request.substr( header_end + 4 );
        while ( body.size( ) < content_length )
        {
            const int received = ::recv( client, buffer, sizeof( buffer ), 0 );
            if ( received <= 0 )
                break;
            body.append( buffer, static_cast< std::size_t >( received ) );
        }

        if ( body.size( ) > content_length )
            body.resize( content_length );

        return request;
    }

    bool apply_body( const std::string& body, std::string& action )
    {
        std::istringstream stream( body );
        std::string pair;
        bool ok = true;

        while ( std::getline( stream, pair, '&' ) )
        {
            const auto equals = pair.find( '=' );
            if ( equals == std::string::npos )
                continue;

            const std::string key = url_decode( pair.substr( 0, equals ) );
            const std::string value = url_decode( pair.substr( equals + 1 ) );

            if ( key == "action" )
            {
                action = value;
                if ( value == "fastflags" )
                {
                    ok = tracking_t::apply_fast_flags( 10000 );
                    console::print( ok ? console::print_type_t::info : console::print_type_t::warning,
                                    ok ? "[web] fastflags deployed\n" : "[web] fastflags deployment failed\n" );
                }
                else if ( value == "launch" )
                {
                    web::launched.store( true );
                    ok = true;
                }
                else if ( value == "raycast_test" )
                {
                    ok = raycast_silent::install( );
                    console::print( ok ? console::print_type_t::success : console::print_type_t::warning,
                                    ok ? "[web] raycast hook test: installed\n" : "[web] raycast hook test: failed\n" );
                }
                else if ( value == "cleanup" )
                {
                    web::cleanup_requested.store( true );
                    web::launched.store( false );
                    web::settings_open.store( false );
                    engine::state.store( false );
                    task->run.store( false );
                    console::print( console::print_type_t::info, "[web] cleanup requested\n" );
                }
                else if ( value == "panic" )
                {
                    web::cleanup_on_exit.store( false );
                    web::launched.store( false );
                    web::settings_open.store( false );
                    engine::state.store( false );
                    task->run.store( false );
                }
                else
                {
                    ok = false;
                }
                continue;
            }

            if ( apply_setting( key, value ) )
                console::print( console::print_type_t::debug, "[web] %s = %s\n", key.c_str( ), value.c_str( ) );
        }

        return ok;
    }

    void handle_client( SOCKET client )
    {
        DWORD timeout = 2000;
        ::setsockopt( client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast< const char* >( &timeout ), sizeof( timeout ) );
        ::setsockopt( client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast< const char* >( &timeout ), sizeof( timeout ) );

        std::string method;
        std::string path;
        std::string body;
        std::string action;

        read_request( client, method, path, body );

        if ( path == "/" || path == "/index.html" )
        {
            send_response( client, 200, "text/html; charset=utf-8", panel_html( ) );
        }
        else if ( path == "/api/state" )
        {
            send_response( client, 200, "application/json; charset=utf-8", state_json( ) );
        }
        else if ( path == "/api/set" && method == "POST" )
        {
            apply_body( body, action );
            send_response( client, 200, "application/json; charset=utf-8", "{\"ok\":true}" );
        }
        else if ( path == "/api/action" && method == "POST" )
        {
            const bool ok = apply_body( body, action );
            send_response( client, ok ? 200 : 400, "application/json; charset=utf-8", ok ? "{\"ok\":true}" : "{\"ok\":false}" );
        }
        else if ( path == "/api/settings/save" && method == "POST" )
        {
            bool ok = false;
            std::ofstream file( settings_path( ), std::ios::binary | std::ios::trunc );
            if ( file )
            {
                file << body;
                ok = true;
            }
            send_response( client, ok ? 200 : 400, "application/json; charset=utf-8",
                           ok ? "{\"ok\":true}" : "{\"ok\":false}" );
        }
        else if ( path == "/api/configs" )
        {
            send_response( client, 200, "application/json; charset=utf-8", config_list_json( ) );
        }
        else if ( path.rfind( "/api/config?name=", 0 ) == 0 )
        {
            const std::string name = url_decode( path.substr( 17 ) );
            std::ifstream file( config_path( name ), std::ios::binary );

            if ( file )
            {
                std::string contents{ std::istreambuf_iterator< char >( file ), std::istreambuf_iterator< char >( ) };
                send_response( client, 200, "application/json; charset=utf-8", contents );
            }
            else
            {
                send_response( client, 404, "text/plain; charset=utf-8", "config not found" );
            }
        }
        else if ( path == "/api/config" && method == "POST" )
        {
            std::string name;
            std::string data;
            bool remove = false;

            std::istringstream stream( body );
            std::string pair;
            while ( std::getline( stream, pair, '&' ) )
            {
                const auto equals = pair.find( '=' );
                if ( equals == std::string::npos )
                    continue;

                const std::string key = url_decode( pair.substr( 0, equals ) );
                const std::string value = url_decode( pair.substr( equals + 1 ) );

                if ( key == "name" )
                    name = value;
                else if ( key == "data" )
                    data = value;
                else if ( key == "delete" )
                    remove = parse_bool( value );
            }

            bool ok = false;
            if ( !name.empty( ) )
            {
                const std::string file_path = config_path( name );
                if ( remove )
                {
                    ok = ::DeleteFileA( file_path.c_str( ) ) != FALSE;
                }
                else
                {
                    std::ofstream file( file_path, std::ios::binary | std::ios::trunc );
                    if ( file )
                    {
                        file << data;
                        ok = true;
                    }
                }
            }

            send_response( client, ok ? 200 : 400, "application/json; charset=utf-8",
                           ok ? "{\"ok\":true}" : "{\"ok\":false}" );
        }
        else if ( path == "/favicon.ico" )
        {
            send_response( client, 204, "text/plain", "" );
        }
        else
        {
            send_response( client, 404, "text/plain; charset=utf-8", "not found" );
        }

        ::shutdown( client, SD_SEND );
        ::closesocket( client );

        if ( action == "panic" )
            ExitProcess( 0 );
    }
}  

void web::restore_settings( )
{
    std::ifstream saved( settings_path( ), std::ios::binary );
    if ( !saved )
        return;

    std::string body{ std::istreambuf_iterator< char >( saved ), std::istreambuf_iterator< char >( ) };
    std::string restored_action;
    apply_body( body, restored_action );

    
    
    if ( web::autoinject.load( ) )
        web::launched.store( true );

    console::print( console::print_type_t::info, "[web] restored saved options\n" );
}

void web::run( )
{
    WSADATA wsa_data{ };
    if ( WSAStartup( MAKEWORD( 2, 2 ), &wsa_data ) != 0 )
    {
        console::print( console::print_type_t::error, "[web] WSAStartup failed\n" );
        return;
    }

    SOCKET listen_socket = INVALID_SOCKET;
    int port = 0;

    for ( int candidate = k_first_port; candidate <= k_last_port; ++candidate )
    {
        listen_socket = ::socket( AF_INET, SOCK_STREAM, IPPROTO_TCP );
        if ( listen_socket == INVALID_SOCKET )
            continue;

        BOOL reuse = TRUE;
        ::setsockopt( listen_socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast< const char* >( &reuse ), sizeof( reuse ) );

        sockaddr_in address{ };
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
        address.sin_port = htons( static_cast< u_short >( candidate ) );

        if ( ::bind( listen_socket, reinterpret_cast< sockaddr* >( &address ), sizeof( address ) ) == 0 && ::listen( listen_socket, SOMAXCONN ) == 0 )
        {
            port = candidate;
            break;
        }

        ::closesocket( listen_socket );
        listen_socket = INVALID_SOCKET;
    }

    if ( listen_socket == INVALID_SOCKET )
    {
        console::print( console::print_type_t::error, "[web] could not bind the control panel port\n" );
        WSACleanup( );
        return;
    }

    console::print( console::print_type_t::success, "[web] control panel: http://127.0.0.1:%d\n", port );

    constexpr int panic_hotkey_id = 1;
    constexpr int cleanup_hotkey_id = 2;
    int panic_attempted_key = 0;
    int cleanup_attempted_key = 0;
    int panic_registered_key = 0;
    int cleanup_registered_key = 0;
    bool panic_was_down = false;
    bool cleanup_was_down = false;

    const auto panic_now = [ & ]( )
    {
        web::cleanup_on_exit.store( false );
        web::launched.store( false );
        engine::state.store( false );
        task->run.store( false );
        ExitProcess( 0 );
    };

    const auto cleanup_now = [ & ]( )
    {
        web::cleanup_requested.store( true );
        web::launched.store( false );
        engine::state.store( false );
        task->run.store( false );
    };

    const auto sync_hotkey = [ & ]( int id, int& attempted, int& registered, int key, bool enabled )
    {
        if ( web::settings_open.load( ) || !enabled || key == 0 )
        {
            if ( attempted != 0 )
            {
                if ( registered != 0 )
                    ::UnregisterHotKey( nullptr, id );
                attempted = 0;
                registered = 0;
            }
            return;
        }

        if ( attempted == key && registered == key )
            return;

        if ( attempted != 0 )
        {
            if ( registered != 0 )
                ::UnregisterHotKey( nullptr, id );
            attempted = 0;
            registered = 0;
        }

        attempted = key;
        if ( ::RegisterHotKey( nullptr, id, MOD_NOREPEAT, key ) )
            registered = key;
    };

    while ( task->run.load( ) )
    {
        sync_hotkey( panic_hotkey_id, panic_attempted_key, panic_registered_key,
                     web::panic_keybind.load( ), web::panic_key_enabled.load( ) );
        sync_hotkey( cleanup_hotkey_id, cleanup_attempted_key, cleanup_registered_key,
                     web::cleanup_keybind.load( ), web::cleanup_key_enabled.load( ) );

        if ( !web::settings_open.load( ) )
        {
            MSG message{ };
            while ( ::PeekMessage( &message, nullptr, 0, 0, PM_REMOVE ) )
            {
                if ( message.message == WM_HOTKEY && message.wParam == panic_hotkey_id )
                    panic_now( );
                if ( message.message == WM_HOTKEY && message.wParam == cleanup_hotkey_id )
                    cleanup_now( );
            }

            if ( !task->run.load( ) )
                break;

            const int panic_key = web::panic_keybind.load( );
            const int cleanup_key = web::cleanup_keybind.load( );
            const bool panic_down = panic_registered_key == 0 && web::panic_key_enabled.load( ) && panic_key != 0 &&
                                    ( GetAsyncKeyState( panic_key ) & 0x8000 ) != 0;
            const bool cleanup_down = cleanup_registered_key == 0 && web::cleanup_key_enabled.load( ) && cleanup_key != 0 &&
                                      ( GetAsyncKeyState( cleanup_key ) & 0x8000 ) != 0;

            if ( panic_down && !panic_was_down )
                panic_now( );
            if ( cleanup_down && !cleanup_was_down )
                cleanup_now( );

            panic_was_down = panic_down;
            cleanup_was_down = cleanup_down;
        }
        else
        {
            panic_was_down = false;
            cleanup_was_down = false;
        }

        if ( !task->run.load( ) )
            break;

        fd_set read_set;
        FD_ZERO( &read_set );
        FD_SET( listen_socket, &read_set );

        timeval timeout{ 0, 50000 };
        const int ready = ::select( 0, &read_set, nullptr, nullptr, &timeout );

        if ( ready <= 0 )
            continue;

        SOCKET client = ::accept( listen_socket, nullptr, nullptr );
        if ( client == INVALID_SOCKET )
            continue;

        handle_client( client );
    }

    if ( panic_registered_key != 0 )
        ::UnregisterHotKey( nullptr, panic_hotkey_id );
    if ( cleanup_registered_key != 0 )
        ::UnregisterHotKey( nullptr, cleanup_hotkey_id );

    ::closesocket( listen_socket );
    WSACleanup( );

    console::print( console::print_type_t::info, "[web] control panel stopped\n" );
}
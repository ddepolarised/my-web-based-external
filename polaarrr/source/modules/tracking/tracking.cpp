#include "tracking.hpp"
#include "raycast_silent.hpp"

#include <engine/initialize/initialize.hpp>
#include <engine/math/math.hpp>
#include <utilities/cache/cache.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

const char* get_vk_name( int vk )
{
    switch ( vk )
    {
        case VK_LBUTTON: return "LMB";
        case VK_RBUTTON: return "RMB";
        case VK_MBUTTON: return "MMB";
        case VK_XBUTTON1: return "X1";
        case VK_XBUTTON2: return "X2";
        case VK_SHIFT:
        case VK_LSHIFT: return "LShift";
        case VK_RSHIFT: return "RShift";
        case VK_CONTROL:
        case VK_LCONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_MENU:
        case VK_LMENU: return "LAlt";
        case VK_RMENU: return "RAlt";
        case VK_INSERT: return "INSERT";
        case VK_DELETE: return "DELETE";
        case VK_HOME: return "HOME";
        case VK_END: return "END";
        case VK_PRIOR: return "PGUP";
        case VK_NEXT: return "PGDN";
        case VK_F1: return "F1";
        case VK_F2: return "F2";
        case VK_F3: return "F3";
        case VK_F4: return "F4";
        case VK_F5: return "F5";
        case VK_F6: return "F6";
        case VK_F7: return "F7";
        case VK_F8: return "F8";
        case VK_F9: return "F9";
        case VK_F10: return "F10";
        case VK_F11: return "F11";
        case VK_F12: return "F12";
        default: return "KEY";
    }
}

static bool matches_category( std::string_view name, int category )
{
    if ( category == 0 ) 
    {
        return name == "Head";
    }
    else if ( category == 1 ) 
    {
        return name == "UpperTorso" || name == "LowerTorso" || name == "Torso" || name == "HumanoidRootPart";
    }
    else if ( category == 2 ) 
    {
        return name == "LeftLowerLeg" || name == "RightLowerLeg" || name == "LeftUpperLeg" ||
               name == "RightUpperLeg" || name == "LeftFoot" || name == "RightFoot" ||
               name == "Left Leg" || name == "Right Leg";
    }
    else if ( category == 3 ) 
    {
        return name == "LeftLowerArm" || name == "RightLowerArm" || name == "LeftUpperArm" ||
               name == "RightUpperArm" || name == "LeftHand" || name == "RightHand" ||
               name == "Left Arm" || name == "Right Arm";
    }
    return false;
}

static math::matrix3 calculate_lookat( const math::vector3& cam_pos, const math::vector3& target_pos )
{
    return math::lookat( cam_pos, target_pos );
}

namespace
{
    struct fast_flags_backup_t
    {
        std::filesystem::path path;
        bool existed = false;
        std::string contents;
    };

    std::mutex fast_flags_mutex;
    std::vector< fast_flags_backup_t > fast_flags_backups;

    bool read_file_contents( const std::filesystem::path& path, std::string& contents )
    {
        std::ifstream input( path, std::ios::binary );
        if ( !input )
            return false;

        contents.assign( std::istreambuf_iterator< char >( input ), std::istreambuf_iterator< char >( ) );
        return !input.bad( );
    }

    bool write_file_contents( const std::filesystem::path& path, const std::string& contents )
    {
        std::ofstream output( path, std::ios::binary | std::ios::trunc );
        if ( !output )
            return false;

        output.write( contents.data( ), static_cast< std::streamsize >( contents.size( ) ) );
        output.close( );
        return !!output;
    }

    bool write_fast_flags_file( const std::filesystem::path& path, const std::string& contents )
    {
        std::lock_guard lock( fast_flags_mutex );

        const auto existing = std::find_if( fast_flags_backups.begin( ), fast_flags_backups.end( ),
                                            [ & ]( const fast_flags_backup_t& backup ) { return backup.path == path; } );
        if ( existing == fast_flags_backups.end( ) )
        {
            fast_flags_backup_t backup;
            backup.path = path;

            std::error_code ec;
            backup.existed = std::filesystem::exists( path, ec );
            if ( ec )
                return false;
            if ( backup.existed && !read_file_contents( path, backup.contents ) )
                return false;

            fast_flags_backups.push_back( std::move( backup ) );
        }

        return write_file_contents( path, contents );
    }
}

bool tracking_t::apply_fast_flags( int fps_cap )
{
    char local_app_data[ MAX_PATH ];
    if ( !GetEnvironmentVariableA( "LOCALAPPDATA", local_app_data, MAX_PATH ) )
        return false;

    const std::filesystem::path roblox_dir = std::filesystem::path( local_app_data ) / "Roblox";
    std::error_code ec;
    if ( !std::filesystem::exists( roblox_dir, ec ) || ec )
        return false;

    const std::string json_content = "{\n    \"DFIntTaskSchedulerTargetFps\": " + std::to_string( fps_cap ) + "\n}\n";
    bool wrote_any = false;

    const std::filesystem::path main_cs = roblox_dir / "ClientSettings";
    std::filesystem::create_directories( main_cs, ec );
    if ( ec )
    {
        console::print( console::print_type_t::warning, "could not create %s\n", main_cs.string( ).c_str( ) );
    }
    else if ( write_fast_flags_file( main_cs / "ClientAppSettings.json", json_content ) )
    {
        wrote_any = true;
        console::print( console::print_type_t::debug, "wrote fastflags to %s\n",
                        ( main_cs / "ClientAppSettings.json" ).string( ).c_str( ) );
    }
    else
    {
        console::print( console::print_type_t::warning, "could not write %s\n",
                        ( main_cs / "ClientAppSettings.json" ).string( ).c_str( ) );
    }

    const std::filesystem::path versions_dir = roblox_dir / "Versions";
    if ( std::filesystem::exists( versions_dir, ec ) && !ec )
    {
        for ( const auto& entry : std::filesystem::directory_iterator( versions_dir, ec ) )
        {
            if ( ec )
                break;
            if ( !entry.is_directory( ) )
                continue;

            const std::filesystem::path ver_cs = entry.path( ) / "ClientSettings";
            std::filesystem::create_directories( ver_cs, ec );
            if ( ec )
            {
                console::print( console::print_type_t::warning, "could not create %s\n", ver_cs.string( ).c_str( ) );
                ec.clear( );
                continue;
            }

            if ( write_fast_flags_file( ver_cs / "ClientAppSettings.json", json_content ) )
                wrote_any = true;
            else
                console::print( console::print_type_t::warning, "could not write %s\n",
                                ( ver_cs / "ClientAppSettings.json" ).string( ).c_str( ) );
        }
    }

    return wrote_any;
}

bool tracking_t::remove_fast_flags( )
{
    std::lock_guard lock( fast_flags_mutex );
    bool success = true;

    for ( const auto& backup : fast_flags_backups )
    {
        if ( backup.existed )
        {
            if ( !write_file_contents( backup.path, backup.contents ) )
            {
                console::print( console::print_type_t::warning, "could not restore %s\n", backup.path.string( ).c_str( ) );
                success = false;
            }
            continue;
        }

        std::error_code ec;
        std::filesystem::remove( backup.path, ec );
        if ( ec && ec != std::errc::no_such_file_or_directory )
        {
            console::print( console::print_type_t::warning, "could not remove %s\n", backup.path.string( ).c_str( ) );
            success = false;
        }
    }

    if ( success )
        fast_flags_backups.clear( );

    return success;
}

void tracking_t::run( )
{
    
    if ( !apply_fast_flags( 10000 ) )
        console::print( console::print_type_t::warning, "could not deploy the fastflags, is the roblox folder missing?\n" );

    
    bool key_was_down = false;

    while ( task->run.load( ) )
    {
        
        if ( globals->fps_unlock_enabled && g_memory->image_base )
        {
            const auto task_sched = g_memory->simple_read< std::uint64_t >( g_memory->image_base + Offsets::TaskScheduler::Pointer );
            if ( g_memory->isv( task_sched ) )
            {
                
                
                const float target = ( globals->target_fps <= 0.0f || globals->target_fps >= 10000.0f )
                                         ? 10000.0f
                                         : globals->target_fps;

                if ( !g_memory->simple_write< float >( task_sched + Offsets::TaskScheduler::MaxFPS, target ) )
                {
                    console::print( console::print_type_t::debug, "failed to patch TaskScheduler::MaxFPS\n" );
                }
            }
        }

        const bool key_down = ( GetAsyncKeyState( keybind ) & 0x8000 ) != 0;

        if ( activation_mode == 1 )
        {
            
            if ( key_down && !key_was_down )
                toggled = !toggled;
        }
        else
        {
            toggled = false;
        }

        key_was_down = key_down;

        const bool is_active = ( activation_mode == 2 ) ? true
                               : ( activation_mode == 1 ) ? toggled
                                                          : key_down;

        if ( !engine::state.load( ) || !enabled )
        {
            toggled = false;
            locked_humanoid = 0;
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            continue;
        }

        
        
        if ( !is_active )
        {
            locked_humanoid = 0;
            std::this_thread::sleep_for( std::chrono::milliseconds( 4 ) );
            continue;
        }

        if ( !globals->process_wnd || !IsWindow( globals->process_wnd ) )
        {
            globals->process_wnd = FindWindowA( "WINDOWSCLIENT", nullptr );
            if ( !globals->process_wnd )
                globals->process_wnd = FindWindowA( nullptr, "Roblox" );
        }

        
        
        engine::visual_engine_t visual_engine;
        std::uint64_t workspace_address = 0;
        {
            std::lock_guard lock( globals->game_mutex );
            visual_engine = game->visual_engine;
            workspace_address = game->workspace.address;
        }

        const HWND fg = GetForegroundWindow( );
        DWORD fg_pid = 0;
        if ( fg )
        {
            GetWindowThreadProcessId( fg, &fg_pid );
        }

        const bool is_roblox_fg = ( fg == globals->process_wnd ) ||
                                  ( g_memory->process_id != 0 && fg_pid == static_cast< DWORD >( g_memory->process_id ) );

        if ( !is_roblox_fg )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            continue;
        }

        RECT client_rect{ };
        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
        {
            GetClientRect( globals->process_wnd, &client_rect );
        }
        else
        {
            client_rect.right = GetSystemMetrics( SM_CXSCREEN );
            client_rect.bottom = GetSystemMetrics( SM_CYSCREEN );
        }

        const float center_x = ( visual_engine.object.dimensions.x > 0.0f )
                                   ? ( visual_engine.object.dimensions.x / 2.0f )
                                   : static_cast< float >( client_rect.right - client_rect.left ) / 2.0f;
        const float center_y = ( visual_engine.object.dimensions.y > 0.0f )
                                   ? ( visual_engine.object.dimensions.y / 2.0f )
                                   : static_cast< float >( client_rect.bottom - client_rect.top ) / 2.0f;

        POINT cursor_pt{ };
        GetCursorPos( &cursor_pt );
        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
        {
            ScreenToClient( globals->process_wnd, &cursor_pt );
        }

        float ref_x = static_cast< float >( cursor_pt.x );
        float ref_y = static_cast< float >( cursor_pt.y );
        if ( ref_x < 0.0f || ref_x > static_cast< float >( client_rect.right ) ||
             ref_y < 0.0f || ref_y > static_cast< float >( client_rect.bottom ) )
        {
            ref_x = center_x;
            ref_y = center_y;
        }

        const auto entities = cache::get_entities( );
        const cache::entity_t* chosen_entity = nullptr;

        
        if ( sticky_target && locked_humanoid != 0 )
        {
            for ( const auto& ent : entities )
            {
                if ( ent.humanoid == locked_humanoid && !ent.self && ent.health > 0.0f )
                {
                    math::vector2 screen_pt{ };
                    if ( visual_engine.world_to_screen( ent.root.prim.object.pos, screen_pt ) )
                    {
                        
                        float dist = std::hypot( screen_pt.x - ref_x, screen_pt.y - ref_y );
                        if ( dist <= ( fov * 1.5f ) )
                        {
                            chosen_entity = &ent;
                        }
                    }
                    break;
                }
            }

            
            if ( !chosen_entity )
            {
                locked_humanoid = 0;
            }
        }

        
        if ( !chosen_entity )
        {
            float closest_fov_dist = fov;
            for ( const auto& ent : entities )
            {
                if ( ent.self || ent.health <= 0.0f )
                    continue;

                math::vector3 test_pos = ent.root.prim.object.pos;
                math::vector2 screen_pos{ };
                if ( !visual_engine.world_to_screen( test_pos, screen_pos ) )
                    continue;

                float dist = std::hypot( screen_pos.x - ref_x, screen_pos.y - ref_y );
                if ( dist < closest_fov_dist )
                {
                    closest_fov_dist = dist;
                    chosen_entity = &ent;
                }
            }

            if ( chosen_entity && sticky_target )
            {
                locked_humanoid = chosen_entity->humanoid;
            }
        }

        if ( !chosen_entity )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 4 ) );
            continue;
        }

        
        math::vector3 target_world_pos = chosen_entity->root.prim.object.pos;

        if ( nearest_part )
        {
            float min_bone_dist = FLT_MAX;
            for ( const auto& bone : chosen_entity->bones )
            {
                math::vector2 screen_pt{ };
                if ( visual_engine.world_to_screen( bone.prim.object.pos, screen_pt ) )
                {
                    float d = std::hypot( screen_pt.x - ref_x, screen_pt.y - ref_y );
                    if ( d < min_bone_dist )
                    {
                        min_bone_dist = d;
                        target_world_pos = bone.prim.object.pos;

                        if ( closest_point )
                        {
                            auto size = bone.prim.object.size * 0.45f;
                            math::vector3 offsets[ 6 ] = {
                                { size.x, 0.f, 0.f }, { -size.x, 0.f, 0.f },
                                { 0.f, size.y, 0.f }, { 0.f, -size.y, 0.f },
                                { 0.f, 0.f, size.z }, { 0.f, 0.f, -size.z }
                            };
                            for ( const auto& off : offsets )
                            {
                                math::vector3 pt = bone.prim.object.pos + bone.prim.object.rot * off;
                                math::vector2 pt_screen{ };
                                if ( visual_engine.world_to_screen( pt, pt_screen ) )
                                {
                                    float pt_d = std::hypot( pt_screen.x - ref_x, pt_screen.y - ref_y );
                                    if ( pt_d < min_bone_dist )
                                    {
                                        min_bone_dist = pt_d;
                                        target_world_pos = pt;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        else
        {
            for ( const auto& bone : chosen_entity->bones )
            {
                if ( matches_category( bone.name, hitbox ) )
                {
                    target_world_pos = bone.prim.object.pos;

                    if ( closest_point )
                    {
                        float min_pt_dist = FLT_MAX;
                        math::vector2 center_scr{ };
                        if ( visual_engine.world_to_screen( target_world_pos, center_scr ) )
                        {
                            min_pt_dist = std::hypot( center_scr.x - ref_x, center_scr.y - ref_y );
                        }

                        auto size = bone.prim.object.size * 0.45f;
                        math::vector3 offsets[ 6 ] = {
                            { size.x, 0.f, 0.f }, { -size.x, 0.f, 0.f },
                            { 0.f, size.y, 0.f }, { 0.f, -size.y, 0.f },
                            { 0.f, 0.f, size.z }, { 0.f, 0.f, -size.z }
                        };
                        for ( const auto& off : offsets )
                        {
                            math::vector3 pt = bone.prim.object.pos + bone.prim.object.rot * off;
                            math::vector2 pt_screen{ };
                            if ( visual_engine.world_to_screen( pt, pt_screen ) )
                            {
                                float pt_d = std::hypot( pt_screen.x - ref_x, pt_screen.y - ref_y );
                                if ( pt_d < min_pt_dist )
                                {
                                    min_pt_dist = pt_d;
                                    target_world_pos = pt;
                                }
                            }
                        }
                    }
                    break;
                }
            }
        }

        
        math::vector3 effective_vel = chosen_entity->root.prim.object.linear_vel;
        if ( effective_vel.length( ) < 0.2f )
        {
            effective_vel = chosen_entity->velocity;
        }

        
        if ( enable_prediction && effective_vel.length( ) > 0.05f )
        {
            float lead_scale_x = prediction_x * 0.025f;
            float lead_scale_y = prediction_y * 0.025f;

            target_world_pos.x += effective_vel.x * lead_scale_x;
            target_world_pos.y += effective_vel.y * lead_scale_y;
            target_world_pos.z += effective_vel.z * lead_scale_x;
        }

        if ( mode == 0 ) 
        {
            const auto camera = g_memory->simple_read< std::uint64_t >( workspace_address + Offsets::Workspace::CurrentCamera );
            if ( g_memory->isv( camera ) )
            {
                const auto cam_pos = g_memory->simple_read< math::vector3 >( camera + Offsets::Camera::Position );
                if ( cam_pos.valid( ) )
                {
                    math::matrix3 target_rot = calculate_lookat( cam_pos, target_world_pos );
                    math::matrix3 current_rot = g_memory->simple_read< math::matrix3 >( camera + Offsets::Camera::Rotation );

                    math::matrix3 final_rot = target_rot;
                    if ( enable_smoothing )
                    {
                        float alpha_val = 1.0f / ( ( std::max )( smooth_x, smooth_y ) * 1.5f + 1.0f );
                        math::vector3 current_fwd{ -current_rot.m[ 0 ][ 2 ], -current_rot.m[ 1 ][ 2 ], -current_rot.m[ 2 ][ 2 ] };
                        math::vector3 target_fwd{ -target_rot.m[ 0 ][ 2 ], -target_rot.m[ 1 ][ 2 ], -target_rot.m[ 2 ][ 2 ] };

                        if ( current_fwd.length( ) > 0.1f && target_fwd.length( ) > 0.1f )
                        {
                            math::vector3 smoothed_fwd = math::vector3::lerp( current_fwd.normalized( ), target_fwd.normalized( ), alpha_val ).normalized( );
                            final_rot = calculate_lookat( cam_pos, cam_pos + smoothed_fwd );
                        }
                    }

                    g_memory->simple_write< math::matrix3 >( camera + Offsets::Camera::Rotation, final_rot );
                }
            }
        }
        else 
        {
            math::vector2 screen_pos{ };
            if ( visual_engine.world_to_screen( target_world_pos, screen_pos ) )
            {
                float delta_x = screen_pos.x - ref_x;
                float delta_y = screen_pos.y - ref_y;

                float move_x = delta_x;
                float move_y = delta_y;

                if ( enable_smoothing )
                {
                    float factor_x = ( smooth_x > 0.05f ) ? ( smooth_x * 1.5f + 1.0f ) : 1.0f;
                    float factor_y = ( smooth_y > 0.05f ) ? ( smooth_y * 1.5f + 1.0f ) : 1.0f;
                    move_x /= factor_x;
                    move_y /= factor_y;
                }

                int step_x = static_cast< int >( std::lround( move_x ) );
                int step_y = static_cast< int >( std::lround( move_y ) );

                if ( step_x == 0 && std::abs( delta_x ) >= 1.0f )
                {
                    step_x = ( delta_x > 0.0f ) ? 1 : -1;
                }
                if ( step_y == 0 && std::abs( delta_y ) >= 1.0f )
                {
                    step_y = ( delta_y > 0.0f ) ? 1 : -1;
                }

                if ( step_x != 0 || step_y != 0 )
                {
                    mouse_event( MOUSEEVENTF_MOVE, static_cast< DWORD >( step_x ), static_cast< DWORD >( step_y ), 0, 0 );
                }
            }
        }

        std::this_thread::sleep_for( std::chrono::milliseconds( 4 ) );
    }
}

void tracking_t::silent_run( )
{
    bool key_was_down = false;
    bool silent_toggled = false;
    bool spoofing = false;
    std::uint64_t camera_address = 0;
    std::int16_t original_viewport_x = 0;
    std::int16_t original_viewport_y = 0;
    std::uint64_t hitchance_target = 0;
    bool hitchance_passed = true;
    bool last_raycast_mode = false;
    bool raycast_watchdog_armed = false;
    bool raycast_no_call_warned = false;
    bool raycast_no_redirect_warned = false;
    std::chrono::steady_clock::time_point raycast_armed_at{ };

    
    
    const auto restore_viewport = [ & ]( ) {
        if ( !spoofing || !g_memory->isv( camera_address ) )
            return;

        g_memory->simple_write< std::int16_t >( camera_address + Offsets::Camera::Viewport, original_viewport_x );
        g_memory->simple_write< std::int16_t >( camera_address + Offsets::Camera::Viewport + 0x2, original_viewport_y );
        spoofing = false;
        silentaim_target_locked = false;
    };

    while ( task->run.load( ) )
    {
        const bool key_down = ( GetAsyncKeyState( silentaim_keybind ) & 0x8000 ) != 0;

        if ( silentaim_activation_mode == 1 )
        {
            if ( key_down && !key_was_down )
                silent_toggled = !silent_toggled;
        }
        else
        {
            silent_toggled = false;
        }

        key_was_down = key_down;

        const bool active = silentaim && engine::state.load( ) &&
                            ( silentaim_activation_mode == 2 ? true
                                                            : ( silentaim_activation_mode == 1 ? silent_toggled : key_down ) );

        if ( !active )
        {
            restore_viewport( );
            raycast_silent::set_active( false );
            raycast_watchdog_armed = false;

            if ( last_raycast_mode && !silentaim_raycast )
            {
                raycast_silent::set_active( false );
                raycast_silent::remove( );
                raycast_silent::reset_safety( );
                console::print( console::print_type_t::info, "[raycast] hook removed, safety lock reset (mode off)\n" );
            }
            last_raycast_mode = silentaim_raycast;

            silent_toggled = false;
            silentaim_target_locked = false;
            silentaim_locked_humanoid = 0;
            camera_address = 0;
            Sleep( 4 );
            continue;
        }

        if ( !globals->process_wnd || !IsWindow( globals->process_wnd ) )
        {
            globals->process_wnd = FindWindowA( "WINDOWSCLIENT", nullptr );
            if ( !globals->process_wnd )
                globals->process_wnd = FindWindowA( nullptr, "Roblox" );
        }

        const HWND foreground = GetForegroundWindow( );
        DWORD foreground_pid = 0;
        if ( foreground )
            GetWindowThreadProcessId( foreground, &foreground_pid );

        const bool is_roblox_foreground = ( foreground == globals->process_wnd ) ||
                                          ( g_memory->process_id != 0 &&
                                            foreground_pid == static_cast< DWORD >( g_memory->process_id ) );

        if ( !is_roblox_foreground )
        {
            restore_viewport( );
            Sleep( 10 );
            continue;
        }

        engine::visual_engine_t visual_engine;
        std::uint64_t workspace_address = 0;
        {
            std::lock_guard lock( globals->game_mutex );
            visual_engine = game->visual_engine;
            workspace_address = game->workspace.address;
        }

        if ( !g_memory->isv( workspace_address ) )
        {
            restore_viewport( );
            Sleep( 10 );
            continue;
        }

        const auto camera = g_memory->simple_read< std::uint64_t >( workspace_address + Offsets::Workspace::CurrentCamera );
        if ( !g_memory->isv( camera ) )
        {
            restore_viewport( );
            Sleep( 10 );
            continue;
        }

        camera_address = camera;

        const auto dimensions = visual_engine.object.dimensions;
        if ( dimensions.x <= 0.0f || dimensions.y <= 0.0f )
        {
            restore_viewport( );
            Sleep( 4 );
            continue;
        }

        POINT cursor_point{ };
        GetCursorPos( &cursor_point );
        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
            ScreenToClient( globals->process_wnd, &cursor_point );

        float reference_x = static_cast< float >( cursor_point.x );
        float reference_y = static_cast< float >( cursor_point.y );

        if ( reference_x < 0.0f || reference_x > dimensions.x ||
             reference_y < 0.0f || reference_y > dimensions.y )
        {
            reference_x = dimensions.x / 2.0f;
            reference_y = dimensions.y / 2.0f;
        }

        const auto entities = cache::get_entities( );
        math::vector2 target_screen{ };
        math::vector3 target_world{ };
        std::uint64_t chosen_humanoid = 0;
        float closest_distance = silentaim_fov;
        bool found_target = false;

        for ( const auto& entity : entities )
        {
            if ( entity.self || entity.health <= 0.0f )
                continue;

            math::vector3 world_position = entity.root.prim.object.pos;

            if ( silentaim_nearest_part )
            {
                float best_bone_distance = FLT_MAX;
                for ( const auto& bone : entity.bones )
                {
                    math::vector2 bone_screen{ };
                    if ( !visual_engine.world_to_screen( bone.prim.object.pos, bone_screen ) )
                        continue;

                    const float bone_distance = std::hypot( bone_screen.x - reference_x, bone_screen.y - reference_y );
                    if ( bone_distance >= best_bone_distance )
                        continue;

                    best_bone_distance = bone_distance;
                    world_position = bone.prim.object.pos;

                    if ( silentaim_closest_point )
                    {
                        const auto size = bone.prim.object.size * 0.45f;
                        const math::vector3 offsets[ 6 ] = {
                            { size.x, 0.f, 0.f }, { -size.x, 0.f, 0.f },
                            { 0.f, size.y, 0.f }, { 0.f, -size.y, 0.f },
                            { 0.f, 0.f, size.z }, { 0.f, 0.f, -size.z }
                        };

                        for ( const auto& offset : offsets )
                        {
                            const math::vector3 point = bone.prim.object.pos + bone.prim.object.rot * offset;
                            math::vector2 point_screen{ };
                            if ( !visual_engine.world_to_screen( point, point_screen ) )
                                continue;

                            const float point_distance = std::hypot( point_screen.x - reference_x, point_screen.y - reference_y );
                            if ( point_distance < best_bone_distance )
                            {
                                best_bone_distance = point_distance;
                                world_position = point;
                            }
                        }
                    }
                }
            }
            else
            {
                for ( const auto& bone : entity.bones )
                {
                    if ( !matches_category( bone.name, silentaim_part ) )
                        continue;

                    world_position = bone.prim.object.pos;

                    if ( silentaim_closest_point )
                    {
                        float best_point_distance = FLT_MAX;
                        math::vector2 center_screen{ };
                        if ( visual_engine.world_to_screen( world_position, center_screen ) )
                            best_point_distance = std::hypot( center_screen.x - reference_x, center_screen.y - reference_y );

                        const auto size = bone.prim.object.size * 0.45f;
                        const math::vector3 offsets[ 6 ] = {
                            { size.x, 0.f, 0.f }, { -size.x, 0.f, 0.f },
                            { 0.f, size.y, 0.f }, { 0.f, -size.y, 0.f },
                            { 0.f, 0.f, size.z }, { 0.f, 0.f, -size.z }
                        };

                        for ( const auto& offset : offsets )
                        {
                            const math::vector3 point = bone.prim.object.pos + bone.prim.object.rot * offset;
                            math::vector2 point_screen{ };
                            if ( !visual_engine.world_to_screen( point, point_screen ) )
                                continue;

                            const float point_distance = std::hypot( point_screen.x - reference_x, point_screen.y - reference_y );
                            if ( point_distance < best_point_distance )
                            {
                                best_point_distance = point_distance;
                                world_position = point;
                            }
                        }
                    }

                    break;
                }
            }

            math::vector2 screen_position{ };
            if ( !visual_engine.world_to_screen( world_position, screen_position ) )
                continue;

            const float distance = std::hypot( screen_position.x - reference_x, screen_position.y - reference_y );
            if ( distance < closest_distance )
            {
                closest_distance = distance;
                target_screen = screen_position;
                target_world = world_position;
                chosen_humanoid = entity.humanoid;
                found_target = true;
            }
        }

        if ( !found_target )
        {
            restore_viewport( );
            raycast_silent::set_active( false );
            silentaim_locked_humanoid = 0;
            Sleep( 4 );
            continue;
        }

        
        if ( chosen_humanoid != hitchance_target )
        {
            hitchance_target = chosen_humanoid;
            hitchance_passed = ( std::rand( ) % 100 ) < std::clamp( silentaim_hitchance, 1, 100 );
        }

        if ( !hitchance_passed )
        {
            restore_viewport( );
            raycast_silent::set_active( false );
            silentaim_locked_humanoid = 0;
            Sleep( 4 );
            continue;
        }

        silentaim_locked_humanoid = chosen_humanoid;
        silentaim_target_locked = true;
        silentaim_target_x = target_screen.x;
        silentaim_target_y = target_screen.y;

        last_raycast_mode = silentaim_raycast;

        if ( silentaim_raycast && raycast_silent::available( ) )
        {
            
            
            if ( spoofing )
                restore_viewport( );

            static bool last_ready = false;
            const bool ready = raycast_silent::ready( );
            if ( ready != last_ready )
            {
                console::print( console::print_type_t::info, "[raycast] mode %s\n",
                                ready ? "READY" : "NOT READY" );
                last_ready = ready;
            }

            if ( !ready )
            {
                const auto diagnostic = raycast_silent::status( );
                if ( diagnostic.failure[ 0 ] )
                    console::print( console::print_type_t::warning, "[raycast] last failure: %s\n",
                                    diagnostic.failure );

                raycast_silent::install( );
            }

            if ( raycast_silent::ready( ) )
            {
                
                
                const auto cam_pos = g_memory->simple_read< math::vector3 >(
                    camera_address + Offsets::Camera::Position );
                raycast_silent::set_origin( cam_pos );
                raycast_silent::set_active( true, target_world );

                
                
                
                
                const auto now = std::chrono::steady_clock::now( );
                if ( !raycast_watchdog_armed )
                {
                    raycast_watchdog_armed = true;
                    raycast_armed_at = now;
                    raycast_no_call_warned = false;
                    raycast_no_redirect_warned = false;
                }

                const auto diagnostic = raycast_silent::status( );
                if ( diagnostic.calls == 0 && !raycast_no_call_warned &&
                     now - raycast_armed_at > std::chrono::seconds( 3 ) )
                {
                    raycast_no_call_warned = true;
                    console::print( console::print_type_t::warning,
                                    "[raycast] no raycast call received yet - the client only raycasts while "
                                    "shooting, the hook stays installed\n" );
                }
                else if ( diagnostic.calls > 0 && diagnostic.redirects == 0 && !raycast_no_redirect_warned )
                {
                    raycast_no_redirect_warned = true;
                    console::print( console::print_type_t::warning,
                                    "[raycast] %llu raycast calls received but no ray was rewritten, "
                                    "the selected argument does not carry the ray vector\n",
                                    static_cast< unsigned long long >( diagnostic.calls ) );
                }
            }
        }
        else
        {
            raycast_silent::set_active( false );

            if ( !spoofing )
            {
                original_viewport_x = g_memory->simple_read< std::int16_t >( camera_address + Offsets::Camera::Viewport );
                original_viewport_y = g_memory->simple_read< std::int16_t >( camera_address + Offsets::Camera::Viewport + 0x2 );
            }

            
            
            const auto spoofed_x = static_cast< std::int16_t >( 2.0f * ( dimensions.x - target_screen.x ) );
            const auto spoofed_y = static_cast< std::int16_t >( 2.0f * ( dimensions.y - target_screen.y ) );

            g_memory->simple_write< std::int16_t >( camera_address + Offsets::Camera::Viewport, spoofed_x );
            g_memory->simple_write< std::int16_t >( camera_address + Offsets::Camera::Viewport + 0x2, spoofed_y );
            spoofing = true;
        }

        Sleep( 4 );
    }

    restore_viewport( );
    raycast_silent::remove( );
    silentaim_target_locked = false;
    silentaim_locked_humanoid = 0;
}

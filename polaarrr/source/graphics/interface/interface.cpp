#include "interface.hpp"

#include <imgui/imgui.h>
#include <engine/initialize/initialize.hpp>
#include <memory/memory.hpp>
#include <modules/tracking/tracking.hpp>
#include <modules/visuals/visuals.hpp>
#include <utilities/cache/cache.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>

#include <cstdlib>
#include <string>

#undef interface
static void handle_keybind_input( int& key_target, bool& is_waiting )
{
    if ( !is_waiting )
        return;

    
    for ( int vk = 2; vk < 255; ++vk )
    {
        if ( vk == VK_LBUTTON )
            continue;

        if ( ( GetAsyncKeyState( vk ) & 0x8000 ) != 0 )
        {
            key_target = vk;
            is_waiting = false;
            break;
        }
    }
}

void interface::draw( )
{
    static bool verbose_logging = console::verbose( );

    ImGui::SetNextWindowSize( ImVec2( 400.0f, 570.0f ), ImGuiCond_Once );
    ImGui::SetNextWindowPos( ImVec2( 80.0f, 80.0f ), ImGuiCond_Once );
    ImGui::SetNextWindowCollapsed( false, ImGuiCond_Always );
    if ( !ImGui::Begin( "polar", nullptr, ImGuiWindowFlags_NoCollapse ) )
    {
        ImGui::End( );
        return;
    }

    if ( ImGui::BeginTabBar( "main_tabs" ) )
    {
        if ( ImGui::BeginTabItem( "Combat" ) )
        {
            ImGui::Text( "Aimbot" );
            ImGui::Separator( );
            ImGui::Spacing( );

            
            ImGui::Checkbox( "enable", &tracking->enabled );
            ImGui::SameLine( ImGui::GetWindowWidth( ) - 90.0f );

            char key_btn_text[ 32 ];
            if ( tracking->waiting_for_key )
            {
                snprintf( key_btn_text, sizeof( key_btn_text ), "[ ... ]##aimkey" );
            }
            else
            {
                snprintf( key_btn_text, sizeof( key_btn_text ), "[ %s ]##aimkey", get_vk_name( tracking->keybind ) );
            }

            if ( ImGui::Button( key_btn_text, ImVec2( 75.0f, 0.0f ) ) )
            {
                tracking->waiting_for_key = !tracking->waiting_for_key;
            }
            handle_keybind_input( tracking->keybind, tracking->waiting_for_key );

            ImGui::Spacing( );

            
            const char* modes[] = { "camera", "mouse aim" };
            ImGui::SetNextItemWidth( -1.0f );
            ImGui::Combo( "##mode_select", &tracking->mode, modes, IM_ARRAYSIZE( modes ) );
            ImGui::TextDisabled( "mode" );

            ImGui::Spacing( );

            
            const char* hitboxes[] = { "head", "torso", "legs", "arms" };
            ImGui::SetNextItemWidth( -1.0f );
            ImGui::Combo( "##hitbox_select", &tracking->hitbox, hitboxes, IM_ARRAYSIZE( hitboxes ) );
            ImGui::TextDisabled( "hitbox" );

            ImGui::Spacing( );

            
            ImGui::Checkbox( "nearest part", &tracking->nearest_part );
            ImGui::Checkbox( "closest point", &tracking->closest_point );
            ImGui::Checkbox( "sticky target", &tracking->sticky_target );

            ImGui::Spacing( );

            
            if ( ImGui::CollapsingHeader( "Advanced", ImGuiTreeNodeFlags_DefaultOpen ) )
            {
                ImGui::Checkbox( "enable smoothing", &tracking->enable_smoothing );

                if ( tracking->enable_smoothing )
                {
                    ImGui::SliderFloat( "smooth x", &tracking->smooth_x, 0.0f, 30.0f, "%.1f" );
                    ImGui::SliderFloat( "smooth y", &tracking->smooth_y, 0.0f, 30.0f, "%.1f" );
                }

                ImGui::Spacing( );

                ImGui::Checkbox( "enable prediction", &tracking->enable_prediction );

                if ( tracking->enable_prediction )
                {
                    ImGui::SliderFloat( "prediction x", &tracking->prediction_x, 0.0f, 20.0f, "%.1f" );
                    ImGui::SliderFloat( "prediction y", &tracking->prediction_y, 0.0f, 20.0f, "%.1f" );
                }
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Checkbox( "draw fov", &tracking->draw_fov );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##fov_color", tracking->fov_color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar );

            ImGui::SliderFloat( "fov", &tracking->fov, 10.0f, 600.0f, "%.0f px" );

            ImGui::EndTabItem( );
        }

        if ( ImGui::BeginTabItem( "Visuals" ) )
        {
            ImGui::Checkbox( "masterswitch", &visuals->masterswitch );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Checkbox( "bounding box", &visuals->box_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##box_color", visuals->box_color, ImGuiColorEditFlags_NoInputs );

            ImGui::Checkbox( "filled box", &visuals->box_filled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##box_filled_color", visuals->box_filled_color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar );

            ImGui::Checkbox( "skeleton", &visuals->skeleton_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##skeleton_color", visuals->skeleton_color, ImGuiColorEditFlags_NoInputs );

            ImGui::Checkbox( "username", &visuals->name_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##name_color", visuals->name_color, ImGuiColorEditFlags_NoInputs );

            ImGui::Checkbox( "distance", &visuals->distance_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##distance_color", visuals->distance_color, ImGuiColorEditFlags_NoInputs );

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Checkbox( "health bar", &visuals->health_bar_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##health_bar_color", visuals->health_bar_color, ImGuiColorEditFlags_NoInputs );

            if ( visuals->health_bar_enabled )
            {
                ImGui::Indent( 15.0f );
                ImGui::Checkbox( "dynamic health colors", &visuals->dynamic_health_color );
                ImGui::Checkbox( "show numeric health", &visuals->health_text_enabled );
                ImGui::Unindent( 15.0f );
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Checkbox( "head dot", &visuals->head_dot_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##head_dot_color", visuals->head_dot_color, ImGuiColorEditFlags_NoInputs );

            ImGui::Checkbox( "snaplines", &visuals->snaplines_enabled );
            ImGui::SameLine( );
            ImGui::ColorEdit4( "##snaplines_color", visuals->snaplines_color, ImGuiColorEditFlags_NoInputs );

            ImGui::EndTabItem( );
        }

        if ( ImGui::BeginTabItem( "Settings" ) )
        {
            ImGui::Text( "Menu Settings" );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Text( "Menu Hotkey" );
            ImGui::SameLine( ImGui::GetWindowWidth( ) - 110.0f );

            char menu_btn_text[ 32 ];
            if ( globals->waiting_for_menu_key )
            {
                snprintf( menu_btn_text, sizeof( menu_btn_text ), "[ ... ]##menukey" );
            }
            else
            {
                snprintf( menu_btn_text, sizeof( menu_btn_text ), "[ %s ]##menukey", get_vk_name( globals->menu_key ) );
            }

            if ( ImGui::Button( menu_btn_text, ImVec2( 90.0f, 0.0f ) ) )
            {
                globals->waiting_for_menu_key = !globals->waiting_for_menu_key;
            }
            handle_keybind_input( globals->menu_key, globals->waiting_for_menu_key );

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Text( "Engine / FPS Unlocker" );
            ImGui::Spacing( );

            ImGui::Checkbox( "fps unlock (memory patch)", &globals->fps_unlock_enabled );
            if ( globals->fps_unlock_enabled )
            {
                ImGui::SliderFloat( "target fps", &globals->target_fps, 60.0f, 1000.0f, "%.0f FPS" );
                if ( ImGui::Button( "Set Max / Unlimited (10000 FPS)", ImVec2( -1.0f, 0.0f ) ) )
                {
                    globals->target_fps = 10000.0f;
                }
            }

            ImGui::Spacing( );
            if ( ImGui::Button( "Deploy FastFlags (Removes 240 Cap)", ImVec2( -1.0f, 0.0f ) ) )
            {
                tracking_t::apply_fast_flags( 10000 );
            }
            ImGui::TextWrapped( "Writing DFIntTaskSchedulerTargetFps disables Roblox's built-in 240 FPS clamp completely." );

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Text( "Debugging" );
            ImGui::Spacing( );

            ImGui::Checkbox( "verbose debug logging", &verbose_logging );
            console::set_verbose( verbose_logging );

            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Text( "status" );
            ImGui::Spacing( );

            ImGui::Text( "attached      : %s", g_memory->is_attached( ) ? "yes" : "no" );
            ImGui::Text( "process alive : %s", g_memory->is_process_alive( ) ? "yes" : "no" );
            ImGui::Text( "engine ready  : %s", engine::state.load( ) ? "yes" : "no" );

            {
                std::lock_guard lock( globals->game_mutex );
                ImGui::Text( "datamodel     : 0x%llx", game->datamodel.address );
                ImGui::Text( "local player  : 0x%llx", game->local_player.address );
            }

            ImGui::Text( "entities      : %zu", cache::get_entities( ).size( ) );

            ImGui::Spacing( );

            if ( ImGui::Button( "write log file", ImVec2( -1.0f, 0.0f ) ) )
            {
                char local_app_data[ MAX_PATH ] = { };
                std::string log_path = ".";

                if ( GetEnvironmentVariableA( "LOCALAPPDATA", local_app_data, MAX_PATH ) )
                    log_path = std::string( local_app_data ) + "\\Roblox";

                log_path += "\\polar.log";

                console::set_log_file( log_path );
                console::print( console::print_type_t::success, "logging to %s\n", log_path.c_str( ) );
            }

            if ( ImGui::Button( "print memory stats", ImVec2( -1.0f, 0.0f ) ) )
            {
                console::print( console::print_type_t::info,
                                "reads: %llu (%llu failed), writes: %llu (%llu failed), last error: %lu\n",
                                g_memory->read_count, g_memory->read_failures, g_memory->write_count,
                                g_memory->write_failures, g_memory->last_error );
            }

            ImGui::Spacing( );
            ImGui::Separator( );
            ImGui::Spacing( );

            ImGui::Checkbox( "vsync (limits to monitor Hz)", &globals->vsync );

            ImGui::EndTabItem( );
        }

        ImGui::EndTabBar( );
    }

    ImGui::End( );
}

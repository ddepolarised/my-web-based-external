#include "visuals.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <engine/initialize/initialize.hpp>
#include <graphics/overlay/overlay.hpp>
#include <modules/tracking/tracking.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>

#include "visualizer/visualizer.hpp"

void visuals_t::draw( )
{
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList( );
    auto visualizer = std::make_unique< visualizer_t >( draw_list );

    
    
    {
        std::lock_guard lock( globals->game_mutex );
        visualizer->visual_engine = game->visual_engine;
    }

    static std::chrono::steady_clock::time_point last_debug = std::chrono::steady_clock::now( );
    const auto now = std::chrono::steady_clock::now( );
    const auto entities_snapshot = cache::get_entities( );
    const int total_entities = static_cast< int >( entities_snapshot.size( ) );

    
    if ( std::chrono::duration_cast< std::chrono::seconds >( now - last_debug ).count( ) >= 2 )
    {
        last_debug = now;
        console::print( console::print_type_t::debug,
                        "visuals: entities=%d, dims=%.0fx%.0f, masterswitch=%s\n",
                        total_entities, visualizer->visual_engine.object.dimensions.x,
                        visualizer->visual_engine.object.dimensions.y, masterswitch ? "on" : "off" );
    }

    
    if ( tracking->enabled && tracking->draw_fov && engine::state.load( ) )
    {
        int width = 0;
        int height = 0;
        globals->get_client_size( width, height );

        POINT cursor_pt{ };
        GetCursorPos( &cursor_pt );

        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
            ScreenToClient( globals->process_wnd, &cursor_pt );

        ImVec2 fov_center( static_cast< float >( cursor_pt.x ), static_cast< float >( cursor_pt.y ) );
        if ( cursor_pt.x < 0 || cursor_pt.y < 0 || cursor_pt.x > width || cursor_pt.y > height )
        {
            fov_center = ImVec2( static_cast< float >( width ) / 2.0f, static_cast< float >( height ) / 2.0f );
        }

        draw_list->AddCircle( fov_center, tracking->fov, visualizer->convert_float4( tracking->fov_color ), 64, 1.2f );
    }

    
    if ( tracking->silentaim && tracking->silentaim_draw_fov && engine::state.load( ) )
    {
        int width = 0;
        int height = 0;
        globals->get_client_size( width, height );

        POINT cursor_pt{ };
        GetCursorPos( &cursor_pt );
        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
            ScreenToClient( globals->process_wnd, &cursor_pt );

        ImVec2 fov_center( static_cast< float >( cursor_pt.x ), static_cast< float >( cursor_pt.y ) );
        if ( cursor_pt.x < 0 || cursor_pt.y < 0 || cursor_pt.x > width || cursor_pt.y > height )
        {
            fov_center = ImVec2( static_cast< float >( width ) / 2.0f, static_cast< float >( height ) / 2.0f );
        }

        draw_list->AddCircle( fov_center, tracking->silentaim_fov,
                              visualizer->convert_float4( tracking->silentaim_fov_color ), 64, 1.4f );
    }

    
    if ( tracking->silentaim_tracer && tracking->silentaim_target_locked )
    {
        POINT cursor_pt{ };
        GetCursorPos( &cursor_pt );
        if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
            ScreenToClient( globals->process_wnd, &cursor_pt );

        draw_list->AddLine(
            ImVec2( static_cast< float >( cursor_pt.x ), static_cast< float >( cursor_pt.y ) ),
            ImVec2( tracking->silentaim_target_x, tracking->silentaim_target_y ),
            visualizer->convert_float4( tracking->silentaim_tracer_color ), 1.5f );
    }

    if ( !masterswitch )
    {
        return;
    }

    int drawn = 0;
    for ( const auto& entity : entities_snapshot )
    {
        if ( entity.self )
        {
            continue;
        }

        if ( entity.health <= 0.0f )
        {
            console::print( console::print_type_t::debug, "visuals: skipped %s (health=%.1f)\n", entity.name.c_str( ), entity.health );
            continue;
        }

        
        
        const std::uint64_t locked = tracking->locked_humanoid != 0
                                         ? tracking->locked_humanoid
                                         : tracking->silentaim_locked_humanoid;
        const bool highlighted = target_color_enabled && locked != 0 &&
                                 entity.humanoid == locked;
        const auto color = [ & ]( float* normal ) -> col32_t {
            return visualizer->convert_float4( highlighted ? target_color : normal );
        };

        auto [ bounding_box, status ] = visualizer->calculate_bounding( entity );

        if ( status )
        {
            bounding_box.Min.x = std::roundf( bounding_box.Min.x );
            bounding_box.Min.y = std::roundf( bounding_box.Min.y );
            bounding_box.Max.x = std::roundf( bounding_box.Max.x );
            bounding_box.Max.y = std::roundf( bounding_box.Max.y );

            if ( box_filled )
            {
                draw_list->AddRectFilled( bounding_box.Min, bounding_box.Max, visualizer->convert_float4( box_filled_color ) );
            }
        }

        
        
        if ( skeleton_enabled )
        {
            visualizer->draw_skeleton( entity, color( skeleton_color ) );
        }

        if ( !status )
        {
            console::print( console::print_type_t::debug, "visuals: skipped %s (no bounding box)\n", entity.name.c_str( ) );
            continue;
        }
        drawn++;

        if ( box_enabled )
        {
            visualizer->draw_box( bounding_box, color( box_color ) );
        }

        const auto flags = draw_list->Flags;

        draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLines;
        draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;
        draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;

        if ( name_enabled )
        {
            if ( overlay::tahoma_bold )
                ImGui::PushFont( overlay::tahoma_bold );

            visualizer->draw_text(
                bounding_box,
                vec2_t( bounding_box.Min.x, bounding_box.Min.y - 13.f ),
                color( name_color ),
                entity.name.c_str( ) );

            if ( overlay::tahoma_bold )
                ImGui::PopFont( );
        }

        if ( distance_enabled )
        {
            if ( overlay::tahoma_normal )
                ImGui::PushFont( overlay::tahoma_normal );

            visualizer->draw_text(
                bounding_box,
                vec2_t( bounding_box.Min.x, bounding_box.Max.y + 0.5f ),
                color( distance_color ),
                std::to_string( ( int )entity.distance ).c_str( ) );

            if ( overlay::tahoma_normal )
                ImGui::PopFont( );
        }

        if ( health_bar_enabled )
        {
            const float bar_width = 3.0f;
            const float bar_offset = 4.0f;
            const float bar_left = bounding_box.Min.x - bar_offset - bar_width;
            const float bar_right = bounding_box.Min.x - bar_offset;
            const float bar_top = bounding_box.Min.y;
            const float bar_bottom = bounding_box.Max.y;

            const float max_hp = entity.max_health > 0.0f ? entity.max_health : 100.0f;
            const float health_ratio = std::clamp( entity.health / max_hp, 0.0f, 1.0f );
            const float fill_top = bar_bottom - ( bar_bottom - bar_top ) * health_ratio;

            
            draw_list->AddRectFilled(
                vec2_t( bar_left - 1.0f, bar_top - 1.0f ),
                vec2_t( bar_right + 1.0f, bar_bottom + 1.0f ),
                IM_COL32( 0, 0, 0, 160 ) );

            
            col32_t fill_color;
            if ( highlighted )
            {
                fill_color = color( health_bar_color );
            }
            else if ( dynamic_health_color )
            {
                int r = static_cast< int >( std::clamp( ( 1.0f - health_ratio ) * 2.0f, 0.0f, 1.0f ) * 255.0f );
                int g = static_cast< int >( std::clamp( health_ratio * 2.0f, 0.0f, 1.0f ) * 255.0f );
                fill_color = IM_COL32( r, g, 40, 255 );
            }
            else
            {
                fill_color = color( health_bar_color );
            }

            if ( fill_top <= bar_bottom )
            {
                draw_list->AddRectFilled(
                    vec2_t( bar_left, fill_top ),
                    vec2_t( bar_right, bar_bottom ),
                    fill_color );
            }

            
            draw_list->AddRect(
                vec2_t( bar_left - 1.0f, bar_top - 1.0f ),
                vec2_t( bar_right + 1.0f, bar_bottom + 1.0f ),
                IM_COL32( 0, 0, 0, 255 ) );

            if ( health_text_enabled )
            {
                if ( overlay::tahoma_normal )
                    ImGui::PushFont( overlay::tahoma_normal );

                std::string hp_str = std::to_string( static_cast< int >( entity.health ) );
                auto text_size = ImGui::CalcTextSize( hp_str.c_str( ) );
                vec2_t hp_pos( bar_left - text_size.x - 2.0f, fill_top - text_size.y / 2.0f );

                draw_list->AddText( vec2_t( hp_pos.x + 1.0f, hp_pos.y + 1.0f ), IM_COL32( 0, 0, 0, 255 ), hp_str.c_str( ) );
                draw_list->AddText( hp_pos, fill_color, hp_str.c_str( ) );

                if ( overlay::tahoma_normal )
                    ImGui::PopFont( );
            }
        }

        if ( snaplines_enabled )
        {
            int width = 0;
            int height = 0;
            globals->get_client_size( width, height );

            vec2_t screen_bottom( static_cast< float >( width ) / 2.0f, static_cast< float >( height ) );
            vec2_t target_point( ( bounding_box.Min.x + bounding_box.Max.x ) / 2.0f, bounding_box.Max.y );
            draw_list->AddLine( screen_bottom, target_point, color( snaplines_color ), 1.0f );
        }

        if ( head_dot_enabled )
        {
            for ( const auto& bone : entity.bones )
            {
                if ( bone.name == "Head" )
                {
                    math::vector2 head_screen{ };
                    if ( visualizer->visual_engine.world_to_screen( bone.prim.object.pos, head_screen ) )
                    {
                        draw_list->AddCircleFilled( vec2_t( head_screen.x, head_screen.y ), 3.5f, color( head_dot_color ) );
                        draw_list->AddCircle( vec2_t( head_screen.x, head_screen.y ), 3.5f, IM_COL32( 0, 0, 0, 255 ), 0, 1.0f );
                    }
                    break;
                }
            }
        }

        draw_list->Flags = flags;
    }
}

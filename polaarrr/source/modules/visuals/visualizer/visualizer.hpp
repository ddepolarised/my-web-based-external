#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <utilities/cache/cache.hpp>

using bb_t = ImRect;
using vec2_t = ImVec2;
using col32_t = ImU32;

struct visualizer_t
{
    ImDrawList* draw_list;

    
    
    engine::visual_engine_t visual_engine;

    visualizer_t( ImDrawList* draw_list ) : draw_list( draw_list )
    {
    }

    void draw_text( bb_t bounding_box, vec2_t pos, col32_t col, const char* text, const char* text_end = ( const char* )0 );
    void draw_box( bb_t bounding_box, col32_t col );
    void draw_skeleton( const cache::entity_t& entity, col32_t col );

    std::pair< bb_t, bool > calculate_bounding( cache::entity_t entity );
    void min_box_size( bb_t& bounding_box, vec2_t min );


    col32_t convert_float4( float* col )
    {
        ImVec4 color = ImVec4( col[ 0 ], col[ 1 ], col[ 2 ], col[ 3 ] );
        return ImGui::ColorConvertFloat4ToU32( color );
    }
};
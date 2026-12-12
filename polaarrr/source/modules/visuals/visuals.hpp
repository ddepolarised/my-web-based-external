#pragma once

#include <memory>

struct visuals_t
{
    bool masterswitch = true;

    bool box_enabled = true;
    bool box_filled = false;
    bool skeleton_enabled = true;
    bool name_enabled = true;
    bool distance_enabled = true;
    bool health_bar_enabled = true;
    bool dynamic_health_color = true;
    bool health_text_enabled = false;
    bool snaplines_enabled = false;
    bool head_dot_enabled = false;

    float box_color[ 4 ] = { 1.f, 1.f, 1.f, 1.f };
    float box_filled_color[ 4 ] = { 0.f, 0.f, 0.f, 0.25f };
    float skeleton_color[ 4 ] = { 1.f, 1.f, 1.f, 1.f };
    float name_color[ 4 ] = { 1.f, 1.f, 1.f, 1.f };
    float distance_color[ 4 ] = { 1.f, 1.f, 1.f, 1.f };
    float health_bar_color[ 4 ] = { 0.2f, 1.f, 0.2f, 1.f };
    float snaplines_color[ 4 ] = { 1.f, 1.f, 1.f, 0.7f };
    float head_dot_color[ 4 ] = { 1.f, 0.2f, 0.2f, 1.f };

    
    bool target_color_enabled = false;
    float target_color[ 4 ] = { 1.f, 0.15f, 0.15f, 1.f };

    void draw( );
};

inline std::unique_ptr< visuals_t > visuals = std::make_unique< visuals_t >( );

#pragma once

#include <Windows.h>
#undef interface

#include <memory>
#include <string>

struct tracking_t
{
    bool enabled = false;
    int keybind = VK_RBUTTON;

    
    
    
    int activation_mode = 0;
    bool toggled = false;

    bool waiting_for_key = false;

    int mode = 0;   
    int hitbox = 0; 

    bool nearest_part = false;
    bool closest_point = false;
    bool sticky_target = true;

    
    bool enable_smoothing = true;
    float smooth_x = 8.7f;
    float smooth_y = 10.5f;

    bool enable_prediction = true;
    float prediction_x = 6.0f;
    float prediction_y = 6.0f;

    
    float fov = 150.0f;
    bool draw_fov = true;
    float fov_color[ 4 ] = { 0.35f, 0.65f, 1.0f, 0.45f };

    uint64_t locked_humanoid = 0;

    
    
    bool silentaim = false;
    int silentaim_keybind = VK_LBUTTON;
    int silentaim_activation_mode = 0; 
    int silentaim_part = 0;            
    bool silentaim_nearest_part = false;
    bool silentaim_closest_point = false;
    float silentaim_fov = 150.0f;
    bool silentaim_draw_fov = false;
    float silentaim_fov_color[ 4 ] = { 0.35f, 0.65f, 1.0f, 0.45f };
    int silentaim_hitchance = 100;
    bool silentaim_raycast = false;
    bool silentaim_tracer = false;
    float silentaim_tracer_color[ 4 ] = { 1.0f, 0.2f, 0.2f, 1.0f };

    
    bool silentaim_target_locked = false;
    std::uint64_t silentaim_locked_humanoid = 0;
    float silentaim_target_x = 0.0f;
    float silentaim_target_y = 0.0f;

    void run( );
    void silent_run( );
    static bool apply_fast_flags( int fps_cap = 10000 );
    static bool remove_fast_flags( );
};

const char* get_vk_name( int vk );

inline std::unique_ptr< tracking_t > tracking = std::make_unique< tracking_t >( );

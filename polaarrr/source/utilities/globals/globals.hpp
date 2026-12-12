#pragma once

#include <Windows.h>

#include <memory>
#include <mutex>

#include <engine/engine.hpp>

struct globals_t
{
    HWND overlay_wnd = nullptr;
    HWND process_wnd = nullptr;
    bool vsync = true;

    
    int menu_key = VK_INSERT;
    bool waiting_for_menu_key = false;

    bool fps_unlock_enabled = false;
    float target_fps = 360.0f;

    
    
    std::mutex game_mutex;

    
    bool get_client_size( int& width, int& height ) const;
};

struct game_t
{
    engine::datamodel_t datamodel;
    engine::visual_engine_t visual_engine;
    engine::instance_t players;
    engine::instance_t workspace;
    engine::instance_t local_player;
};

inline std::unique_ptr< globals_t > globals = std::make_unique< globals_t >( );
inline std::unique_ptr< game_t > game = std::make_unique< game_t >( );

#pragma once
#define STB_IMAGE_IMPLEMENTATION
#include <d3d11.h>
#include <dwmapi.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/backends/imgui_impl_win32.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <imgui/misc/imgui_freetype.h>

namespace overlay
{
    inline ID3D11Device* g_pd3d_device = nullptr;
    inline ID3D11DeviceContext* g_pd3d_device_context = nullptr;
    inline IDXGISwapChain* g_p_swap_chain = nullptr;
    inline UINT g_resize_width = 0, g_resize_height = 0;
    inline ID3D11RenderTargetView* g_main_render_target_view = nullptr;

    inline ImFont* tahoma_normal = nullptr;
    inline ImFont* tahoma_bold = nullptr;

    void run( );
    void cleanup_device_d3d( );
    void create_render_target( );
    void cleanup_render_target( );
    void move_gui( const HWND hWnd );

    bool create_device_d3d( HWND hWnd );
    bool is_gui_focus( const HWND hWnd );
}  
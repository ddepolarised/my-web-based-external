#include "overlay.hpp"

#include <engine/initialize/initialize.hpp>
#include <modules/visuals/visuals.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>

#include <graphics/resources/tahoma_bold.c>
#include <graphics/resources/tahoma_normal.c>

#pragma comment( lib, "winmm.lib" )

LRESULT WINAPI wnd_proc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam );

void overlay::run( )
{
    ImGui_ImplWin32_EnableDpiAwareness( );
    float main_scale = ImGui_ImplWin32_GetDpiScaleForMonitor( ::MonitorFromPoint( POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY ) );
    WNDCLASSEX wc = { };

    wc.cbClsExtra = NULL;
    wc.cbSize = sizeof( WNDCLASSEX );
    wc.cbWndExtra = NULL;
    wc.hbrBackground = ( HBRUSH )CreateSolidBrush( RGB( 0, 0, 0 ) );
    wc.hCursor = LoadCursor( nullptr, IDC_ARROW );
    wc.hIcon = LoadIcon( nullptr, IDI_APPLICATION );
    wc.hIconSm = LoadIcon( nullptr, IDI_APPLICATION );
    wc.hInstance = GetModuleHandle( nullptr );
    wc.lpfnWndProc = wnd_proc;
    wc.lpszClassName = "Cheat Window";
    wc.style = CS_VREDRAW | CS_HREDRAW;

    ::RegisterClassEx( &wc );
    
    
    
    const HWND hwnd = ::CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName,
        "Cheat",
        WS_POPUP,
        0,
        0,
        GetSystemMetrics( SM_CXSCREEN ),
        GetSystemMetrics( SM_CYSCREEN ),
        nullptr,
        nullptr,
        wc.hInstance,
        nullptr );

    if ( !hwnd )
    {
        console::print( console::print_type_t::error, "failed to create the overlay window (win32 error %lu)\n",
                        GetLastError( ) );
        ::UnregisterClass( wc.lpszClassName, wc.hInstance );
        task->run = false;
        return;
    }

    globals->overlay_wnd = hwnd;

    
    
    ::SetWindowLongPtr( hwnd, GWL_EXSTYLE,
                        ::GetWindowLongPtr( hwnd, GWL_EXSTYLE ) | WS_EX_TRANSPARENT | WS_EX_LAYERED );

    
    
    
    ::SetLayeredWindowAttributes( hwnd, RGB( 0, 0, 0 ), 255, LWA_ALPHA );

    
    
    const MARGINS margin = { -1, -1, -1, -1 };
    ::DwmExtendFrameIntoClientArea( hwnd, &margin );

    if ( !create_device_d3d( hwnd ) )
    {
        console::print( console::print_type_t::error, "failed to create the directx 11 device\n" );
        cleanup_device_d3d( );
        ::DestroyWindow( hwnd );
        ::UnregisterClass( wc.lpszClassName, wc.hInstance );
        task->run = false;
        return;
    }

    ::ShowWindow( hwnd, SW_SHOWNOACTIVATE );
    ::UpdateWindow( hwnd );

    IMGUI_CHECKVERSION( );
    ImGui::CreateContext( );
    ImGuiIO& io = ImGui::GetIO( );
    io.IniFilename = nullptr;

    ImGui_ImplWin32_Init( hwnd );
    ImGui_ImplDX11_Init( g_pd3d_device, g_pd3d_device_context );

    ImGui::StyleColorsDark( );
    ImGuiStyle& style = ImGui::GetStyle( );
    style.ScaleAllSizes( main_scale );
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 2.0f;
    style.TabRounding = 4.0f;
    style.ScrollbarRounding = 3.0f;
    style.ItemSpacing = ImVec2( 8.0f, 6.0f );
    style.FramePadding = ImVec2( 6.0f, 4.0f );

    
    
    ImVec4* colors = style.Colors;
    colors[ ImGuiCol_WindowBg ] = ImVec4( 0.08f, 0.11f, 0.16f, 1.00f );
    colors[ ImGuiCol_ChildBg ] = ImVec4( 0.08f, 0.11f, 0.16f, 1.00f );
    colors[ ImGuiCol_PopupBg ] = ImVec4( 0.08f, 0.11f, 0.16f, 1.00f );
    colors[ ImGuiCol_MenuBarBg ] = ImVec4( 0.10f, 0.15f, 0.22f, 1.00f );
    colors[ ImGuiCol_Border ] = ImVec4( 0.18f, 0.26f, 0.38f, 1.00f );
    colors[ ImGuiCol_TitleBg ] = ImVec4( 0.14f, 0.22f, 0.34f, 1.00f );
    colors[ ImGuiCol_TitleBgActive ] = ImVec4( 0.18f, 0.29f, 0.44f, 1.00f );
    colors[ ImGuiCol_FrameBg ] = ImVec4( 0.12f, 0.17f, 0.24f, 1.00f );
    colors[ ImGuiCol_FrameBgHovered ] = ImVec4( 0.16f, 0.24f, 0.35f, 1.00f );
    colors[ ImGuiCol_FrameBgActive ] = ImVec4( 0.22f, 0.34f, 0.50f, 1.00f );
    colors[ ImGuiCol_CheckMark ] = ImVec4( 0.30f, 0.62f, 1.00f, 1.00f );
    colors[ ImGuiCol_SliderGrab ] = ImVec4( 0.30f, 0.60f, 0.95f, 1.00f );
    colors[ ImGuiCol_SliderGrabActive ] = ImVec4( 0.40f, 0.70f, 1.00f, 1.00f );
    colors[ ImGuiCol_Button ] = ImVec4( 0.16f, 0.26f, 0.38f, 1.00f );
    colors[ ImGuiCol_ButtonHovered ] = ImVec4( 0.22f, 0.36f, 0.54f, 1.00f );
    colors[ ImGuiCol_ButtonActive ] = ImVec4( 0.28f, 0.46f, 0.70f, 1.00f );
    colors[ ImGuiCol_Header ] = ImVec4( 0.14f, 0.23f, 0.35f, 1.00f );
    colors[ ImGuiCol_HeaderHovered ] = ImVec4( 0.20f, 0.32f, 0.48f, 1.00f );
    colors[ ImGuiCol_HeaderActive ] = ImVec4( 0.24f, 0.40f, 0.60f, 1.00f );
    colors[ ImGuiCol_Tab ] = ImVec4( 0.13f, 0.20f, 0.30f, 1.00f );
    colors[ ImGuiCol_TabHovered ] = ImVec4( 0.22f, 0.36f, 0.55f, 1.00f );
    colors[ ImGuiCol_TabActive ] = ImVec4( 0.19f, 0.32f, 0.48f, 1.00f );

    
    
    const unsigned int freetype_flags = ImGuiFreeTypeLoaderFlags_LightHinting;
    io.Fonts->SetFontLoader( ImGuiFreeType::GetFontLoader( ) );
    io.Fonts->FontLoaderFlags = freetype_flags;

    ImFontConfig font_config{ };
    font_config.FontDataOwnedByAtlas = false;
    font_config.PixelSnapH = true;
    font_config.OversampleH = 2;
    font_config.OversampleV = 1;
    font_config.RasterizerMultiply = 1.05f;
    font_config.FontLoaderFlags = freetype_flags;

    constexpr float ui_font_size = 15.0f;

    
    
    auto load_ui_font = [ & ]( const char* file_path, const unsigned char* fallback_data, int fallback_size ) -> ImFont*
    {
        ImFontConfig file_config{ };
        file_config.FontDataOwnedByAtlas = true;
        file_config.PixelSnapH = font_config.PixelSnapH;
        file_config.OversampleH = font_config.OversampleH;
        file_config.OversampleV = font_config.OversampleV;
        file_config.RasterizerMultiply = font_config.RasterizerMultiply;
        file_config.FontLoaderFlags = font_config.FontLoaderFlags;

        if ( ImFont* font = io.Fonts->AddFontFromFileTTF( file_path, ui_font_size, &file_config ) )
            return font;

        ImFontConfig memory_config{ };
        memory_config.FontDataOwnedByAtlas = false;
        memory_config.PixelSnapH = font_config.PixelSnapH;
        memory_config.OversampleH = font_config.OversampleH;
        memory_config.OversampleV = font_config.OversampleV;
        memory_config.RasterizerMultiply = font_config.RasterizerMultiply;
        memory_config.FontLoaderFlags = font_config.FontLoaderFlags;

        return io.Fonts->AddFontFromMemoryTTF( const_cast< unsigned char* >( fallback_data ), fallback_size, ui_font_size, &memory_config );
    };

    tahoma_normal = load_ui_font( "C:\\Windows\\Fonts\\segoeui.ttf", tahoma, static_cast< int >( sizeof( tahoma ) ) );
    tahoma_bold = load_ui_font( "C:\\Windows\\Fonts\\segoeuib.ttf", tahomab, static_cast< int >( sizeof( tahomab ) ) );

    if ( !tahoma_normal || !tahoma_bold )
    {
        console::print( console::print_type_t::warning, "could not load the UI fonts, falling back to the default font\n" );

        if ( !tahoma_normal )
            tahoma_normal = io.Fonts->AddFontDefault( );
        if ( !tahoma_bold )
            tahoma_bold = io.Fonts->AddFontDefault( );
    }

    console::print( console::print_type_t::success, "overlay running, features are controlled from the web panel\n" );

    bool done = false;

    timeBeginPeriod( 1 );

    while ( !done && task->run.load( ) )
    {
        MSG msg;
        while ( ::PeekMessage( &msg, nullptr, 0U, 0U, PM_REMOVE ) )
        {
            ::TranslateMessage( &msg );
            ::DispatchMessage( &msg );
            if ( msg.message == WM_QUIT )
            {
                done = true;
            }
        }
        if ( done )
        {
            break;
        }

        if ( g_resize_width != 0 && g_resize_height != 0 )
        {
            cleanup_render_target( );
            g_p_swap_chain->ResizeBuffers( 0, g_resize_width, g_resize_height, DXGI_FORMAT_UNKNOWN, 0 );
            g_resize_width = g_resize_height = 0;
            create_render_target( );
        }

        ImGui_ImplDX11_NewFrame( );
        ImGui_ImplWin32_NewFrame( );
        ImGui::NewFrame( );

        move_gui( globals->overlay_wnd );

        
        

        
        
        if ( engine::state.load( ) )
        {
            visuals->draw( );
        }

        ImGui::Render( );
        const float clear_color[ 4 ] = { 0.f, 0.f, 0.f, 0.f };
        g_pd3d_device_context->OMSetRenderTargets( 1, &g_main_render_target_view, nullptr );
        g_pd3d_device_context->ClearRenderTargetView( g_main_render_target_view, clear_color );
        ImGui_ImplDX11_RenderDrawData( ImGui::GetDrawData( ) );
        g_p_swap_chain->Present( globals->vsync ? 1 : 0, 0 );

        std::this_thread::yield( );
    }
    timeEndPeriod( 1 );

    console::print( console::print_type_t::info, "overlay shutting down\n" );

    ImGui_ImplDX11_Shutdown( );
    ImGui_ImplWin32_Shutdown( );
    ImGui::DestroyContext( );
    cleanup_device_d3d( );
    ::DestroyWindow( hwnd );
    ::UnregisterClass( wc.lpszClassName, wc.hInstance );

    globals->overlay_wnd = nullptr;

    
    task->run = false;
}

bool overlay::create_device_d3d( HWND hwnd )
{
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory( &sd, sizeof( sd ) );
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL feature_level;
    const D3D_FEATURE_LEVEL feature_level_array[] = { D3D_FEATURE_LEVEL_11_0 };
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        feature_level_array,
        1,
        D3D11_SDK_VERSION,
        &sd,
        &g_p_swap_chain,
        &g_pd3d_device,
        &feature_level,
        &g_pd3d_device_context );

    if ( res != S_OK )
    {
        return false;
    }

    create_render_target( );
    return true;
}

void overlay::cleanup_device_d3d( )
{
    cleanup_render_target( );
    if ( g_p_swap_chain )
    {
        g_p_swap_chain->Release( );
        g_p_swap_chain = nullptr;
    }
    if ( g_pd3d_device_context )
    {
        g_pd3d_device_context->Release( );
        g_pd3d_device_context = nullptr;
    }
    if ( g_pd3d_device )
    {
        g_pd3d_device->Release( );
        g_pd3d_device = nullptr;
    }
}

void overlay::create_render_target( )
{
    ID3D11Texture2D* p_back_buffer;
    g_p_swap_chain->GetBuffer( 0, IID_PPV_ARGS( &p_back_buffer ) );
    if ( p_back_buffer )
    {
        g_pd3d_device->CreateRenderTargetView( p_back_buffer, nullptr, &g_main_render_target_view );
        p_back_buffer->Release( );
    }
}

void overlay::cleanup_render_target( )
{
    if ( g_main_render_target_view )
    {
        g_main_render_target_view->Release( );
        g_main_render_target_view = nullptr;
    }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam );

LRESULT WINAPI wnd_proc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam )
{
    if ( ImGui_ImplWin32_WndProcHandler( hwnd, msg, wparam, lparam ) )
    {
        return true;
    }

    switch ( msg )
    {
        case WM_SIZE:
            if ( wparam != SIZE_MINIMIZED )
            {
                overlay::g_resize_width = ( UINT )LOWORD( lparam );
                overlay::g_resize_height = ( UINT )HIWORD( lparam );
            }
            return 0;
        case WM_SYSCOMMAND:
            if ( ( wparam & 0xfff0 ) == SC_KEYMENU )
            {
                return 0;
            }
            break;
        case WM_DESTROY: ::PostQuitMessage( 0 ); return 0;
    }
    return ::DefWindowProcA( hwnd, msg, wparam, lparam );
}

bool overlay::is_gui_focus( const HWND overlay_wnd )
{
    const HWND foreground_window = GetForegroundWindow( );
    if ( !foreground_window )
        return true;

    if ( foreground_window == overlay_wnd )
        return true;

    if ( globals->process_wnd && foreground_window == globals->process_wnd )
        return true;

    char fg_class[ 128 ]{ };
    GetClassNameA( foreground_window, fg_class, sizeof( fg_class ) );

    if ( strcmp( fg_class, "Cheat Window" ) == 0 || strcmp( fg_class, "WINDOWSCLIENT" ) == 0 )
        return true;

    return false;
}

void overlay::move_gui( const HWND overlay_wnd )
{
    if ( !overlay_wnd || !IsWindow( overlay_wnd ) )
    {
        return;
    }

    if ( !globals->process_wnd || !IsWindow( globals->process_wnd ) )
    {
        globals->process_wnd = FindWindowA( "WINDOWSCLIENT", nullptr );
        if ( !globals->process_wnd )
            globals->process_wnd = FindWindowA( nullptr, "Roblox" );
    }

    if ( globals->process_wnd && IsWindow( globals->process_wnd ) )
    {
        RECT rect{ };
        if ( GetClientRect( globals->process_wnd, &rect ) )
        {
            POINT top_left{ rect.left, rect.top };
            POINT bottom_right{ rect.right, rect.bottom };

            ClientToScreen( globals->process_wnd, &top_left );
            ClientToScreen( globals->process_wnd, &bottom_right );

            const int width = bottom_right.x - top_left.x;
            const int height = bottom_right.y - top_left.y;

            if ( width > 0 && height > 0 )
            {
                SetWindowPos( overlay_wnd, HWND_TOPMOST, top_left.x, top_left.y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW );
            }
        }
    }
    else
    {
        SetWindowPos( overlay_wnd, HWND_TOPMOST, 0, 0, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ), SWP_NOACTIVATE | SWP_SHOWWINDOW );
    }

    ShowWindow( overlay_wnd, SW_SHOWNOACTIVATE );
}
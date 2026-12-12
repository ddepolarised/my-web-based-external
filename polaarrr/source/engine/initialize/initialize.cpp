#include "initialize.hpp"

#include <engine/offsets/offsets.hpp>
#include <memory/memory.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>
#include <utilities/web/web.hpp>

#include <Windows.h>

namespace
{
    std::uint64_t last_datamodel = 0;
    std::uint64_t last_visual_engine = 0;

    bool attach_to_game( )
    {
        if ( g_memory->is_attached( ) )
        {
            if ( g_memory->is_process_alive( ) )
                return true;

            console::print( console::print_type_t::warning, "roblox process is gone, detaching\n" );
            g_memory->detach( );
        }

        static bool waiting_logged = false;

        if ( !g_memory->attach( "RobloxPlayerBeta.exe" ) )
        {
            if ( !waiting_logged )
            {
                waiting_logged = true;

                if ( g_memory->last_error == ERROR_NOT_FOUND )
                    console::print( console::print_type_t::info, "waiting for RobloxPlayerBeta.exe to start...\n" );
                else
                    console::print( console::print_type_t::error,
                                    "could not open RobloxPlayerBeta.exe (win32 error %lu), try running as administrator\n",
                                    g_memory->last_error );
            }

            return false;
        }

        waiting_logged = false;

        console::print( console::print_type_t::success, "attached to RobloxPlayerBeta.exe (pid %d, image base 0x%llx)\n",
                        g_memory->process_id, g_memory->image_base );

        last_datamodel = 0;
        last_visual_engine = 0;

        return true;
    }
}  

std::uint64_t engine::get_datamodel( )
{
    const auto fake_data_model = g_memory->simple_read< std::uint64_t >( g_memory->image_base + Offsets::FakeDataModel::Pointer );
    if ( !g_memory->isv( fake_data_model ) )
        return 0;

    const auto real_data_model = g_memory->simple_read< std::uint64_t >( fake_data_model + Offsets::FakeDataModel::RealDataModel );
    if ( !g_memory->isv( real_data_model ) )
        return 0;

    return real_data_model;
}

std::uint64_t engine::get_visual_engine( )
{
    const auto visual_engine = g_memory->simple_read< std::uint64_t >( g_memory->image_base + Offsets::VisualEngine::Pointer );
    if ( !g_memory->isv( visual_engine ) )
        return 0;

    return visual_engine;
}

bool engine::rescan_game( )
{
    if ( !attach_to_game( ) )
        return false;

    const auto datamodel = get_datamodel( );
    if ( !datamodel )
    {
        console::print( console::print_type_t::debug, "datamodel not resolved yet\n" );
        return false;
    }

    const auto visual_engine = get_visual_engine( );
    if ( !visual_engine )
    {
        console::print( console::print_type_t::debug, "visual engine not resolved yet\n" );
        return false;
    }

    engine::datamodel_t datamodel_object( datamodel );

    if ( !datamodel_object.is_game_loaded( ) )
    {
        console::print( console::print_type_t::debug, "datamodel found but GameLoaded flag is false; continuing anyway\n" );
    }

    const auto players = datamodel_object.find_first_child_of_class( "Players" );
    if ( !g_memory->isv( players.address ) )
    {
        console::print( console::print_type_t::debug, "could not find the Players service\n" );
        return false;
    }

    const auto workspace = datamodel_object.get_workspace( );
    if ( !g_memory->isv( workspace.address ) )
    {
        console::print( console::print_type_t::debug, "could not find the Workspace service\n" );
        return false;
    }

    const auto local_player_address =
        g_memory->simple_read< std::uint64_t >( players.address + Offsets::Player::LocalPlayer );

    if ( !g_memory->isv( local_player_address ) )
    {
        console::print( console::print_type_t::debug, "could not find the local player\n" );
        return false;
    }

    
    {
        std::lock_guard lock( globals->game_mutex );

        game->datamodel = datamodel_object;
        game->visual_engine = engine::visual_engine_t( visual_engine );
        game->players = players;
        game->workspace = workspace;
        game->local_player = engine::instance_t( local_player_address );
    }

    if ( !globals->process_wnd || !IsWindow( globals->process_wnd ) )
    {
        globals->process_wnd = FindWindowA( nullptr, "Roblox" );
        if ( !globals->process_wnd )
            globals->process_wnd = FindWindowA( "WINDOWSCLIENT", nullptr );
    }

    
    if ( datamodel != last_datamodel || visual_engine != last_visual_engine )
    {
        last_datamodel = datamodel;
        last_visual_engine = visual_engine;

        console::print( console::print_type_t::info, "datamodel     -> 0x%llx (%s)\n", datamodel,
                        datamodel_object.get_name( ).c_str( ) );
        console::print( console::print_type_t::success, "injected to the game (PID: %lu)\n", g_memory->process_id );
    }

    return true;
}

void engine::initialize( )
{
    console::print( console::print_type_t::info, "waiting for injection...\n" );

    while ( task->run.load( ) )
    {
        if ( !web::launched.load( ) )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
            continue;
        }

        const bool initialized = rescan_game( );
        state = initialized;

        std::this_thread::sleep_for( std::chrono::milliseconds( initialized ? 1000 : 500 ) );
    }

    console::print( console::print_type_t::info, "engine thread stopped\n" );
}

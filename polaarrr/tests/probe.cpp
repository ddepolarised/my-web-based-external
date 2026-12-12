


#include <Windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include <engine/engine.hpp>
#include <engine/initialize/initialize.hpp>
#include <engine/offsets/offsets.hpp>
#include <memory/memory.hpp>
#include <utilities/console/console.hpp>

static void dump( const engine::instance_t& instance, int depth, int max_depth )
{
    for ( int i = 0; i < depth; i++ )
        printf( "  " );

    printf( "%s [%s] @0x%llx\n", instance.get_name( ).c_str( ), instance.get_class_name( ).c_str( ),
            ( unsigned long long )instance.address );

    if ( depth >= max_depth )
        return;

    for ( const auto& child : instance.get_children( ) )
        dump( child, depth + 1, max_depth );
}

int main( )
{
    console::initialize( );

    printf( "polar probe\n" );
    printf( "-----------------\n" );

    if ( !g_memory->attach( "RobloxPlayerBeta.exe" ) )
    {
        printf( "could not attach (win32 error %lu)\n", g_memory->last_error );
        return 1;
    }

    printf( "attached, pid %d, image base 0x%llx\n", g_memory->process_id,
            ( unsigned long long )g_memory->image_base );

    const auto datamodel_address = engine::get_datamodel( );
    const auto visual_engine_address = engine::get_visual_engine( );

    printf( "datamodel      : 0x%llx\n", ( unsigned long long )datamodel_address );
    printf( "visual engine  : 0x%llx\n", ( unsigned long long )visual_engine_address );

    if ( !datamodel_address )
        return 1;

    engine::datamodel_t datamodel( datamodel_address );
    printf( "datamodel name : %s\n", datamodel.get_name( ).c_str( ) );
    printf( "game loaded    : %s\n", datamodel.is_game_loaded( ) ? "yes" : "no" );
    printf( "in game        : %s\n", datamodel.is_in_game( ) ? "yes" : "no" );

    
    printf( "\n--- raw instance header ---\n" );
    for ( std::uint64_t offset = 0; offset <= 0x88; offset += 8 )
    {
        const auto value = g_memory->simple_read< std::uint64_t >( datamodel_address + offset );
        printf( "  +0x%02llx : 0x%016llx%s\n", ( unsigned long long )offset, ( unsigned long long )value,
                value && g_memory->isv( value ) ? "" : "  (not a pointer)" );
    }

    printf( "\n--- children container ---\n" );
    const std::uint64_t container = g_memory->simple_read< std::uint64_t >( datamodel_address + 0x70 );
    printf( "  instance + 0x70 = 0x%llx\n", ( unsigned long long )container );

    if ( container && g_memory->isv( container ) )
    {
        for ( int i = 0; i < 3; i++ )
        {
            const auto value = g_memory->simple_read< std::uint64_t >( container + i * 8 );
            printf( "  [container + 0x%02x] = 0x%llx\n", i * 8, ( unsigned long long )value );
        }
    }

    for ( int i = 0; i < 3; i++ )
    {
        const auto value = g_memory->simple_read< std::uint64_t >( datamodel_address + 0x78 + i * 8 );
        printf( "  [instance + 0x%02x] = 0x%llx\n", 0x78 + i * 8, ( unsigned long long )value );
    }

    printf( "\n--- instance tree ---\n" );
    const auto children = engine::instance_t( datamodel_address ).get_children( );
    printf( "datamodel has %zu children\n", children.size( ) );

    for ( const auto& child : children )
    {
        printf( "  %-28s [%s] @0x%llx\n", child.get_name( ).c_str( ), child.get_class_name( ).c_str( ),
                ( unsigned long long )child.address );
    }

    printf( "\n--- players ---\n" );
    const auto players = engine::instance_t( datamodel_address ).find_first_child_of_class( "Players" );
    printf( "players @0x%llx\n", ( unsigned long long )players.address );

    if ( g_memory->isv( players.address ) )
    {
        for ( const auto& player : players.get_children( ) )
        {
            printf( "  player %s [%s] @0x%llx\n", player.get_name( ).c_str( ), player.get_class_name( ).c_str( ),
                    ( unsigned long long )player.address );

            const auto character =
                engine::instance_t( g_memory->simple_read< std::uint64_t >( player.address + Offsets::Player::ModelInstance ) );
            printf( "    character %s [%s] @0x%llx\n", character.get_name( ).c_str( ), character.get_class_name( ).c_str(),
                    ( unsigned long long )character.address );

            for ( const auto& part : character.get_children( ) )
            {
                printf( "      %s [%s]\n", part.get_name( ).c_str( ), part.get_class_name( ).c_str( ) );
            }
        }
    }

    printf( "\n--- workspace ---\n" );
    const auto workspace = datamodel.get_workspace( );
    printf( "workspace %s [%s] @0x%llx\n", workspace.get_name( ).c_str( ), workspace.get_class_name( ).c_str(),
            ( unsigned long long )workspace.address );

    printf( "\nreads: %llu, failed: %llu\n", g_memory->read_count, g_memory->read_failures );

    g_memory->detach( );
    return 0;
}

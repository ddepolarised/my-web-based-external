


#include <Windows.h>

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <engine/engine.hpp>
#include <engine/initialize/initialize.hpp>
#include <memory/memory.hpp>
#include <utilities/cache/cache.hpp>
#include <utilities/console/console.hpp>
#include <utilities/globals/globals.hpp>
#include <utilities/task/task.hpp>

static int g_failures = 0;

static void check( bool condition, const char* what )
{
    printf( "  [%s] %s\n", condition ? " ok " : "FAIL", what );
    if ( !condition )
        g_failures++;
}

struct published_t
{
    std::uint64_t datamodel;
    std::uint64_t inline_parent;
    std::uint64_t players;
    std::uint64_t player;
    std::uint64_t character;
};

int main( )
{
    console::initialize( );

    printf( "polar self test\n" );
    printf( "---------------------\n" );

    
    STARTUPINFOA si{ };
    si.cb = sizeof( si );
    PROCESS_INFORMATION pi{ };

    if ( !CreateProcessA( "fake_target.exe", nullptr, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi ) )
    {
        printf( "could not start fake_target.exe (%lu)\n", GetLastError( ) );
        return 1;
    }

    printf( "fake target pid %lu\n", pi.dwProcessId );

    
    published_t published{ };
    for ( int i = 0; i < 100 && !published.datamodel; i++ )
    {
        HANDLE mapping = OpenFileMappingA( FILE_MAP_ALL_ACCESS, FALSE, "Local\\roblox_base_selftest" );
        if ( mapping )
        {
            void* view = MapViewOfFile( mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof( published_t ) );
            if ( view )
            {
                published = *static_cast< published_t* >( view );
                UnmapViewOfFile( view );
            }
            CloseHandle( mapping );
        }

        if ( !published.datamodel )
            Sleep( 50 );
    }

    check( published.datamodel != 0, "fake target published its datamodel" );

    
    check( g_memory->attach( "fake_target.exe" ), "attached to the fake target" );
    check( g_memory->image_base != 0, "resolved the image base" );
    check( g_memory->is_process_alive( ), "the target process is alive" );

    
    {
        const auto value = g_memory->simple_read< std::uint64_t >( published.datamodel + 0x18 );
        check( value != 0, "read the class descriptor of the datamodel" );

        std::uint32_t marker = 0xDEADBEEF;
        
        const auto scratch = published.datamodel + 0x40;
        check( g_memory->simple_write< std::uint32_t >( scratch, marker ), "wrote a marker into the target" );
        check( g_memory->simple_read< std::uint32_t >( scratch ) == marker, "read the marker back" );

        g_memory->simple_write< std::uint32_t >( scratch, 0 );
    }

    
    {
        engine::instance_t datamodel( published.datamodel );

        check( datamodel.get_name( ) == "Ugc", "read the datamodel name" );
        check( datamodel.get_class_name( ) == "Instance", "read the datamodel class name" );

        const auto children = datamodel.get_children( );
        check( children.size( ) == 2, "datamodel has exactly 2 children (not the spare capacity)" );

        if ( children.size( ) == 2 )
        {
            check( children[ 0 ].get_name( ) == "Players", "first child is Players" );
            check( children[ 1 ].get_name( ) == "Workspace", "second child is Workspace" );
        }

        const auto players = datamodel.find_first_child_of_class( "Instance" );
        check( g_memory->isv( players.address ), "found a child by class name" );

        const auto players_by_name = datamodel.find_first_child( "Players" );
        check( players_by_name.address == ( children.size( ) ? children[ 0 ].address : 0 ), "found Players by name" );

        if ( children.size( ) == 2 )
        {
            const auto player_children = children[ 0 ].get_children( );
            check( player_children.size( ) == 1, "Players has exactly 1 child" );
            if ( player_children.size( ) == 1 )
            {
                const auto player_instance = player_children[ 0 ];
                const auto character_address = g_memory->simple_read< std::uint64_t >( player_instance.address + 0x2a0 );
                check( character_address == published.character, "the player points at its character model" );

                const auto parts = engine::instance_t( character_address ).get_children( );
                check( parts.size( ) == 4, "the character has exactly 4 direct children" );

                if ( parts.size( ) == 4 )
                {
                    check( parts[ 0 ].get_class_name( ) == "Humanoid", "child 0 is a Humanoid" );
                    check( parts[ 1 ].get_name( ) == "HumanoidRootPart", "child 1 is the HumanoidRootPart" );
                    check( parts[ 2 ].get_name( ) == "UpperTorso", "child 2 is the UpperTorso" );
                    check( parts[ 3 ].get_name( ) == "LowerTorso", "child 3 is the LowerTorso" );
                }
            }
        }
    }

    
    {
        check( published.inline_parent != 0, "fake target published the inline instance" );

        engine::instance_t inline_parent( published.inline_parent );
        const auto inline_children = inline_parent.get_children( );

        check( inline_children.size( ) == 2, "inline instance has exactly 2 children" );

        if ( inline_children.size( ) == 2 )
        {
            check( inline_children[ 0 ].get_name( ) == "InlineA", "inline child 0 is InlineA" );
            check( inline_children[ 1 ].get_name( ) == "InlineB", "inline child 1 is InlineB" );
        }
    }

    
    {
        {
            std::lock_guard lock( globals->game_mutex );
            game->players = engine::instance_t( published.players );
            game->local_player = engine::instance_t( published.player );
        }

        engine::state = true;

        
        
        std::thread worker( [ ] { cache::update_identities( ); } );
        std::this_thread::sleep_for( std::chrono::milliseconds( 1200 ) );
        task->run = false;
        worker.join();
        task->run = true;

        std::vector< cache::entity_t > identities;
        {
            std::lock_guard lock( cache::mutex );
            identities = cache::identities;
        }

        check( identities.size() == 1, "the cache found exactly one player" );

        if ( identities.size() == 1 )
        {
            const auto& entity = identities[ 0 ];

            check( entity.name == "Enemy", "the entity has the player name" );
            check( entity.humanoid != 0, "the entity has a humanoid" );
            check( entity.self, "the entity is marked as the local player" );
            check( entity.health == 75.0f, "the entity health was read" );
            check( entity.max_health == 100.0f, "the entity max health was read" );

            
            
            check( entity.bones.size() == 8, "the cache found all 8 nested body parts" );

            bool found_head = false;
            bool found_root = false;
            for ( const auto& bone : entity.bones )
            {
                if ( bone.name == "Head" )
                    found_head = true;
                if ( bone.name == "HumanoidRootPart" )
                    found_root = true;
            }

            check( found_head, "the nested Head is part of the entity" );
            check( found_root, "the HumanoidRootPart is part of the entity" );
        }
    }

    
    {
        check( !g_memory->isv( 0 ), "address 0 is rejected" );
        check( !g_memory->isv( 0x10 ), "a tiny address is rejected" );
        check( !g_memory->read_buffer( 0, nullptr, 0 ), "a null read is rejected" );
    }

    
    g_memory->detach( );
    check( !g_memory->is_attached( ), "detached cleanly" );

    TerminateProcess( pi.hProcess, 0 );
    CloseHandle( pi.hThread );
    CloseHandle( pi.hProcess );

    printf( "---------------------\n" );
    printf( g_failures ? "%d CHECK(S) FAILED\n" : "all checks passed (%d failures)\n", g_failures );

    return g_failures ? 1 : 0;
}

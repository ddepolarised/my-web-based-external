#include "../engine.hpp"

std::uint64_t engine::datamodel_t::get_place_id( )
{
    return g_memory->simple_read< std::uint64_t >( address + Offsets::DataModel::PlaceId );
}

std::uint64_t engine::datamodel_t::get_game_id( )
{
    return g_memory->simple_read< std::uint64_t >( address + Offsets::DataModel::GameId );
}

bool engine::datamodel_t::is_game_loaded( )
{
    return g_memory->simple_read< bool >( address + Offsets::DataModel::GameLoaded );
}

bool engine::datamodel_t::is_in_game( )
{
    const auto name = get_name( );

    return name == "Ugc" || name == "game" || name == "Game";
}

engine::instance_t engine::datamodel_t::get_workspace()
{
    return instance_t( g_memory->simple_read< std::uint64_t >( address + Offsets::DataModel::Workspace ) );
}

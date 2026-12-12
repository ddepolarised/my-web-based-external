#pragma once

#include <atomic>
#include <cstdint>

namespace engine
{
    
    
    inline std::atomic< bool > state{ false };

    std::uint64_t get_datamodel( );
    std::uint64_t get_visual_engine( );

    bool rescan_game( );
    void initialize( );
}  

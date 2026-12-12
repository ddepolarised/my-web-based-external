#pragma once
#include <atomic>

namespace web
{
    inline std::atomic< bool > launched{ false };
    inline std::atomic< bool > autoinject{ false };
    inline std::atomic< bool > cleanup_requested{ false };
    inline std::atomic< bool > cleanup_on_exit{ false };
    inline std::atomic< bool > settings_open{ false };
    inline std::atomic< bool > panic_key_enabled{ false };
    inline std::atomic< int > panic_keybind{ 0 };
    inline std::atomic< bool > cleanup_key_enabled{ false };
    inline std::atomic< int > cleanup_keybind{ 0 };

    void restore_settings( );
    void run( );
}




#define NOMINMAX
#include <Windows.h>

#include "raycast_silent.hpp"

#include <engine/offsets/offsets.hpp>
#include <memory/memory.hpp>
#include <utilities/console/console.hpp>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

#ifndef CFG_CALL_TARGET_VALID
#define CFG_CALL_TARGET_VALID 0x00000001
#endif

namespace Cheat
{
    namespace Features
    {
        namespace RaycastSilent
        {
            namespace
            {
                constexpr int k_abi = 0;

                constexpr std::uintptr_t desc_rva_z = Offsets::WorldRoot::RaycastBoundDesc;
                constexpr std::uintptr_t bound_fn_offset = Offsets::WorldRoot::RaycastBoundFn;
                constexpr std::size_t k_stub_bytes = 0x200;

#pragma pack( push, 4 )
                struct RaycastState
                {
                    std::uint32_t active = 0;
                    std::uint32_t reserved = 0;   
                    float target_x = 0.f;
                    float target_y = 0.f;
                    float target_z = 0.f;
                    float scale = 1.15f;
                    std::uint64_t calls = 0;
                };
#pragma pack( pop )

                static_assert( offsetof( RaycastState, active ) == 0x00, "active" );
                static_assert( offsetof( RaycastState, target_x ) == 0x08, "target" );
                static_assert( offsetof( RaycastState, calls ) == 0x18, "calls" );

                struct Hook
                {
                    std::uintptr_t thunk = 0;
                    std::uintptr_t state = 0;
                    std::uintptr_t originalFunction = 0;
                    std::uintptr_t module_base = 0;
                    bool thunk_owned = false;
                    bool installed = false;
                    bool active = false;
                };

                Hook g_hook{ };
                bool g_wallbang = false;
                std::chrono::steady_clock::time_point g_lastFail{ };

                bool ok_addr( std::uintptr_t a )
                {
                    return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull;
                }

                bool w_mem( std::uintptr_t a, const void* d, std::size_t s )
                {
                    if ( !ok_addr( a ) || !d || !s || !g_memory->is_attached( ) )
                        return false;

                    return g_memory->write_buffer( a, const_cast< void* >( d ), s );
                }

                std::size_t pg( )
                {
                    static const std::size_t p = [ ]( ) {
                        SYSTEM_INFO i{ };
                        GetSystemInfo( &i );
                        return i.dwPageSize ? static_cast< std::size_t >( i.dwPageSize ) : 0x1000u;
                    }( );
                    return p;
                }

                DWORD query_protect( std::uintptr_t a )
                {
                    return g_memory->query_protection( a );
                }

                bool is_executable_protect( DWORD p )
                {
                    const DWORD x = p & 0xFF;
                    return x == PAGE_EXECUTE || x == PAGE_EXECUTE_READ ||
                           x == PAGE_EXECUTE_READWRITE || x == PAGE_EXECUTE_WRITECOPY;
                }

                bool protect_remote( std::uintptr_t address, std::size_t size, DWORD protection,
                                     DWORD* old_protect = nullptr )
                {
                    if ( !ok_addr( address ) || !size || !g_memory->is_attached( ) )
                        return false;

                    const std::uintptr_t page_mask = ~( static_cast< std::uintptr_t >( pg( ) ) - 1 );
                    const std::uintptr_t base = address & page_mask;
                    const std::uintptr_t end = ( address + size + pg( ) - 1 ) & page_mask;
                    const std::size_t span = static_cast< std::size_t >( end - base );

                    DWORD old = 0;
                    if ( g_memory->set_protection( base, span, protection, &old ) )
                    {
                        if ( old_protect )
                            *old_protect = old;
                        return true;
                    }

                    
                    
                    using NtProtectFn = LONG( WINAPI* )( HANDLE, PVOID*, PSIZE_T, ULONG, PULONG );
                    static NtProtectFn nt_protect = [ ]( ) -> NtProtectFn {
                        HMODULE ntdll = GetModuleHandleW( L"ntdll.dll" );
                        if ( !ntdll )
                            return nullptr;
                        return reinterpret_cast< NtProtectFn >( GetProcAddress( ntdll, "NtProtectVirtualMemory" ) );
                    }( );

                    auto try_one = [ & ]( DWORD req ) -> bool {
                        DWORD old_value = 0;
                        if ( g_memory->set_protection( base, span, req, &old_value ) )
                        {
                            if ( old_protect )
                                *old_protect = old_value;
                            return true;
                        }
                        if ( !nt_protect )
                            return false;

                        PVOID nt_base = reinterpret_cast< void* >( base );
                        SIZE_T nt_size = span;
                        ULONG nt_old = 0;
                        const LONG st = nt_protect( g_memory->process_handle( ), &nt_base, &nt_size, req, &nt_old );
                        if ( st >= 0 )
                        {
                            if ( old_protect )
                                *old_protect = static_cast< DWORD >( nt_old );
                            return true;
                        }
                        return false;
                    };

                    if ( try_one( protection ) )
                        return true;
                    if ( protection == PAGE_EXECUTE_READWRITE && try_one( PAGE_EXECUTE_WRITECOPY ) )
                        return true;
                    if ( protection == PAGE_READWRITE && try_one( PAGE_WRITECOPY ) )
                        return true;
                    return false;
                }

                bool write_protected( std::uintptr_t address, const void* data, std::size_t size )
                {
                    if ( !ok_addr( address ) || !data || !size )
                        return false;

                    DWORD old = 0;
                    const bool changed = protect_remote( address, size, PAGE_EXECUTE_READWRITE, &old );
                    const bool wrote = w_mem( address, data, size );
                    if ( changed )
                        protect_remote( address, size, old, nullptr );
                    return wrote;
                }

                bool mark_cfg( std::uintptr_t t )
                {
                    auto resolve = [ ]( ) -> FARPROC {
                        const char* mods[ ] = {
                            "kernelbase.dll", "kernel32.dll",
                            "api-ms-win-core-memory-l1-1-3.dll"
                        };
                        for ( auto* m : mods )
                        {
                            HMODULE h = GetModuleHandleA( m );
                            if ( !h )
                                h = LoadLibraryA( m );
                            if ( !h )
                                continue;
                            if ( auto p = GetProcAddress( h, "SetProcessValidCallTargets" ) )
                                return p;
                        }
                        return nullptr;
                    };

                    auto proc = resolve( );
                    if ( !proc )
                        return false;

                    struct Info
                    {
                        ULONG_PTR Offset;
                        ULONG Flags;
                    } info{ };
                    info.Offset = t & ( pg( ) - 1 );
                    info.Flags = CFG_CALL_TARGET_VALID;

                    using Fn = BOOL( WINAPI* )( HANDLE, PVOID, SIZE_T, ULONG, void* );
                    SetLastError( 0 );
                    const BOOL ok = reinterpret_cast< Fn >( proc )(
                        g_memory->process_handle( ),
                        reinterpret_cast< void* >( t & ~( static_cast< std::uintptr_t >( pg( ) ) - 1 ) ),
                        pg( ), 1, &info );
                    return ok != 0;
                }

                void append_u64( std::vector< std::uint8_t >& c, std::uint64_t v )
                {
                    const auto* b = reinterpret_cast< const std::uint8_t* >( &v );
                    c.insert( c.end( ), b, b + 8 );
                }

                void patch_rel32( std::vector< std::uint8_t >& c, std::size_t o, std::size_t t )
                {
                    const std::int32_t v = static_cast< std::int32_t >(
                        static_cast< std::ptrdiff_t >( t ) - static_cast< std::ptrdiff_t >( o + 4 ) );
                    std::memcpy( c.data( ) + o, &v, 4 );
                }

                std::vector< std::uint8_t > make_jmp_thunk( std::uintptr_t orig )
                {
                    std::vector< std::uint8_t > c;
                    c.insert( c.end( ), { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 } );
                    append_u64( c, orig );
                    return c;
                }

                
                
                
                std::vector< std::uint8_t > make_hook_thunk( std::uintptr_t state, std::uintptr_t orig )
                {
                    std::vector< std::uint8_t > c;
                    c.reserve( 384 );
                    std::vector< std::size_t > inactive;

                    auto je_inactive = [ & ] {
                        c.insert( c.end( ), { 0x0F, 0x84 } );
                        inactive.push_back( c.size( ) );
                        c.insert( c.end( ), { 0, 0, 0, 0 } );
                    };
                    auto jbe_inactive = [ & ] {
                        c.insert( c.end( ), { 0x0F, 0x86 } );
                        inactive.push_back( c.size( ) );
                        c.insert( c.end( ), { 0, 0, 0, 0 } );
                    };

                    c.insert( c.end( ), { 0x48, 0x83, 0xEC, 0x68 } );
                    c.insert( c.end( ), { 0x49, 0xBA } );
                    append_u64( c, state );
                    c.insert( c.end( ), { 0x41, 0x83, 0x3A, 0x00 } );
                    je_inactive( );
                    c.insert( c.end( ), { 0x4D, 0x85, 0xC0 } ); je_inactive( );
                    c.insert( c.end( ), { 0x4D, 0x85, 0xC9 } ); je_inactive( );

                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x42, 0x08 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x5C, 0x00 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x40 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x4A, 0x0C } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x5C, 0x48, 0x04 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x4C, 0x24, 0x44 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x52, 0x10 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x5C, 0x50, 0x08 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x54, 0x24, 0x48 } );

                    c.insert( c.end( ), { 0x0F, 0x28, 0xD8 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xDB } );
                    c.insert( c.end( ), { 0x0F, 0x28, 0xE1 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xDC } );
                    c.insert( c.end( ), { 0x0F, 0x28, 0xE2 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xDC } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x51, 0xDB } );
                    c.insert( c.end( ), { 0x0F, 0x57, 0xED } );
                    c.insert( c.end( ), { 0x0F, 0x2E, 0xDD } );
                    jbe_inactive( );

                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x21 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x69, 0x04 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xED } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xE5 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x69, 0x08 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xED } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xE5 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x51, 0xE4 } );
                    c.insert( c.end( ), { 0x0F, 0x57, 0xED } );
                    c.insert( c.end( ), { 0x0F, 0x2E, 0xE5 } );
                    jbe_inactive( );

                    c.insert( c.end( ), { 0x41, 0x8B, 0x42, 0x04 } );
                    c.insert( c.end( ), { 0xA8, 0x01 } );
                    c.insert( c.end( ), { 0x0F, 0x85 } );
                    const std::size_t wallbang_jmp = c.size( );
                    c.insert( c.end( ), { 0, 0, 0, 0 } );

                    c.insert( c.end( ), { 0x0F, 0x28, 0xEC } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5E, 0xEB } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xC5 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xCD } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x59, 0xD5 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x11, 0x01 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x11, 0x49, 0x04 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x11, 0x51, 0x08 } );
                    c.insert( c.end( ), { 0x49, 0xFF, 0x42, 0x18 } );
                    c.push_back( 0xE9 );
                    const std::size_t to_call = c.size( );
                    c.insert( c.end( ), { 0, 0, 0, 0 } );

                    const std::size_t wallbang_off = c.size( );
                    patch_rel32( c, wallbang_jmp, wallbang_off );

                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5E, 0xC3 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5E, 0xCB } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5E, 0xD3 } );

                    c.insert( c.end( ), { 0x0F, 0x28, 0xE0 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x08 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5C, 0xEC } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x50 } );

                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x40 } );

                    c.insert( c.end( ), { 0x0F, 0x28, 0xE1 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x0C } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5C, 0xEC } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x54 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x44 } );

                    c.insert( c.end( ), { 0x0F, 0x28, 0xE2 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 } );
                    c.insert( c.end( ), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x10 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x5C, 0xEC } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x58 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x58, 0xE4 } );
                    c.insert( c.end( ), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x48 } );

                    c.insert( c.end( ), { 0x4C, 0x8D, 0x44, 0x24, 0x50 } );
                    c.insert( c.end( ), { 0x4C, 0x8D, 0x4C, 0x24, 0x40 } );
                    c.insert( c.end( ), { 0x49, 0xFF, 0x42, 0x18 } );

                    const std::size_t call_off = c.size( );
                    patch_rel32( c, to_call, call_off );
                    const std::size_t inactive_off = c.size( );
                    for ( auto o : inactive )
                        patch_rel32( c, o, inactive_off );

                    c.insert( c.end( ), { 0x48, 0x8B, 0x84, 0x24, 0x90, 0x00, 0x00, 0x00 } );
                    c.insert( c.end( ), { 0x48, 0x89, 0x44, 0x24, 0x20 } );
                    c.insert( c.end( ), { 0x48, 0xB8 } );
                    append_u64( c, orig );
                    c.insert( c.end( ), { 0xFF, 0xD0 } );
                    c.insert( c.end( ), { 0x48, 0x83, 0xC4, 0x68 } );
                    c.push_back( 0xC3 );
                    return c;
                }

                bool region_is_padding( std::uintptr_t a, std::size_t n )
                {
                    std::vector< std::uint8_t > buf( n );
                    if ( !g_memory->read_buffer( a, buf.data( ), buf.size( ) ) )
                        return false;

                    for ( auto b : buf )
                    {
                        if ( b != 0xCC && b != 0x00 && b != 0x90 )
                            return false;
                    }
                    return true;
                }

                bool read_val( std::uintptr_t a, void* d, std::size_t s )
                {
                    return g_memory->read_buffer( a, d, s );
                }

                
                
                std::uintptr_t module_base( const wchar_t* name )
                {
                    HMODULE h = GetModuleHandleW( name );
                    if ( !h )
                        h = LoadLibraryW( name );
                    return reinterpret_cast< std::uintptr_t >( h );
                }

                std::uintptr_t find_cave_in_module( std::uintptr_t module_base_addr, std::size_t need,
                                                   std::uintptr_t min_offset, std::uintptr_t ignore )
                {
                    if ( !ok_addr( module_base_addr ) || !need )
                        return 0;

                    IMAGE_DOS_HEADER dos{ };
                    if ( !read_val( module_base_addr, &dos, sizeof( dos ) ) ||
                         dos.e_magic != IMAGE_DOS_SIGNATURE )
                        return 0;

                    IMAGE_NT_HEADERS64 nt{ };
                    const std::uintptr_t nt_addr =
                        module_base_addr + static_cast< std::uintptr_t >( dos.e_lfanew );
                    if ( !read_val( nt_addr, &nt, sizeof( nt ) ) ||
                         nt.Signature != IMAGE_NT_SIGNATURE )
                        return 0;

                    const std::uintptr_t section_base =
                        nt_addr + offsetof( IMAGE_NT_HEADERS64, OptionalHeader ) +
                        nt.FileHeader.SizeOfOptionalHeader;

                    for ( WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i )
                    {
                        IMAGE_SECTION_HEADER section{ };
                        if ( !read_val( section_base +
                                            static_cast< std::uintptr_t >( i ) * sizeof( section ),
                                        &section, sizeof( section ) ) )
                            break;

                        if ( ( section.Characteristics & IMAGE_SCN_MEM_EXECUTE ) == 0 )
                            continue;

                        const std::uintptr_t section_off = section.VirtualAddress;
                        std::size_t section_size = section.Misc.VirtualSize
                            ? section.Misc.VirtualSize
                            : section.SizeOfRawData;
                        if ( !section_off || section_size < need )
                            continue;

                        std::uintptr_t scan_off = section_off;
                        if ( scan_off < min_offset )
                            scan_off = min_offset;
                        if ( scan_off >= section_off + section_size )
                            continue;

                        const std::uintptr_t scan_start = module_base_addr + scan_off;
                        const std::size_t scan_size = static_cast< std::size_t >(
                            section_off + section_size - scan_off );

                        std::vector< std::uint8_t > buf( scan_size );
                        if ( !read_val( scan_start, buf.data( ), buf.size( ) ) )
                            continue;

                        std::size_t run_start = 0;
                        std::size_t run_len = 0;
                        for ( std::size_t j = 0; j < buf.size( ); ++j )
                        {
                            const std::uint8_t b = buf[ j ];
                            if ( b != 0x00 && b != 0xCC && b != 0x90 )
                            {
                                run_len = 0;
                                run_start = j + 1;
                                continue;
                            }
                            ++run_len;
                            if ( run_len < need )
                                continue;

                            std::uintptr_t cand = scan_start + run_start;
                            const std::uintptr_t aligned =
                                ( cand + 0x0F ) & ~static_cast< std::uintptr_t >( 0x0F );
                            const std::size_t loss = static_cast< std::size_t >( aligned - cand );
                            if ( run_len < need + loss )
                                continue;
                            if ( ignore && aligned == ignore )
                                continue;
                            if ( g_hook.thunk && aligned == g_hook.thunk )
                                continue;
                            return aligned;
                        }
                    }
                    return 0;
                }

                std::uintptr_t find_exec_cave( std::size_t need, std::uintptr_t,
                                               std::uintptr_t ignore = 0 )
                {
                    static const wchar_t* k_pref[ ] = {
                        L"winsta.dll", L"win32u.dll", L"uxtheme.dll",
                        L"dwmapi.dll", L"msctf.dll", L"TextInputFramework.dll",
                        L"CoreMessaging.dll", L"user32.dll",
                    };

                    for ( std::size_t mi = 0; mi < sizeof( k_pref ) / sizeof( k_pref[ 0 ] ); ++mi )
                    {
                        const wchar_t* name = k_pref[ mi ];
                        const std::uintptr_t mod = module_base( name );
                        if ( !mod )
                            continue;
                        const std::uintptr_t min_off = ( mi == 0 ) ? 0x2000u : 0x1000u;
                        const std::uintptr_t cave =
                            find_cave_in_module( mod, need, min_off, ignore );
                        if ( !cave )
                            continue;
                        return cave;
                    }

                    MEMORY_BASIC_INFORMATION mbi{ };
                    std::uintptr_t addr = 0;
                    std::uintptr_t fallback_rwx = 0;

                    const HANDLE handle = g_memory->process_handle( );
                    while ( handle && ::VirtualQueryEx( handle,
                        reinterpret_cast< void* >( addr ), &mbi, sizeof( mbi ) ) )
                    {
                        const auto base = reinterpret_cast< std::uintptr_t >( mbi.BaseAddress );
                        const auto size = static_cast< std::size_t >( mbi.RegionSize );
                        addr = base + size;
                        if ( addr < base )
                            break;

                        if ( mbi.State != MEM_COMMIT )
                            continue;
                        if ( mbi.Protect & ( PAGE_GUARD | PAGE_NOACCESS ) )
                            continue;
                        if ( !is_executable_protect( mbi.Protect ) )
                            continue;
                        if ( size < need )
                            continue;

                        if ( g_hook.thunk && base <= g_hook.thunk && g_hook.thunk < addr )
                            continue;

                        for ( std::size_t off = 0; off + need <= size; off += 0x10 )
                        {
                            const std::uintptr_t cand = base + off;
                            if ( ignore && cand == ignore )
                                continue;
                            if ( region_is_padding( cand, need ) )
                                return cand;
                        }

                        if ( !fallback_rwx && mbi.Type == MEM_PRIVATE &&
                             ( mbi.Protect & 0xFF ) == PAGE_EXECUTE_READWRITE &&
                             size >= need + 0x40 )
                        {
                            const std::uintptr_t cand = base + size - need;
                            if ( !ignore || cand != ignore )
                                fallback_rwx = cand;
                        }
                    }

                    return fallback_rwx;
                }

                std::uintptr_t alloc_exec_page( )
                {
                    const std::uintptr_t p = g_memory->allocate( pg( ), PAGE_EXECUTE_READWRITE );
                    if ( !p )
                        return 0;

                    const DWORD prot = query_protect( p );
                    if ( !is_executable_protect( prot ) )
                    {
                        g_memory->release( p );
                        return 0;
                    }
                    return p;
                }

                void report_inject( bool ok, std::uintptr_t orig = 0, std::uintptr_t stub = 0,
                                    const char* detail = nullptr )
                {
                    const std::uintptr_t base = g_memory->image_base;
                    const std::uintptr_t slot = base ? ( base + desc_rva_z + bound_fn_offset ) : 0;

                    if ( ok )
                    {
                        console::print( console::print_type_t::success,
                                        "[raycast] HOOK INSTALLED (handler=0x%llx stub=0x%llx state=0x%llx slot=0x%llx)\n",
                                        static_cast< unsigned long long >( orig ),
                                        static_cast< unsigned long long >( stub ),
                                        static_cast< unsigned long long >( g_hook.state ),
                                        static_cast< unsigned long long >( slot ) );
                    }
                    else
                    {
                        console::print( console::print_type_t::warning,
                                        "[raycast] install failed: %s (handler=0x%llx stub=0x%llx slot=0x%llx)\n",
                                        detail ? detail : "unknown",
                                        static_cast< unsigned long long >( orig ),
                                        static_cast< unsigned long long >( stub ),
                                        static_cast< unsigned long long >( slot ) );
                    }
                }
            }  

            bool Ready( ) { return g_hook.installed; }
            bool Aiming( ) { return g_hook.active; }
            bool WallbangMode( ) { return g_wallbang; }
            std::uintptr_t OriginalHandler( ) { return g_hook.originalFunction; }

            bool Install( )
            {
                if ( g_hook.installed )
                    return true;

                const std::uintptr_t base = g_memory->image_base;
                if ( !base )
                    return false;

                const auto now = std::chrono::steady_clock::now( );
                if ( g_lastFail.time_since_epoch( ).count( ) != 0 &&
                     now - g_lastFail < std::chrono::milliseconds( 1500 ) )
                    return false;

                const std::uintptr_t slot = base + desc_rva_z + bound_fn_offset;
                const std::uintptr_t fn = g_memory->simple_read< std::uintptr_t >( slot );

                console::print( console::print_type_t::info,
                                "[raycast] install: base=0x%llx slot=0x%llx handler=0x%llx expected=0x%llx abi=%d\n",
                                static_cast< unsigned long long >( base ),
                                static_cast< unsigned long long >( slot ),
                                static_cast< unsigned long long >( fn ),
                                static_cast< unsigned long long >( base + Offsets::WorldRoot::RaycastBoundFnRva ),
                                k_abi );

                if ( !ok_addr( fn ) )
                {
                    g_lastFail = now;
                    report_inject( false, 0, 0, "bad handler" );
                    return false;
                }

                if ( !g_hook.state )
                    g_hook.state = g_memory->allocate( pg( ), PAGE_READWRITE );
                if ( !g_hook.state )
                {
                    g_lastFail = now;
                    report_inject( false, 0, 0, "state alloc" );
                    return false;
                }

                constexpr bool k_jmp_only = false;

                auto thunk = k_jmp_only
                    ? make_jmp_thunk( fn )
                    : make_hook_thunk( g_hook.state, fn );

                if ( thunk.size( ) > k_stub_bytes )
                {
                    g_lastFail = now;
                    report_inject( false, 0, 0, "stub too large" );
                    return false;
                }

                console::print( console::print_type_t::info, "[raycast] thunk=%zu bytes\n", thunk.size( ) );

                bool owned = false;
                std::uintptr_t stub = 0;
                std::uintptr_t ignore_cave = 0;

                
                
                for ( int attempt = 0; attempt < 8 && !stub; ++attempt )
                {
                    std::uintptr_t cand = find_exec_cave( k_stub_bytes, base, ignore_cave );
                    if ( !cand )
                        break;

                    SetLastError( 0 );
                    DWORD old_prot = 0;
                    const bool prot_ok =
                        protect_remote( cand, thunk.size( ), PAGE_EXECUTE_READWRITE, &old_prot );

                    SetLastError( 0 );
                    if ( !write_protected( cand, thunk.data( ), thunk.size( ) ) )
                    {
                        if ( prot_ok )
                            protect_remote( cand, thunk.size( ), old_prot, nullptr );
                        ignore_cave = cand;
                        continue;
                    }

                    stub = cand;
                    owned = false;
                }

                if ( !stub )
                {
                    stub = alloc_exec_page( );
                    owned = stub != 0;
                    if ( stub )
                    {
                        SetLastError( 0 );
                        if ( !write_protected( stub, thunk.data( ), thunk.size( ) ) )
                        {
                            g_memory->release( stub );
                            stub = 0;
                            owned = false;
                        }
                    }
                }

                if ( !stub )
                {
                    g_lastFail = now;
                    report_inject( false, 0, 0, "no host" );
                    return false;
                }

                console::print( console::print_type_t::info,
                                "[raycast] stub=0x%llx host=%s\n",
                                static_cast< unsigned long long >( stub ), owned ? "alloc" : "cave" );

                RaycastState empty{ };
                SetLastError( 0 );
                if ( !w_mem( g_hook.state, &empty, sizeof( empty ) ) )
                {
                    g_lastFail = now;
                    if ( owned )
                        g_memory->release( stub );
                    report_inject( false, 0, 0, "state write" );
                    return false;
                }

                ::FlushInstructionCache( g_memory->process_handle( ),
                    reinterpret_cast< void* >( stub ), thunk.size( ) );
                mark_cfg( stub );

                const DWORD prot = query_protect( stub );
                if ( !is_executable_protect( prot ) )
                {
                    g_lastFail = now;
                    if ( owned )
                        g_memory->release( stub );
                    report_inject( false, 0, 0, "stub not executable" );
                    return false;
                }

                protect_remote( slot, 8, PAGE_READWRITE, nullptr );
                if ( !write_protected( slot, &stub, sizeof( stub ) ) ||
                     g_memory->simple_read< std::uintptr_t >( slot ) != stub )
                {
                    g_lastFail = now;
                    if ( owned )
                        g_memory->release( stub );
                    report_inject( false, 0, 0, "slot write" );
                    return false;
                }

                g_hook.module_base = base;
                g_hook.originalFunction = fn;
                g_hook.thunk = stub;
                g_hook.thunk_owned = owned;
                g_hook.installed = true;
                g_hook.active = false;
                report_inject( true, fn, stub );
                return true;
            }

            void Remove( )
            {
                if ( g_hook.installed && ok_addr( g_hook.originalFunction ) && g_hook.module_base )
                {
                    const std::uintptr_t slot =
                        g_hook.module_base + desc_rva_z + bound_fn_offset;
                    write_protected( slot, &g_hook.originalFunction,
                                     sizeof( g_hook.originalFunction ) );
                }

                if ( g_hook.thunk && !g_hook.thunk_owned )
                {
                    std::vector< std::uint8_t > pad( k_stub_bytes, 0xCC );
                    write_protected( g_hook.thunk, pad.data( ), pad.size( ) );
                }

                if ( g_hook.thunk && g_hook.thunk_owned )
                    g_memory->release( g_hook.thunk );
                if ( g_hook.state )
                    g_memory->release( g_hook.state );
                g_hook = { };
                g_wallbang = false;
            }

            void Ensure( bool want )
            {
                const std::uintptr_t base = g_memory->image_base;
                static std::uintptr_t s_last_base = 0;

                if ( g_hook.installed && base && s_last_base && base != s_last_base )
                {
                    Remove( );
                    console::print( console::print_type_t::info,
                                    "[raycast] module changed, reinstalling the hook\n" );
                }
                if ( base )
                    s_last_base = base;

                if ( want )
                {
                    if ( !base )
                        return;
                    if ( !g_hook.installed )
                        Install( );
                }
                else if ( g_hook.installed )
                {
                    Remove( );
                    console::print( console::print_type_t::info, "[raycast] hook removed\n" );
                }
            }

            void SetActive( bool on, const Vector3& world_target, bool wallbang )
            {
                if ( !on )
                {
                    if ( g_hook.active && g_hook.state )
                    {
                        std::uint32_t v = 0;
                        w_mem( g_hook.state, &v, sizeof( v ) );
                        g_hook.active = false;
                    }
                    g_wallbang = false;
                    return;
                }

                if ( !g_hook.installed )
                    return;

                const float pos[ 3 ] = { world_target.x, world_target.y, world_target.z };
                const std::uint32_t flags = wallbang ? 1u : 0u;
                const float scale = 1.15f;
                const std::uint32_t one = 1;

                w_mem( g_hook.state + offsetof( RaycastState, reserved ), &flags, sizeof( flags ) );
                w_mem( g_hook.state + offsetof( RaycastState, target_x ), pos, sizeof( pos ) );
                w_mem( g_hook.state + offsetof( RaycastState, scale ), &scale, sizeof( scale ) );
                w_mem( g_hook.state + offsetof( RaycastState, active ), &one, sizeof( one ) );
                g_hook.active = true;
                g_wallbang = wallbang;
            }

        }  
    }  
}  




namespace raycast_silent
{
    namespace
    {
        bool g_safety_disabled = false;
        char g_last_failure[ 128 ]{ };
    }

    bool install( )
    {
        if ( g_safety_disabled )
            return false;

        Cheat::Features::RaycastSilent::Ensure( true );
        const bool installed = Cheat::Features::RaycastSilent::Ready( );

        if ( installed )
            g_last_failure[ 0 ] = '\0';
        else
            std::snprintf( g_last_failure, sizeof( g_last_failure ),
                           "%s", "hook installation failed (see console for details)" );

        return installed;
    }

    void remove( )
    {
        Cheat::Features::RaycastSilent::Ensure( false );
    }

    void set_active( bool on, const math::vector3& world_target, bool wallbang )
    {
        Cheat::Features::RaycastSilent::SetActive( on, world_target, wallbang );
    }

    void set_origin( const math::vector3& camera_position )
    {
        ( void )camera_position; 
    }

    bool ready( ) { return Cheat::Features::RaycastSilent::Ready( ); }
    bool aiming( ) { return Cheat::Features::RaycastSilent::Aiming( ); }
    bool wallbang_mode( ) { return Cheat::Features::RaycastSilent::WallbangMode( ); }
    std::uintptr_t original_handler( ) { return Cheat::Features::RaycastSilent::OriginalHandler( ); }
    bool available( ) { return !g_safety_disabled; }
    bool safety_disabled( ) { return g_safety_disabled; }

    status_t status( )
    {
        status_t result{ };
        result.installed = ready( );
        result.active = aiming( );
        result.handler = original_handler( );
        result.mode = static_cast< std::uint32_t >( 0 );
        std::snprintf( result.failure, sizeof( result.failure ), "%s", g_last_failure );
        if ( !result.installed && result.failure[ 0 ] == '\0' )
            std::snprintf( result.failure, sizeof( result.failure ), "%s",
                           "hook installation failed (see console for details)" );

        const std::uintptr_t state = Cheat::Features::RaycastSilent::g_hook.state;
        if ( state )
        {
            const std::uint64_t calls = g_memory->simple_read< std::uint64_t >(
                state + offsetof( Cheat::Features::RaycastSilent::RaycastState, calls ) );
            result.calls = calls;
            result.redirects = calls;
            result.stub = Cheat::Features::RaycastSilent::g_hook.thunk;
        }
        return result;
    }

    void set_safety_disabled( const char* reason )
    {
        g_safety_disabled = true;
        std::snprintf( g_last_failure, sizeof( g_last_failure ), "%s", reason ? reason : "unknown" );
        console::print( console::print_type_t::warning,
                        "[raycast] locked out: %s (toggle Raycast mode off and on to retry)\n", g_last_failure );
    }

    void reset_safety( )
    {
        g_safety_disabled = false;
        g_last_failure[ 0 ] = '\0';
    }
}  

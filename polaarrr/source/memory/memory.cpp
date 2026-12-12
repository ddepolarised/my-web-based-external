#include "memory.hpp"

#include <TlHelp32.h>

#include <utilities/console/console.hpp>

std::int32_t memory_t::get_process_id_by_name( std::string_view name )
{
    auto snap = CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, NULL );
    if ( snap == INVALID_HANDLE_VALUE )
        return 0;

    PROCESSENTRY32 process_entry{ };
    process_entry.dwSize = sizeof( PROCESSENTRY32 );

    if ( !Process32First( snap, &process_entry ) )
    {
        CloseHandle( snap );
        return 0;
    }

    do
    {
        if ( name == process_entry.szExeFile )
        {
            CloseHandle( snap );
            return static_cast< std::int32_t >( process_entry.th32ProcessID );
        }
    } while ( Process32Next( snap, &process_entry ) );

    CloseHandle( snap );
    return 0;
}

std::uint64_t memory_t::get_base_address( std::int32_t process_id )
{
    auto snap = CreateToolhelp32Snapshot( TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, static_cast< DWORD >( process_id ) );

    if ( snap == INVALID_HANDLE_VALUE )
        return 0;

    MODULEENTRY32 module_entry{ };
    module_entry.dwSize = sizeof( MODULEENTRY32 );

    if ( !Module32First( snap, &module_entry ) )
    {
        CloseHandle( snap );
        return 0;
    }

    const auto base_address = reinterpret_cast< std::uint64_t >( module_entry.modBaseAddr );

    CloseHandle( snap );
    return base_address;
}

memory_t::memory_t( )
{
    nt_read_virtual_memory_fn =
        reinterpret_cast< nt_read_virtual_memory_t >( GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "NtReadVirtualMemory" ) );
    nt_write_virtual_memory_fn =
        reinterpret_cast< nt_write_virtual_memory_t >( GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "NtWriteVirtualMemory" ) );
    nt_allocate_virtual_memory_fn =
        reinterpret_cast< nt_allocate_virtual_memory_t >( GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "NtAllocateVirtualMemory" ) );
    nt_free_virtual_memory_fn =
        reinterpret_cast< nt_free_virtual_memory_t >( GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "NtFreeVirtualMemory" ) );

    GetSystemInfo( &info );

    if ( !nt_read_virtual_memory_fn || !nt_write_virtual_memory_fn )
        console::print( console::print_type_t::error, "failed to resolve NtRead/NtWriteVirtualMemory\n" );
}

memory_t::~memory_t( )
{
    detach( );
}

void memory_t::detach( )
{
    if ( handle && handle != INVALID_HANDLE_VALUE )
    {
        CloseHandle( handle );
        handle = INVALID_HANDLE_VALUE;
    }

    attached = false;
    process_id = 0;
    image_base = 0;
}

bool memory_t::is_attached( ) const
{
    return attached;
}

bool memory_t::is_process_alive( ) const
{
    if ( !attached || !handle || handle == INVALID_HANDLE_VALUE || !process_id )
        return false;

    DWORD exit_code = 0;
    if ( !GetExitCodeProcess( handle, &exit_code ) )
        return false;

    return exit_code == STILL_ACTIVE;
}

bool memory_t::attach( const std::string& name )
{
    
    detach( );

    auto pid = get_process_id_by_name( name );
    if ( !pid )
    {
        last_error = ERROR_NOT_FOUND;
        return false;
    }

    
    handle = OpenProcess( PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid );

    if ( !handle || handle == INVALID_HANDLE_VALUE )
    {
        last_error = GetLastError( );
        handle = OpenProcess( PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid );

        if ( !handle || handle == INVALID_HANDLE_VALUE )
        {
            last_error = GetLastError( );
            handle = INVALID_HANDLE_VALUE;
            process_id = 0;
            return false;
        }
    }

    process_id = pid;
    image_base = get_base_address( pid );
    attached = image_base != 0;

    if ( !attached )
    {
        last_error = GetLastError( );
        detach( );
        return false;
    }

    return true;
}

bool memory_t::read_buffer( const std::uint64_t& address, void* buffer, std::size_t size ) const
{
    if ( !attached || !handle || !buffer || !size || !nt_read_virtual_memory_fn )
        return false;

    SIZE_T bytes_read{ };

    const auto status =
        nt_read_virtual_memory_fn( handle, reinterpret_cast< void* >( static_cast< std::uintptr_t >( address ) ), buffer, size, &bytes_read );

    ++read_count;

    if ( status < 0 || bytes_read != size )
    {
        ++read_failures;
        return false;
    }

    return true;
}

bool memory_t::write_buffer( const std::uint64_t& address, void* buffer, std::size_t size ) const
{
    if ( !attached || !handle || !buffer || !size || !nt_write_virtual_memory_fn )
        return false;

    SIZE_T bytes_written{ };

    const auto status =
        nt_write_virtual_memory_fn( handle, reinterpret_cast< void* >( static_cast< std::uintptr_t >( address ) ), buffer, size, &bytes_written );

    ++write_count;

    if ( status < 0 || bytes_written != size )
    {
        ++write_failures;
        return false;
    }

    return true;
}

bool memory_t::isv( const std::uint64_t& address ) const
{
    if ( !address )
        return false;

    const auto minimum = reinterpret_cast< std::uint64_t >( info.lpMinimumApplicationAddress );
    const auto maximum = reinterpret_cast< std::uint64_t >( info.lpMaximumApplicationAddress );

    return address >= minimum && address <= maximum;
}

std::uint64_t memory_t::allocate( std::size_t size, DWORD protection ) const
{
    if ( handle == INVALID_HANDLE_VALUE || !size )
    {
        console::print( console::print_type_t::warning,
                        "[memory] allocate rejected: handle=0x%llx size=%zu\n",
                        static_cast< unsigned long long >( reinterpret_cast< std::uintptr_t >( handle ) ), size );
        return 0;
    }

    
    
    if ( nt_allocate_virtual_memory_fn )
    {
        void* base = nullptr;
        SIZE_T region_size = size;
        const NTSTATUS status = nt_allocate_virtual_memory_fn( handle, &base, 0, &region_size,
                                                              MEM_COMMIT | MEM_RESERVE, protection );
        if ( status >= 0 && base )
            return reinterpret_cast< std::uint64_t >( base );

        console::print( console::print_type_t::info,
                        "[memory] NtAllocateVirtualMemory failed: status=0x%x size=%zu\n",
                        static_cast< unsigned int >( status ), size );
    }

    const auto address = reinterpret_cast< std::uint64_t >(
        ::VirtualAllocEx( handle, nullptr, size, MEM_COMMIT | MEM_RESERVE, protection ) );

    if ( !address )
    {
        last_error = GetLastError( );
        console::print( console::print_type_t::warning,
                        "[memory] VirtualAllocEx failed: error=%lu size=%zu prot=0x%x\n",
                        last_error, size, static_cast< unsigned int >( protection ) );
    }

    return address;
}

bool memory_t::release( std::uint64_t address ) const
{
    if ( handle == INVALID_HANDLE_VALUE || !address )
        return false;

    if ( nt_free_virtual_memory_fn )
    {
        void* base = reinterpret_cast< void* >( address );
        SIZE_T region_size = 0;
        const NTSTATUS status = nt_free_virtual_memory_fn( handle, &base, &region_size, MEM_RELEASE );
        if ( status >= 0 )
            return true;
    }

    return ::VirtualFreeEx( handle, reinterpret_cast< void* >( address ), 0, MEM_RELEASE ) != FALSE;
}

bool memory_t::set_protection( std::uint64_t address, std::size_t size, DWORD protection, DWORD* old_protection ) const
{
    if ( handle == INVALID_HANDLE_VALUE || !address || !size )
        return false;

    DWORD old = 0;
    const BOOL result = ::VirtualProtectEx( handle, reinterpret_cast< void* >( address ), size, protection,
                                            old_protection ? old_protection : &old );
    return result != FALSE;
}

DWORD memory_t::query_protection( std::uint64_t address ) const
{
    if ( handle == INVALID_HANDLE_VALUE || !address )
        return 0;

    MEMORY_BASIC_INFORMATION information{ };
    if ( !::VirtualQueryEx( handle, reinterpret_cast< void* >( address ), &information, sizeof( information ) ) )
        return 0;

    return information.Protect;
}

struct sso_string_t
{
    union
    {
        char buffer[ 16 ];
        std::uint64_t ptr;
    } string;

    std::size_t length;
    std::size_t capacity;
};

std::string memory_t::read_string( const std::uint64_t& address )
{
    if ( !isv( address ) )
        return "unknown";

    const auto sso = simple_read< sso_string_t >( address );
    if ( sso.length <= 0 || sso.length > 256 )
        return "unknown";

    if ( sso.length >= sizeof( sso.string.buffer ) )
    {
        if ( !isv( sso.string.ptr ) )
            return "unknown";

        std::string buffer;
        buffer.resize( sso.length );

        if ( !read_buffer( sso.string.ptr, buffer.data( ), buffer.size( ) ) )
        {
            return "unknown";
        }
        return buffer;
    }
    return std::string( sso.string.buffer, sso.length );
}



std::string memory_t::read_cstring( const std::uint64_t& address )
{
    if ( !isv( address ) )
        return "unknown";

    std::string buffer;
    buffer.reserve( 64 );

    for ( std::size_t i = 0; i < 64; i++ )
    {
        char c = 0;
        if ( !read_buffer( address + i, &c, sizeof( c ) ) )
            return buffer.empty( ) ? "unknown" : buffer;

        if ( !c )
            break;

        buffer.push_back( c );
    }

    return buffer.empty( ) ? "unknown" : buffer;
}

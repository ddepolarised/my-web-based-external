#pragma once
#include <Windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

typedef NTSTATUS( __stdcall* nt_read_virtual_memory_t )( HANDLE, void*, void*, std::size_t, std::size_t* );
typedef NTSTATUS( __stdcall* nt_write_virtual_memory_t )( HANDLE, void*, void*, std::size_t, std::size_t* );
typedef NTSTATUS( __stdcall* nt_allocate_virtual_memory_t )( HANDLE, void**, ULONG_PTR, PSIZE_T, ULONG, ULONG );
typedef NTSTATUS( __stdcall* nt_free_virtual_memory_t )( HANDLE, void*, PSIZE_T, ULONG );

class memory_t
{
   private:
    bool attached = false;
    HANDLE handle = INVALID_HANDLE_VALUE;
    SYSTEM_INFO info;
    nt_read_virtual_memory_t nt_read_virtual_memory_fn = nullptr;
    nt_write_virtual_memory_t nt_write_virtual_memory_fn = nullptr;
    nt_allocate_virtual_memory_t nt_allocate_virtual_memory_fn = nullptr;
    nt_free_virtual_memory_t nt_free_virtual_memory_fn = nullptr;

    std::int32_t get_process_id_by_name( std::string_view name );
    std::uint64_t get_base_address( std::int32_t process_id );

   public:
    memory_t( );
    ~memory_t( );

    std::uint64_t image_base = 0;
    std::int32_t process_id = 0;

    
    mutable std::uint64_t read_count = 0;
    mutable std::uint64_t read_failures = 0;
    mutable std::uint64_t write_count = 0;
    mutable std::uint64_t write_failures = 0;
    mutable DWORD last_error = 0;

    bool attach( const std::string& name );
    void detach( );
    bool is_attached( ) const;
    bool is_process_alive( ) const;
    bool read_buffer( const std::uint64_t& address, void* buffer, std::size_t size ) const;
    bool write_buffer( const std::uint64_t& address, void* buffer, std::size_t size ) const;

    template< typename T >
    T simple_read( const std::uint64_t& address )
    {
        T buffer{ };
        read_buffer( address, reinterpret_cast< void* >( &buffer ), sizeof( T ) );
        return buffer;
    }

    template< typename T >
    bool simple_write( const std::uint64_t& address, T buffer )
    {
        return write_buffer( address, reinterpret_cast< void* >( &buffer ), sizeof( T ) );
    }

    bool isv( const std::uint64_t& address ) const;

    
    HANDLE process_handle( ) const { return handle; }
    std::uint64_t allocate( std::size_t size, DWORD protection ) const;
    bool release( std::uint64_t address ) const;
    bool set_protection( std::uint64_t address, std::size_t size, DWORD protection, DWORD* old_protection = nullptr ) const;
    DWORD query_protection( std::uint64_t address ) const;

    std::string read_string( const std::uint64_t& address );
    std::string read_cstring( const std::uint64_t& address );
};

inline std::unique_ptr< memory_t > g_memory = std::make_unique< memory_t >( );

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct task_t
{
    std::atomic< bool > run = true;

    struct thread
    {
        std::thread worker;

        thread( std::function< void( ) > func ) : worker( func )
        {
        }

        thread( thread&& other ) noexcept : worker( std::move( other.worker ) )
        {
        }

        thread& operator=( thread&& other ) noexcept
        {
            if ( worker.joinable( ) )
                worker.join( );
            worker = std::move( other.worker );
            return *this;
        }

        thread( const thread& ) = delete;
        thread& operator=( const thread& ) = delete;

        ~thread( )
        {
            if ( worker.joinable( ) )
                worker.join( );
        }
    };

    std::vector< thread > workers;

    void create( std::function< void( ) > func )
    {
        workers.emplace_back( thread( func ) );
    }
};

inline std::unique_ptr< task_t > task = std::make_unique< task_t >( );
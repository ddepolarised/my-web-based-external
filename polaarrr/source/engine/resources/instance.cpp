#include "../engine.hpp"

#include <utilities/console/console.hpp>

namespace
{
    
    
    bool looks_like_text( const std::string& value )
    {
        if ( value.empty( ) || value == "unknown" )
            return false;

        for ( const char c : value )
        {
            if ( c < 0x20 || c > 0x7E )
                return false;
        }

        return true;
    }

    struct children_vector_t
    {
        std::uint64_t first = 0;
        std::uint64_t last = 0;
        std::uint64_t end = 0;
    };

    
    
    
    std::vector< engine::instance_t > read_children( const children_vector_t& vector )
    {
        std::vector< engine::instance_t > children;

        if ( !g_memory->isv( vector.first ) || !g_memory->isv( vector.last ) )
            return children;

        if ( vector.last < vector.first )
            return children;

        const auto count = engine::get_count< structs::shared_ptr_slot_t >( vector.first, vector.last );

        
        
        if ( count == 0 || count > 0x1000 )
            return children;

        std::vector< structs::shared_ptr_slot_t > slots( count );
        if ( !g_memory->read_buffer( vector.first, slots.data( ), slots.size( ) * sizeof( structs::shared_ptr_slot_t ) ) )
            return children;

        children.reserve( count );

        for ( std::size_t i = 0; i < count; i++ )
        {
            const auto& cur_slot = slots[ i ];

            if ( !g_memory->isv( cur_slot.object ) )
                break;

            
            
            const auto class_descriptor = g_memory->simple_read< std::uint64_t >( cur_slot.object + Offsets::Instance::ClassDescriptor );
            if ( !g_memory->isv( class_descriptor ) )
                break;

            children.emplace_back( engine::instance_t( cur_slot.object ) );
        }

        return children;
    }
}  

std::vector< engine::instance_t > engine::instance_t::get_children( ) const
{
    if ( !g_memory->isv( object.name_container ) )
        return { };

    const std::uint64_t container = object.children_container;

    if ( !g_memory->isv( container ) )
        return { };

    
    
    const auto pointed_vector = g_memory->simple_read< children_vector_t >( container );

    
    
    children_vector_t inline_vector{};
    inline_vector.first = container;
    inline_vector.last = g_memory->simple_read< std::uint64_t >( address + 0x78 );
    inline_vector.end = g_memory->simple_read< std::uint64_t >( address + 0x80 );

    auto children = read_children( pointed_vector );

    if ( children.empty( ) )
    {
        children = read_children( inline_vector );
    }

    return children;
}

std::string engine::instance_t::get_name( ) const
{
    if ( !g_memory->isv( object.name_container ) )
        return "unknown";

    
    auto name = g_memory->read_string( object.name_container + Offsets::Instance::Name );
    if ( looks_like_text( name ) )
        return name;

    
    const auto name_pointer = g_memory->simple_read< std::uint64_t >( object.name_container + Offsets::Instance::Name );
    if ( g_memory->isv( name_pointer ) )
    {
        name = g_memory->read_cstring( name_pointer );
        if ( looks_like_text( name ) )
            return name;
    }

    return "unknown";
}

std::string engine::instance_t::get_class_name( ) const
{
    if ( !g_memory->isv( object.class_descriptor ) )
        return "unknown";

    const auto field = object.class_descriptor + Offsets::Instance::ClassName;

    
    
    const auto name_object = g_memory->simple_read< std::uint64_t >( field );
    if ( g_memory->isv( name_object ) )
    {
        auto name = g_memory->read_string( name_object );
        if ( looks_like_text( name ) )
            return name;

        
        
        name = g_memory->read_cstring( name_object );
        if ( looks_like_text( name ) )
            return name;
    }

    
    auto name = g_memory->read_string( field );
    if ( looks_like_text( name ) )
        return name;

    name = g_memory->read_cstring( field );
    if ( looks_like_text( name ) )
        return name;

    return "unknown";
}

engine::instance_t engine::instance_t::find_first_child( std::string_view name ) const
{
    for ( const auto& child : get_children( ) )
    {
        if ( child.get_name( ) == name )
        {
            return child;
        }
    }

    return instance_t( );
}

engine::instance_t engine::instance_t::find_first_child_of_class( std::string_view name ) const
{
    for ( const auto& child : get_children( ) )
    {
        if ( child.get_class_name( ) == name )
        {
            return child;
        }
    }

    return instance_t( );
}

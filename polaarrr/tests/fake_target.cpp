



#include <Windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#pragma pack(push, 8)
struct Slot
{
    std::uint64_t object;
    std::uint64_t ref;
};

struct VectorBlock
{
    std::uint64_t first;
    std::uint64_t last;
    std::uint64_t end;
};



struct InstanceBase
{
    std::uint8_t pad_0[ 0x18 ];
    std::uint64_t class_descriptor;
    std::uint8_t pad_1[ 0x60 - 0x20 ];
    std::uint64_t parent;
    std::uint64_t name_container;
    std::uint64_t children_container;
    std::uint64_t children_last;
    std::uint64_t children_end;
    std::uint8_t pad_2[ 0x300 - 0x88 ];
};

struct PrimitiveBase
{
    std::uint8_t pad_0[ 0xb0 ];
    float rot[ 3 ][ 3 ];  
    float pos[ 3 ];       
    std::uint8_t pad_1[ 0x1c4 - 0xe0 ];
    float size[ 3 ];      
};
#pragma pack(pop)

static_assert( sizeof( InstanceBase ) == 0x300, "instance layout mismatch" );
static_assert( sizeof( PrimitiveBase ) == 0x1d0, "primitive layout mismatch" );


static std::vector< std::string* >* g_strings = new std::vector< std::string* >( );
static std::vector< InstanceBase* >* g_instances = new std::vector< InstanceBase* >( );
static std::vector< std::uint8_t* >* g_classes = new std::vector< std::uint8_t* >( );
static std::vector< Slot* >* g_slots = new std::vector< Slot* >( );
static std::vector< VectorBlock* >* g_vectors = new std::vector< VectorBlock* >( );
static std::vector< PrimitiveBase* >* g_primitives = new std::vector< PrimitiveBase* >( );

static std::uint64_t make_class( const char* name )
{
    auto* descriptor = new std::uint8_t[ 0x20 ]();
    auto* text = new std::string( name );
    std::memcpy( descriptor + 0x8, text, sizeof( std::string ) );

    g_classes->push_back( descriptor );
    g_strings->push_back( text );

    return reinterpret_cast< std::uint64_t >( descriptor );
}

static std::uint64_t make_instance( const char* name, std::uint64_t class_descriptor )
{
    auto* instance = new InstanceBase();
    std::memset( instance, 0, sizeof( InstanceBase ) );

    instance->class_descriptor = class_descriptor;

    auto* text = new std::string( name );
    instance->name_container = reinterpret_cast< std::uint64_t >( text );

    g_instances->push_back( instance );
    g_strings->push_back( text );

    return reinterpret_cast< std::uint64_t >( instance );
}

static void set_children( std::uint64_t instance, const std::vector< std::uint64_t >& children )
{
    auto* slots = new Slot[ children.size( ) ? children.size( ) : 1 ]();
    for ( std::size_t i = 0; i < children.size( ); i++ )
    {
        slots[ i ].object = children[ i ];
        slots[ i ].ref = 1;
    }

    auto* block = new VectorBlock();
    block->first = reinterpret_cast< std::uint64_t >( slots );
    block->last = reinterpret_cast< std::uint64_t >( slots + children.size( ) );
    
    block->end = reinterpret_cast< std::uint64_t >( slots + children.size( ) + 5 );

    auto* target = reinterpret_cast< InstanceBase* >( instance );
    target->children_container = reinterpret_cast< std::uint64_t >( block );

    g_slots->push_back( slots );
    g_vectors->push_back( block );
}


static void set_children_inline( std::uint64_t instance, const std::vector< std::uint64_t >& children )
{
    auto* slots = new Slot[ children.size( ) ? children.size( ) : 1 ]();
    for ( std::size_t i = 0; i < children.size( ); i++ )
    {
        slots[ i ].object = children[ i ];
        slots[ i ].ref = 1;
    }

    auto* target = reinterpret_cast< InstanceBase* >( instance );
    target->children_container = reinterpret_cast< std::uint64_t >( slots );
    target->children_last = reinterpret_cast< std::uint64_t >( slots + children.size( ) );
    target->children_end = reinterpret_cast< std::uint64_t >( slots + children.size( ) + 5 );

    g_slots->push_back( slots );
}

static std::uint64_t make_primitive( float x, float y, float z, float size )
{
    auto* primitive = new PrimitiveBase();
    std::memset( primitive, 0, sizeof( PrimitiveBase ) );

    primitive->rot[ 0 ][ 0 ] = 1.0f;
    primitive->rot[ 1 ][ 1 ] = 1.0f;
    primitive->rot[ 2 ][ 2 ] = 1.0f;

    primitive->pos[ 0 ] = x;
    primitive->pos[ 1 ] = y;
    primitive->pos[ 2 ] = z;

    primitive->size[ 0 ] = size;
    primitive->size[ 1 ] = size;
    primitive->size[ 2 ] = size;

    g_primitives->push_back( primitive );

    return reinterpret_cast< std::uint64_t >( primitive );
}

static void set_primitive( std::uint64_t instance, std::uint64_t primitive )
{
    *reinterpret_cast< std::uint64_t* >( instance + 0x178 ) = primitive;
}

static void set_humanoid_health( std::uint64_t instance, float health, float max_health )
{
    *reinterpret_cast< float* >( instance + 0x184 ) = health;
    *reinterpret_cast< float* >( instance + 0x1a0 ) = max_health;
}

int main( )
{
    const auto class_instance = make_class( "Instance" );
    const auto class_part = make_class( "Part" );
    const auto class_mesh = make_class( "MeshPart" );
    const auto class_humanoid = make_class( "Humanoid" );
    const auto class_model = make_class( "Model" );

    const auto datamodel = make_instance( "Ugc", class_instance );
    const auto players = make_instance( "Players", class_instance );
    const auto workspace = make_instance( "Workspace", class_instance );

    
    const auto player = make_instance( "Enemy", class_instance );
    const auto character = make_instance( "Enemy", class_model );
    const auto humanoid = make_instance( "Humanoid", class_humanoid );
    const auto hrp = make_instance( "HumanoidRootPart", class_part );
    const auto upper_torso = make_instance( "UpperTorso", class_part );
    const auto head = make_instance( "Head", class_mesh );
    const auto left_arm = make_instance( "Left Upper Arm", class_part );
    const auto right_arm = make_instance( "Right Upper Arm", class_part );
    const auto lower_torso = make_instance( "LowerTorso", class_part );
    const auto left_leg = make_instance( "Left Upper Leg", class_part );
    const auto right_leg = make_instance( "Right Upper Leg", class_part );

    set_children( datamodel, { players, workspace } );
    set_children( players, { player } );
    set_children( character, { humanoid, hrp, upper_torso, lower_torso } );
    set_children( upper_torso, { head, left_arm, right_arm } );
    set_children( lower_torso, { left_leg, right_leg } );

    
    *reinterpret_cast< std::uint64_t* >( player + 0x2a0 ) = character;

    set_humanoid_health( humanoid, 75.0f, 100.0f );

    set_primitive( hrp, make_primitive( 10.0f, 20.0f, 30.0f, 2.0f ) );
    set_primitive( upper_torso, make_primitive( 10.0f, 21.0f, 30.0f, 2.0f ) );
    set_primitive( head, make_primitive( 10.0f, 23.0f, 30.0f, 1.0f ) );
    set_primitive( left_arm, make_primitive( 9.0f, 21.0f, 30.0f, 1.0f ) );
    set_primitive( right_arm, make_primitive( 11.0f, 21.0f, 30.0f, 1.0f ) );
    set_primitive( lower_torso, make_primitive( 10.0f, 19.0f, 30.0f, 2.0f ) );
    set_primitive( left_leg, make_primitive( 9.5f, 18.0f, 30.0f, 1.0f ) );
    set_primitive( right_leg, make_primitive( 10.5f, 18.0f, 30.0f, 1.0f ) );

    
    const auto inline_parent = make_instance( "InlineParent", class_instance );
    const auto inline_child_a = make_instance( "InlineA", class_instance );
    const auto inline_child_b = make_instance( "InlineB", class_instance );
    set_children_inline( inline_parent, { inline_child_a, inline_child_b } );

    
    struct published_t
    {
        std::uint64_t datamodel;
        std::uint64_t inline_parent;
        std::uint64_t players;
        std::uint64_t player;
        std::uint64_t character;
    };

    HANDLE mapping = CreateFileMappingA( INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof( published_t ),
                                         "Local\\roblox_base_selftest" );
    if ( mapping )
    {
        void* view = MapViewOfFile( mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof( published_t ) );
        if ( view )
        {
            auto* published = static_cast< published_t* >( view );
            published->datamodel = datamodel;
            published->inline_parent = inline_parent;
            published->players = players;
            published->player = player;
            published->character = character;
            UnmapViewOfFile( view );
        }
    }

    printf( "fake target ready, datamodel=0x%llx\n", datamodel );
    fflush( stdout );

    
    while ( true )
        Sleep( 100 );

    return 0;
}

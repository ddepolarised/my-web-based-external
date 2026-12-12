#pragma once
#include <cstdint>
#include <engine/offsets/offsets.hpp>
#include <engine/math/math.hpp>

namespace structs
{
    struct vector_block_t
    {
        std::uint64_t first;
        std::uint64_t last;
        std::uint64_t end;
    };

    struct shared_ptr_slot_t
    {
        std::uint64_t object;
        std::uint64_t ref;
    };

    struct instance_base_t
    {
        std::uint8_t pad_0[ 0x18 ];
        std::uint64_t class_descriptor;
        std::uint8_t pad_1[ Offsets::Instance::Parent - 0x20 ];
        std::uint64_t parent;
        std::uint64_t name_container;
        std::uint64_t children_container;
    };

    struct primitive_base_t
    {
        std::uint8_t pad_0[ Offsets::Primitive::Rotation ];
        math::matrix3 rot;
        math::vector3 pos;
        math::vector3 linear_vel;
        math::vector3 angular_vel;
        std::uint8_t pad_1[ Offsets::Primitive::Flags - ( Offsets::Primitive::AssemblyAngularVelocity + sizeof( math::vector3 ) ) ];
        std::uint8_t flags;
        std::uint8_t pad_2[ Offsets::Primitive::Size - ( Offsets::Primitive::Flags + 1 ) ];
        math::vector3 size;     
    };

    struct visual_engine_base_t
    {
        std::uint8_t pad_0[ Offsets::VisualEngine::ViewMatrix ];
        math::matrix4 view_projection;
        std::uint8_t pad_1[ Offsets::VisualEngine::Dimensions - ( Offsets::VisualEngine::ViewMatrix + sizeof( math::matrix4 ) ) ];
        math::vector2 dimensions;
    };
}
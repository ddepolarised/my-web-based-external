#include "visualizer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <utilities/globals/globals.hpp>

#undef min
#undef max

static math::vector3 vertices[ 8 ] = { { -1, -1, -1 }, { 1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 },
                                      { -1, -1, 1 },  { 1, -1, 1 },  { -1, 1, 1 },  { 1, 1, 1 } };


void visualizer_t::draw_text( bb_t bounding_box, vec2_t pos, col32_t col, const char* text, const char* text_end )
{
    auto text_size = ImGui::CalcTextSize( text, text_end );
    vec2_t position( pos.x + ( bounding_box.GetSize( ).x - text_size.x ) / 2.f, pos.y );

    col32_t outline_color = IM_COL32( 0, 0, 0, 255 );

    draw_list->AddText( ImVec2( position.x - 1.f, position.y ), outline_color, text );
    draw_list->AddText( ImVec2( position.x + 1.f, position.y ), outline_color, text );
    draw_list->AddText( ImVec2( position.x, position.y - 1.f ), outline_color, text );
    draw_list->AddText( ImVec2( position.x, position.y + 1.f ), outline_color, text );

    draw_list->AddText( ImVec2( position.x - 1.f, position.y - 1.f ), outline_color, text );
    draw_list->AddText( ImVec2( position.x + 1.f, position.y - 1.f ), outline_color, text );
    draw_list->AddText( ImVec2( position.x - 1.f, position.y + 1.f ), outline_color, text );
    draw_list->AddText( ImVec2( position.x + 1.f, position.y + 1.f ), outline_color, text );

    draw_list->AddText( position, col, text );
}

void visualizer_t::draw_box( bb_t bounding_box, col32_t col )
{
    
    
    const ImDrawListFlags saved_flags = draw_list->Flags;
    draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLines;
    draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;

    draw_list->AddRect( bounding_box.Min, bounding_box.Max, IM_COL32( 0, 0, 0, 255 ), 0.f, 0, 3.f );
    draw_list->AddRect( bounding_box.Min, bounding_box.Max, col, 0.f, 0, 1.f );

    draw_list->Flags = saved_flags;
}

void visualizer_t::draw_skeleton( const cache::entity_t& entity, col32_t col )
{
    const auto find_bone = [ & ]( std::initializer_list< const char* > names ) -> const cache::entity_bone_t*
    {
        for ( const char* name : names )
        {
            for ( const auto& bone : entity.bones )
            {
                if ( bone.name == name )
                    return &bone;
            }
        }

        return nullptr;
    };

    const auto project = [ & ]( std::initializer_list< const char* > names, vec2_t& out ) -> bool
    {
        const auto* bone = find_bone( names );
        if ( !bone )
            return false;

        math::vector2 screen{ };
        if ( !visual_engine.world_to_screen( bone->prim.object.pos, screen ) )
            return false;

        if ( !std::isfinite( screen.x ) || !std::isfinite( screen.y ) || std::abs( screen.x ) > 100000.0f ||
             std::abs( screen.y ) > 100000.0f )
            return false;

        
        
        out = vec2_t( std::roundf( screen.x ), std::roundf( screen.y ) );
        return true;
    };

    vec2_t head{ };
    vec2_t chest{ };

    const bool have_head = project( { "Head" }, head );
    if ( !project( { "UpperTorso", "Torso", "LowerTorso" }, chest ) )
        return;

    vec2_t pelvis{ };
    const bool have_pelvis = project( { "LowerTorso", "Torso" }, pelvis );

    const ImDrawListFlags saved_flags = draw_list->Flags;
    draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLines;
    draw_list->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;

    const auto segment = [ & ]( const vec2_t& from, const vec2_t& to )
    {
        
        
        if ( from.x == to.x && from.y == to.y )
            return;

        draw_list->AddLine( from, to, IM_COL32( 0, 0, 0, 255 ), 3.0f );
        draw_list->AddLine( from, to, col, 1.0f );
    };

    if ( have_head )
        segment( head, chest );

    if ( have_pelvis )
        segment( chest, pelvis );

    
    vec2_t left_shoulder{ };
    vec2_t left_elbow{ };
    vec2_t left_hand{ };

    if ( project( { "LeftUpperArm", "Left Arm" }, left_shoulder ) )
    {
        segment( chest, left_shoulder );

        if ( project( { "LeftLowerArm" }, left_elbow ) )
        {
            segment( left_shoulder, left_elbow );

            if ( project( { "LeftHand", "Left Arm" }, left_hand ) )
                segment( left_elbow, left_hand );
        }
        else if ( project( { "LeftHand", "Left Arm" }, left_hand ) )
        {
            segment( left_shoulder, left_hand );
        }
    }

    vec2_t right_shoulder{ };
    vec2_t right_elbow{ };
    vec2_t right_hand{ };

    if ( project( { "RightUpperArm", "Right Arm" }, right_shoulder ) )
    {
        segment( chest, right_shoulder );

        if ( project( { "RightLowerArm" }, right_elbow ) )
        {
            segment( right_shoulder, right_elbow );

            if ( project( { "RightHand", "Right Arm" }, right_hand ) )
                segment( right_elbow, right_hand );
        }
        else if ( project( { "RightHand", "Right Arm" }, right_hand ) )
        {
            segment( right_shoulder, right_hand );
        }
    }

    
    const vec2_t hip_origin = have_pelvis ? pelvis : chest;

    vec2_t left_hip{ };
    vec2_t left_knee{ };
    vec2_t left_foot{ };

    if ( project( { "LeftUpperLeg", "Left Leg" }, left_hip ) )
    {
        segment( hip_origin, left_hip );

        if ( project( { "LeftLowerLeg" }, left_knee ) )
        {
            segment( left_hip, left_knee );

            if ( project( { "LeftFoot", "Left Leg" }, left_foot ) )
                segment( left_knee, left_foot );
        }
        else if ( project( { "LeftFoot", "Left Leg" }, left_foot ) )
        {
            segment( left_hip, left_foot );
        }
    }

    vec2_t right_hip{ };
    vec2_t right_knee{ };
    vec2_t right_foot{ };

    if ( project( { "RightUpperLeg", "Right Leg" }, right_hip ) )
    {
        segment( hip_origin, right_hip );

        if ( project( { "RightLowerLeg" }, right_knee ) )
        {
            segment( right_hip, right_knee );

            if ( project( { "RightFoot", "Right Leg" }, right_foot ) )
                segment( right_knee, right_foot );
        }
        else if ( project( { "RightFoot", "Right Leg" }, right_foot ) )
        {
            segment( right_hip, right_foot );
        }
    }

    draw_list->Flags = saved_flags;
}

std::pair< bb_t, bool > visualizer_t::calculate_bounding( cache::entity_t entity )
{
    bb_t bounding_box{ FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX };

    float screen_width = visual_engine.object.dimensions.x;
    float screen_height = visual_engine.object.dimensions.y;

    if ( screen_width <= 0.0f || screen_height <= 0.0f )
    {
        int cw = 0, ch = 0;
        if ( globals->get_client_size( cw, ch ) )
        {
            screen_width = static_cast< float >( cw );
            screen_height = static_cast< float >( ch );
        }
    }

    for ( const auto& bone : entity.bones )
    {
        std::array< vec2_t, 8 > corners{ };
        std::array< bool, 8 > valid{ };

        std::size_t valid_count = 0;

        for ( int i = 0; i < 8; i++ )
        {
            auto corner = vertices[ i ];
            auto scale = bone.prim.object.size / 2.f;
            math::vector3 world =
                bone.prim.object.pos + bone.prim.object.rot * math::vector3{ scale.x * corner.x, scale.y * corner.y, scale.z * corner.z };

            math::vector2 out{ };
            if ( !world.valid( ) || !visual_engine.world_to_screen( world, out ) )
            {
                continue;
            }

            
            
            corners[ i ] = vec2_t( std::roundf( out.x ), std::roundf( out.y ) );
            valid[ i ] = true;
            valid_count++;
        }

        
        if ( valid_count < 3 )
            continue;

        for ( std::size_t i = 0; i < corners.size( ); i++ )
        {
            if ( !valid[ i ] )
                continue;

            bounding_box.Min.x = std::min( bounding_box.Min.x, corners[ i ].x );
            bounding_box.Min.y = std::min( bounding_box.Min.y, corners[ i ].y );

            bounding_box.Max.x = std::max( bounding_box.Max.x, corners[ i ].x );
            bounding_box.Max.y = std::max( bounding_box.Max.y, corners[ i ].y );
        }

        min_box_size( bounding_box, vec2_t( 5, 5 ) );
    }

    return { bounding_box, bounding_box.Min.x < bounding_box.Max.x && bounding_box.Min.y < bounding_box.Max.y };
}

void visualizer_t::min_box_size( bb_t& bounding_box, vec2_t min )
{
    float width = bounding_box.Max.x - bounding_box.Min.x;
    float height = bounding_box.Max.y - bounding_box.Min.y;

    if ( width < min.x )
    {
        float mid = ( bounding_box.Min.x + bounding_box.Max.x ) / 2.f;
        bounding_box.Min.x = mid - min.x / 2.f;
        bounding_box.Max.x = mid + min.x / 2.f;
    }

    if ( height < min.y )
    {
        float mid = ( bounding_box.Min.y + bounding_box.Max.y ) / 2.f;
        bounding_box.Min.y = mid - min.y / 2.f;
        bounding_box.Max.y = mid + min.y / 2.f;
    }
}

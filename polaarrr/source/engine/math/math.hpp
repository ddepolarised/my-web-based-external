#pragma once

#include <cmath>

namespace math
{
    struct vector2 final
    {
        float x{ 0.f }, y{ 0.f };

        float length( ) const
        {
            return std::sqrt( x * x + y * y );
        }

        float length_sq( ) const
        {
            return x * x + y * y;
        }

        float distance( const vector2& other ) const
        {
            float dx = x - other.x;
            float dy = y - other.y;
            return std::sqrt( dx * dx + dy * dy );
        }

        vector2 operator-( const vector2& other ) const
        {
            return vector2( x - other.x, y - other.y );
        }
    };

    struct vector3 final
    {
        float x{ 0.f }, y{ 0.f }, z{ 0.f };

        float& operator[]( int index )
        {
            return ( &x )[ index ];
        }

        const float& operator[]( int index ) const
        {
            return ( &x )[ index ];
        }

        bool valid( ) const
        {
            return !isnan( x ) && !isnan( y ) && !isnan( z );
        }

        float length( ) const
        {
            return std::sqrt( x * x + y * y + z * z );
        }

        float length_sq( ) const
        {
            return x * x + y * y + z * z;
        }

        vector3 normalized( ) const
        {
            float len = length( );
            if ( len < 0.0001f )
                return { 0.f, 0.f, 0.f };
            return { x / len, y / len, z / len };
        }

        float dot( const vector3& other ) const
        {
            return x * other.x + y * other.y + z * other.z;
        }

        vector3 cross( const vector3& other ) const
        {
            return { y * other.z - z * other.y, z * other.x - x * other.z, x * other.y - y * other.x };
        }

        float distance( const vector3& other ) const
        {
            float dx = x - other.x;
            float dy = y - other.y;
            float dz = z - other.z;
            return std::sqrt( dx * dx + dy * dy + dz * dz );
        }

        static vector3 lerp( const vector3& a, const vector3& b, float t )
        {
            return { a.x + ( b.x - a.x ) * t, a.y + ( b.y - a.y ) * t, a.z + ( b.z - a.z ) * t };
        }

        vector3 operator+=( const vector3& b )
        {
            x += b.x;
            y += b.y;
            z += b.z;
            return *this;
        }

        vector3 operator/=( const vector3& b )
        {
            x /= b.x;
            y /= b.y;
            z /= b.z;
            return *this;
        }
    };

    inline vector3 operator+( const vector3& a, const vector3& b )
    {
        return { a.x + b.x, a.y + b.y, a.z + b.z };
    }

    inline vector3 operator-( const vector3& a, const vector3& b )
    {
        return { a.x - b.x, a.y - b.y, a.z - b.z };
    }

    inline vector3 operator*( const vector3& v, float scalar )
    {
        return { v.x * scalar, v.y * scalar, v.z * scalar };
    }

    inline vector3 operator/( const vector3& v, float scalar )
    {
        return { v.x / scalar, v.y / scalar, v.z / scalar };
    }

    inline vector3 operator*( float scalar, const vector3& v )
    {
        return { v.x * scalar, v.y * scalar, v.z * scalar };
    }

    struct vector4 final
    {
        float x{ 0.f }, y{ 0.f }, z{ 0.f }, w{ 0.f };

        vector3 normalized( ) const
        {
            return { x / w, y / w, z / w };
        }

        vector4 operator/=( float b )
        {
            x /= b;
            y /= b;
            z /= b;
            w /= b;
            return *this;
        }
    };

     struct matrix3 final
    {
        float m[ 3 ][ 3 ];

        float* data( )
        {
            return &m[ 0 ][ 0 ];
        }

        const float* data( ) const
        {
            return &m[ 0 ][ 0 ];
        }

        matrix3 transpose( ) const
        {
            matrix3 r;

            r.m[ 0 ][ 0 ] = m[ 0 ][ 0 ];
            r.m[ 0 ][ 1 ] = m[ 1 ][ 0 ];
            r.m[ 0 ][ 2 ] = m[ 2 ][ 0 ];

            r.m[ 1 ][ 0 ] = m[ 0 ][ 1 ];
            r.m[ 1 ][ 1 ] = m[ 1 ][ 1 ];
            r.m[ 1 ][ 2 ] = m[ 2 ][ 1 ];

            r.m[ 2 ][ 0 ] = m[ 0 ][ 2 ];
            r.m[ 2 ][ 1 ] = m[ 1 ][ 2 ];
            r.m[ 2 ][ 2 ] = m[ 2 ][ 2 ];

            return r;
        }

        
        
        
        
        
        
        
        vector3 forward( ) const
        {
            return { -m[ 0 ][ 2 ], -m[ 1 ][ 2 ], -m[ 2 ][ 2 ] };
        }

        vector3 right( ) const
        {
            return { m[ 0 ][ 0 ], m[ 1 ][ 0 ], m[ 2 ][ 0 ] };
        }

        vector3 up( ) const
        {
            return { m[ 0 ][ 1 ], m[ 1 ][ 1 ], m[ 2 ][ 1 ] };
        }

        vector3 operator*( const vector3& pos ) const
        {
            return vector3(
                pos.x * m[ 0 ][ 0 ] + pos.y * m[ 0 ][ 1 ] + pos.z * m[ 0 ][ 2 ],
                pos.x * m[ 1 ][ 0 ] + pos.y * m[ 1 ][ 1 ] + pos.z * m[ 1 ][ 2 ],
                pos.x * m[ 2 ][ 0 ] + pos.y * m[ 2 ][ 1 ] + pos.z * m[ 2 ][ 2 ] );
        }
    };

    struct matrix4 final
    {
        float m[ 4 ][ 4 ];

        float* data( )
        {
            return &m[ 0 ][ 0 ];
        }

        const float* data( ) const
        {
            return &m[ 0 ][ 0 ];
        }
    };

    
    
    
    
    inline matrix3 lookat( const vector3& cam_pos, const vector3& target_pos )
    {
        const vector3 dir = ( target_pos - cam_pos ).normalized( );
        if ( dir.length( ) < 0.0001f )
        {
            return matrix3{ };
        }

        vector3 world_up{ 0.0f, 1.0f, 0.0f };
        if ( std::abs( dir.y ) > 0.999f )
        {
            world_up = vector3{ 0.0f, 0.0f, 1.0f };
        }

        const vector3 right = dir.cross( world_up ).normalized( );
        const vector3 up = right.cross( dir ).normalized( );

        matrix3 rot{ };
        rot.m[ 0 ][ 0 ] = right.x;
        rot.m[ 1 ][ 0 ] = right.y;
        rot.m[ 2 ][ 0 ] = right.z;

        rot.m[ 0 ][ 1 ] = up.x;
        rot.m[ 1 ][ 1 ] = up.y;
        rot.m[ 2 ][ 1 ] = up.z;

        rot.m[ 0 ][ 2 ] = -dir.x;
        rot.m[ 1 ][ 2 ] = -dir.y;
        rot.m[ 2 ][ 2 ] = -dir.z;

        return rot;
    }
}
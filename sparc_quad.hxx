#pragma once

// Software IEEE binary128 for hosts without a native language type.
#include <type_traits>
#define SOFTFLOAT_FAST_INT64
extern "C"
{
#include "third_party/softfloat/source/include/softfloat.h"
}
#undef SOFTFLOAT_FAST_INT64

struct quadfp_t
{
    float128_t value;

    quadfp_t() = default;
    explicit quadfp_t( float128_t bits ) : value( bits ) {}
    template <typename Integer, typename std::enable_if<std::is_integral<Integer>::value && (sizeof(Integer) <= sizeof(int32_t)), int>::type = 0>
    explicit quadfp_t( Integer n ) : value( i32_to_f128( (int32_t) n ) ) {}
    explicit quadfp_t( float n )
    {
        float32_t bits;
        memcpy( &bits, &n, sizeof( bits ) );
        value = f32_to_f128( bits );
    }
    explicit quadfp_t( double n )
    {
        float64_t bits;
        memcpy( &bits, &n, sizeof( bits ) );
        value = f64_to_f128( bits );
    }

    explicit operator float() const
    {
        float32_t bits = f128_to_f32( value );
        float n;
        memcpy( &n, &bits, sizeof( n ) );
        return n;
    }
    explicit operator double() const
    {
        float64_t bits = f128_to_f64( value );
        double n;
        memcpy( &n, &bits, sizeof( n ) );
        return n;
    }
    explicit operator int32_t() const { return (int32_t) f128_to_i32_r_minMag( value, false ); }
};

static_assert( sizeof( quadfp_t ) == 16, "SPARC quad registers hold 16 bytes" );

inline quadfp_t operator+( quadfp_t a, quadfp_t b ) { return quadfp_t( f128_add( a.value, b.value ) ); }
inline quadfp_t operator-( quadfp_t a, quadfp_t b ) { return quadfp_t( f128_sub( a.value, b.value ) ); }
inline quadfp_t operator*( quadfp_t a, quadfp_t b ) { return quadfp_t( f128_mul( a.value, b.value ) ); }
inline quadfp_t operator/( quadfp_t a, quadfp_t b ) { return quadfp_t( f128_div( a.value, b.value ) ); }
inline bool operator==( quadfp_t a, quadfp_t b ) { return f128_eq( a.value, b.value ); }
inline bool operator<( quadfp_t a, quadfp_t b ) { return f128_lt_quiet( a.value, b.value ); }
inline bool operator>( quadfp_t a, quadfp_t b ) { return b < a; }
inline bool operator<=( quadfp_t a, quadfp_t b ) { return f128_le_quiet( a.value, b.value ); }
inline bool operator>=( quadfp_t a, quadfp_t b ) { return b <= a; }
inline quadfp_t sqrtq( quadfp_t a ) { return quadfp_t( f128_sqrt( a.value ) ); }

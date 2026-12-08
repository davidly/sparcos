#pragma once

// Software IEEE binary128 for hosts without a native language type.
#include <stdbool.h>
#include <stdint.h>
#include <type_traits>

// MSVC's ARM64 intrinsics declare their own float32_t and float64_t.
namespace sparc_softfloat
{
#define SOFTFLOAT_FAST_INT64
extern "C"
{
#include "third_party/softfloat/source/include/softfloat.h"
}
#undef SOFTFLOAT_FAST_INT64
}

struct quadfp_t
{
    sparc_softfloat::float128_t value;

    quadfp_t() = default;
    explicit quadfp_t( sparc_softfloat::float128_t bits ) : value( bits ) {}
    template <typename Integer, typename std::enable_if<std::is_integral<Integer>::value && (sizeof(Integer) <= sizeof(int32_t)), int>::type = 0>
    explicit quadfp_t( Integer n ) : value( sparc_softfloat::i32_to_f128( (int32_t) n ) ) {}
    explicit quadfp_t( float n )
    {
        sparc_softfloat::float32_t bits;
        memcpy( &bits, &n, sizeof( bits ) );
        value = sparc_softfloat::f32_to_f128( bits );
    }
    explicit quadfp_t( double n )
    {
        sparc_softfloat::float64_t bits;
        memcpy( &bits, &n, sizeof( bits ) );
        value = sparc_softfloat::f64_to_f128( bits );
    }

    explicit operator float() const
    {
        sparc_softfloat::float32_t bits = sparc_softfloat::f128_to_f32( value );
        float n;
        memcpy( &n, &bits, sizeof( n ) );
        return n;
    }
    explicit operator double() const
    {
        sparc_softfloat::float64_t bits = sparc_softfloat::f128_to_f64( value );
        double n;
        memcpy( &n, &bits, sizeof( n ) );
        return n;
    }
    explicit operator int32_t() const { return (int32_t) sparc_softfloat::f128_to_i32_r_minMag( value, false ); }
};

static_assert( sizeof( quadfp_t ) == 16, "SPARC quad registers hold 16 bytes" );

inline quadfp_t operator+( quadfp_t a, quadfp_t b ) { return quadfp_t( sparc_softfloat::f128_add( a.value, b.value ) ); }
inline quadfp_t operator-( quadfp_t a, quadfp_t b ) { return quadfp_t( sparc_softfloat::f128_sub( a.value, b.value ) ); }
inline quadfp_t operator*( quadfp_t a, quadfp_t b ) { return quadfp_t( sparc_softfloat::f128_mul( a.value, b.value ) ); }
inline quadfp_t operator/( quadfp_t a, quadfp_t b ) { return quadfp_t( sparc_softfloat::f128_div( a.value, b.value ) ); }
inline bool operator==( quadfp_t a, quadfp_t b ) { return sparc_softfloat::f128_eq( a.value, b.value ); }
inline bool operator<( quadfp_t a, quadfp_t b ) { return sparc_softfloat::f128_lt_quiet( a.value, b.value ); }
inline bool operator>( quadfp_t a, quadfp_t b ) { return b < a; }
inline bool operator<=( quadfp_t a, quadfp_t b ) { return sparc_softfloat::f128_le_quiet( a.value, b.value ); }
inline bool operator>=( quadfp_t a, quadfp_t b ) { return b <= a; }
inline quadfp_t sqrtq( quadfp_t a ) { return quadfp_t( sparc_softfloat::f128_sqrt( a.value ) ); }

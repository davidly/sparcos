// tests fsqrts, fsqrtd, and fsqrtq plus the C runtime's sqrtf and sqrt
// for special values: zeros, denormals, infinities, NaNs, and negative numbers.
// The square root of a negative non-zero value creates a new NaN. Hosts disagree on
// that NaN's sign, so the emulator must produce the same NaN regardless of host.
// long double is 64 bits with this toolchain, so fsqrtq is tested with raw binary128 bits.

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define _perhaps_inline __attribute__((noinline))

static const char * tf( bool f ) { return f ? "true" : "false"; }

static uint32_t float_bits( float f ) { uint32_t u; memcpy( &u, &f, sizeof( u ) ); return u; }
static uint64_t double_bits( double d ) { uint64_t u; memcpy( &u, &d, sizeof( u ) ); return u; }

static float float_from_bits( uint32_t u ) { float f; memcpy( &f, &u, sizeof( f ) ); return f; }
static double double_from_bits( uint64_t u ) { double d; memcpy( &d, &u, sizeof( d ) ); return d; }

struct quad128_t { uint32_t w[ 4 ]; } __attribute__((aligned(8))); // big-endian binary128 bits

static float _perhaps_inline asm_fsqrts( float a )
{
    float r;
    __asm__ volatile( "fsqrts %1, %0" : "=f" ( r ) : "f" ( a ) );
    return r;
} //asm_fsqrts

static double _perhaps_inline asm_fsqrtd( double a )
{
    double r;
    __asm__ volatile( "fsqrtd %1, %0" : "=e" ( r ) : "e" ( a ) );
    return r;
} //asm_fsqrtd

static void _perhaps_inline asm_fsqrtq( const quad128_t * in, quad128_t * out )
{
    __asm__ volatile( "ldd [%0], %%f8\n\t"
                      "ldd [%0 + 8], %%f10\n\t"
                      "fsqrtq %%f8, %%f12\n\t"
                      "std %%f12, [%1]\n\t"
                      "std %%f14, [%1 + 8]\n\t"
                      :
                      : "r" ( in ), "r" ( out )
                      : "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15", "memory" );
} //asm_fsqrtq

static float _perhaps_inline lib_sqrtf( float a ) { return sqrtf( a ); }
static double _perhaps_inline lib_sqrt( double a ) { return sqrt( a ); }

// classify from the bits rather than with isnan() etc. because -Ofast assumes NaN and infinity never occur

static void show_class( bool is_nan, bool is_inf, bool sign )
{
    printf( ", isnan %s, isinf %s, signbit %s\n", tf( is_nan ), tf( is_inf ), tf( sign ) );
} //show_class

static void show_float( const char * label, float in, float out )
{
    uint32_t u = float_bits( out );
    uint32_t exponent = ( u >> 23 ) & 0xff;
    bool mantissa = ( 0 != ( u & 0x7fffff ) );

    printf( "  %-6s in 0x%08x -> 0x%08x %f", label, float_bits( in ), u, (double) out );
    show_class( ( 0xff == exponent ) && mantissa, ( 0xff == exponent ) && !mantissa, 0 != ( u >> 31 ) );
} //show_float

static void show_double( const char * label, double in, double out )
{
    uint64_t u = double_bits( out );
    uint32_t exponent = ( u >> 52 ) & 0x7ff;
    bool mantissa = ( 0 != ( u & 0xfffffffffffffull ) );

    printf( "  %-6s in 0x%016llx -> 0x%016llx %f", label, (unsigned long long) double_bits( in ), (unsigned long long) u, out );
    show_class( ( 0x7ff == exponent ) && mantissa, ( 0x7ff == exponent ) && !mantissa, 0 != ( u >> 63 ) );
} //show_double

static void show_quad( const char * label, const quad128_t & in, const quad128_t & out )
{
    uint32_t exponent = ( out.w[ 0 ] >> 16 ) & 0x7fff;
    bool mantissa = ( 0 != ( out.w[ 0 ] & 0xffff ) ) || ( 0 != out.w[ 1 ] ) || ( 0 != out.w[ 2 ] ) || ( 0 != out.w[ 3 ] );
    bool is_nan = ( 0x7fff == exponent ) && mantissa;
    bool is_inf = ( 0x7fff == exponent ) && !mantissa;

    printf( "  %-6s in 0x%08x%08x%08x%08x -> 0x%08x%08x%08x%08x", label,
            in.w[ 0 ], in.w[ 1 ], in.w[ 2 ], in.w[ 3 ],
            out.w[ 0 ], out.w[ 1 ], out.w[ 2 ], out.w[ 3 ] );
    show_class( is_nan, is_inf, 0 != ( out.w[ 0 ] & 0x80000000 ) );
} //show_quad

int main( int argc, char * argv[] )
{
    // built from bits so the compiler can't fold or canonicalize them

    static const uint32_t fvals[] =
    {
        0x40800000, // 4.0
        0x40000000, // 2.0
        0x00000000, // 0.0
        0x80000000, // -0.0
        0x00000001, // smallest denormal
        0x7f800000, // +inf
        0xff800000, // -inf
        0xbf800000, // -1.0
        0xc0000000, // -2.0
        0x80000001, // smallest negative denormal
        0x7fc00000, // quiet NaN
        0xffc00000, // negative quiet NaN
        0x7fc12345, // quiet NaN with payload
    };

    static const uint64_t dvals[] =
    {
        0x4010000000000000ull, // 4.0
        0x4000000000000000ull, // 2.0
        0x0000000000000000ull, // 0.0
        0x8000000000000000ull, // -0.0
        0x0000000000000001ull, // smallest denormal
        0x7ff0000000000000ull, // +inf
        0xfff0000000000000ull, // -inf
        0xbff0000000000000ull, // -1.0
        0xc000000000000000ull, // -2.0
        0x8000000000000001ull, // smallest negative denormal
        0x7ff8000000000000ull, // quiet NaN
        0xfff8000000000000ull, // negative quiet NaN
        0x7ff8000000012345ull, // quiet NaN with payload
    };

    static const quad128_t qvals[] =
    {
        { { 0x40010000, 0, 0, 0 } },          // 4.0
        { { 0x40000000, 0, 0, 0 } },          // 2.0
        { { 0x00000000, 0, 0, 0 } },          // 0.0
        { { 0x80000000, 0, 0, 0 } },          // -0.0
        { { 0x00000000, 0, 0, 1 } },          // smallest denormal
        { { 0x7fff0000, 0, 0, 0 } },          // +inf
        { { 0xffff0000, 0, 0, 0 } },          // -inf
        { { 0xbfff0000, 0, 0, 0 } },          // -1.0
        { { 0xc0000000, 0, 0, 0 } },          // -2.0
        { { 0x80000000, 0, 0, 1 } },          // smallest negative denormal
        { { 0x7fff8000, 0, 0, 0 } },          // quiet NaN
        { { 0xffff8000, 0, 0, 0 } },          // negative quiet NaN
        { { 0x7fff8000, 0, 0, 0x12345 } },    // quiet NaN with payload
    };

    printf( "float:\n" );
    for ( size_t i = 0; i < sizeof( fvals ) / sizeof( fvals[ 0 ] ); i++ )
    {
        float f = float_from_bits( fvals[ i ] );
        show_float( "fsqrts", f, asm_fsqrts( f ) );
        show_float( "sqrtf", f, lib_sqrtf( f ) );
    }

    printf( "double:\n" );
    for ( size_t i = 0; i < sizeof( dvals ) / sizeof( dvals[ 0 ] ); i++ )
    {
        double d = double_from_bits( dvals[ i ] );
        show_double( "fsqrtd", d, asm_fsqrtd( d ) );
        show_double( "sqrt", d, lib_sqrt( d ) );
    }

    printf( "quad:\n" );
    for ( size_t i = 0; i < sizeof( qvals ) / sizeof( qvals[ 0 ] ); i++ )
    {
        quad128_t r;
        asm_fsqrtq( &qvals[ i ], &r );
        show_quad( "fsqrtq", qvals[ i ], r );
    }

    printf( "tsqrt completed with great success\n" );
    return 0;
} //main

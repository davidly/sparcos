// tests SPARC V8 NaN behavior (Appendix N of the SPARC V8 manual) for single, double, and quad:
//   - invalid operations with no NaN operand produce the default NaN: sign 0, exponent and fraction all 1s
//   - a signaling NaN operand is quieted
//   - with two NaN operands a signaling NaN wins, and rs2 wins when both are the same kind
//   - conversions between formats keep the sign and top fraction bits and set the quiet bit
//   - conversion of NaN, infinity, or out of range values to integer saturates by sign
// Each instruction is run directly with inline assembly on raw bits and only bits are printed,
// so neither the compiler nor the C runtime can alter or canonicalize the values.

#include <stdio.h>
#include <stdint.h>
#include <string.h>

struct s_t { uint32_t w[ 1 ]; } __attribute__((aligned(8)));
struct d_t { uint32_t w[ 2 ]; } __attribute__((aligned(8)));
struct q_t { uint32_t w[ 4 ]; } __attribute__((aligned(8)));

// operands are loaded into %f8 (rs1) and %f12 (rs2) and results are stored from %f16 or %f20

#define BINARY_S( name, op )                                                               \
    static void __attribute__((noinline)) name( const s_t * a, const s_t * b, s_t * r )    \
    {                                                                                      \
        __asm__ volatile( "ld [%0], %%f8\n\t"                                              \
                          "ld [%1], %%f12\n\t"                                             \
                          op " %%f8, %%f12, %%f16\n\t"                                     \
                          "st %%f16, [%2]\n\t"                                             \
                          : : "r" ( a ), "r" ( b ), "r" ( r )                              \
                          : "f8", "f12", "f16", "memory" );                                \
    }

#define BINARY_D( name, op )                                                               \
    static void __attribute__((noinline)) name( const d_t * a, const d_t * b, d_t * r )    \
    {                                                                                      \
        __asm__ volatile( "ldd [%0], %%f8\n\t"                                             \
                          "ldd [%1], %%f12\n\t"                                            \
                          op " %%f8, %%f12, %%f16\n\t"                                     \
                          "std %%f16, [%2]\n\t"                                            \
                          : : "r" ( a ), "r" ( b ), "r" ( r )                              \
                          : "f8", "f9", "f12", "f13", "f16", "f17", "memory" );            \
    }

#define BINARY_Q( name, op )                                                               \
    static void __attribute__((noinline)) name( const q_t * a, const q_t * b, q_t * r )    \
    {                                                                                      \
        __asm__ volatile( "ldd [%0], %%f8\n\t"                                             \
                          "ldd [%0 + 8], %%f10\n\t"                                        \
                          "ldd [%1], %%f12\n\t"                                            \
                          "ldd [%1 + 8], %%f14\n\t"                                        \
                          op " %%f8, %%f12, %%f16\n\t"                                     \
                          "std %%f16, [%2]\n\t"                                            \
                          "std %%f18, [%2 + 8]\n\t"                                        \
                          : : "r" ( a ), "r" ( b ), "r" ( r )                              \
                          : "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15",          \
                            "f16", "f17", "f18", "f19", "memory" );                        \
    }

BINARY_S( fadds, "fadds" ) BINARY_S( fsubs, "fsubs" ) BINARY_S( fmuls, "fmuls" ) BINARY_S( fdivs, "fdivs" )
BINARY_D( faddd, "faddd" ) BINARY_D( fsubd, "fsubd" ) BINARY_D( fmuld, "fmuld" ) BINARY_D( fdivd, "fdivd" )
BINARY_Q( faddq, "faddq" ) BINARY_Q( fsubq, "fsubq" ) BINARY_Q( fmulq, "fmulq" ) BINARY_Q( fdivq, "fdivq" )

// fsmuld: single x single -> double. fdmulq: double x double -> quad

static void __attribute__((noinline)) fsmuld( const s_t * a, const s_t * b, d_t * r )
{
    __asm__ volatile( "ld [%0], %%f8\n\t"
                      "ld [%1], %%f12\n\t"
                      "fsmuld %%f8, %%f12, %%f16\n\t"
                      "std %%f16, [%2]\n\t"
                      : : "r" ( a ), "r" ( b ), "r" ( r )
                      : "f8", "f12", "f16", "f17", "memory" );
} //fsmuld

static void __attribute__((noinline)) fdmulq( const d_t * a, const d_t * b, q_t * r )
{
    __asm__ volatile( "ldd [%0], %%f8\n\t"
                      "ldd [%1], %%f12\n\t"
                      "fdmulq %%f8, %%f12, %%f16\n\t"
                      "std %%f16, [%2]\n\t"
                      "std %%f18, [%2 + 8]\n\t"
                      : : "r" ( a ), "r" ( b ), "r" ( r )
                      : "f8", "f9", "f12", "f13", "f16", "f17", "f18", "f19", "memory" );
} //fdmulq

// conversions. the load and store sequences depend on the source and destination widths

#define LOAD_S "ld [%0], %%f8\n\t"
#define LOAD_D "ldd [%0], %%f8\n\t"
#define LOAD_Q "ldd [%0], %%f8\n\t" "ldd [%0 + 8], %%f10\n\t"
#define STORE_S "st %%f16, [%1]\n\t"
#define STORE_D "std %%f16, [%1]\n\t"
#define STORE_Q "std %%f16, [%1]\n\t" "std %%f18, [%1 + 8]\n\t"

#define CONVERT( name, from_t, to_t, load, op, store )                                     \
    static void __attribute__((noinline)) name( const from_t * a, to_t * r )               \
    {                                                                                      \
        __asm__ volatile( load op " %%f8, %%f16\n\t" store                                 \
                          : : "r" ( a ), "r" ( r )                                         \
                          : "f8", "f9", "f10", "f11", "f16", "f17", "f18", "f19", "memory" ); \
    }

CONVERT( fstod, s_t, d_t, LOAD_S, "fstod", STORE_D )
CONVERT( fstoq, s_t, q_t, LOAD_S, "fstoq", STORE_Q )
CONVERT( fdtos, d_t, s_t, LOAD_D, "fdtos", STORE_S )
CONVERT( fdtoq, d_t, q_t, LOAD_D, "fdtoq", STORE_Q )
CONVERT( fqtos, q_t, s_t, LOAD_Q, "fqtos", STORE_S )
CONVERT( fqtod, q_t, d_t, LOAD_Q, "fqtod", STORE_D )
CONVERT( fstoi, s_t, s_t, LOAD_S, "fstoi", STORE_S )
CONVERT( fdtoi, d_t, s_t, LOAD_D, "fdtoi", STORE_S )
CONVERT( fqtoi, q_t, s_t, LOAD_Q, "fqtoi", STORE_S )

static void show( const uint32_t * w, size_t n )
{
    printf( "0x" );
    for ( size_t i = 0; i < n; i++ )
        printf( "%08x", w[ i ] );
} //show

#define SHOW( x ) show( ( x ).w, sizeof( ( x ).w ) / sizeof( uint32_t ) )
#define COUNT( a ) ( sizeof( a ) / sizeof( ( a )[ 0 ] ) )

// operands for the binary operations. rs1 and rs2 use different NaNs so the output shows which one propagated

static const s_t s_rs1[] = { { { 0x3f800000 } }, { { 0x00000000 } }, { { 0x7f800000 } }, { { 0xff800000 } }, { { 0x7fc00001 } }, { { 0x7f800003 } } };
static const s_t s_rs2[] = { { { 0x3f800000 } }, { { 0x00000000 } }, { { 0x7f800000 } }, { { 0xff800000 } }, { { 0xffc00002 } }, { { 0xff800004 } } };

static const d_t d_rs1[] = { { { 0x3ff00000, 0 } }, { { 0, 0 } }, { { 0x7ff00000, 0 } }, { { 0xfff00000, 0 } }, { { 0x7ff80000, 1 } }, { { 0x7ff00000, 3 } } };
static const d_t d_rs2[] = { { { 0x3ff00000, 0 } }, { { 0, 0 } }, { { 0x7ff00000, 0 } }, { { 0xfff00000, 0 } }, { { 0xfff80000, 2 } }, { { 0xfff00000, 4 } } };

static const q_t q_rs1[] = { { { 0x3fff0000, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0x7fff0000, 0, 0, 0 } }, { { 0xffff0000, 0, 0, 0 } },
                             { { 0x7fff8000, 0, 0, 1 } }, { { 0x7fff0000, 0, 0, 3 } } };
static const q_t q_rs2[] = { { { 0x3fff0000, 0, 0, 0 } }, { { 0, 0, 0, 0 } }, { { 0x7fff0000, 0, 0, 0 } }, { { 0xffff0000, 0, 0, 0 } },
                             { { 0xffff8000, 0, 0, 2 } }, { { 0xffff0000, 0, 0, 4 } } };

static const char * operand_names[] = { "1.0", "0.0", "inf", "-inf", "qnan", "snan" };

// conversion inputs: NaNs with payloads in the high and low fraction bits, infinities, and finite values

static const s_t s_conv[] = { { { 0x7fc12345 } }, { { 0xff812345 } }, { { 0x7f800001 } }, { { 0x7f800000 } }, { { 0xff800000 } },
                              { { 0x3fc00000 } }, { { 0xbfc00000 } }, { { 0x4f32d05e } }, { { 0xcf32d05e } } };
static const d_t d_conv[] = { { { 0x7ff81234, 0x56789abc } }, { { 0xfff01234, 0x56789abc } }, { { 0x7ff00000, 0x00000001 } },
                              { { 0x7ff00000, 0 } }, { { 0xfff00000, 0 } }, { { 0x3ff80000, 0 } }, { { 0xbff80000, 0 } },
                              { { 0x41e65a0b, 0xc0000000 } }, { { 0xc1e65a0b, 0xc0000000 } } };
static const q_t q_conv[] = { { { 0x7fff8123, 0x456789ab, 0xcdef0123, 0x456789ab } }, { { 0xffff0123, 0x456789ab, 0xcdef0123, 0x456789ab } },
                              { { 0x7fff0000, 0, 0, 1 } }, { { 0x7fff0000, 0, 0, 0 } }, { { 0xffff0000, 0, 0, 0 } },
                              { { 0x3fff8000, 0, 0, 0 } }, { { 0xbfff8000, 0, 0, 0 } },
                              { { 0x401e65a0, 0xbc000000, 0, 0 } }, { { 0xc01e65a0, 0xbc000000, 0, 0 } } };

static const char * conv_names[] = { "qnan payload", "-snan payload", "snan low bit", "inf", "-inf", "1.5", "-1.5", "3e9", "-3e9" };

int main( int argc, char * argv[] )
{
    typedef void ( * sfn )( const s_t *, const s_t *, s_t * );
    typedef void ( * dfn )( const d_t *, const d_t *, d_t * );
    typedef void ( * qfn )( const q_t *, const q_t *, q_t * );
    static const struct { const char * name; sfn s; dfn d; qfn q; } ops[] =
    {
        { "add", fadds, faddd, faddq }, { "sub", fsubs, fsubd, fsubq },
        { "mul", fmuls, fmuld, fmulq }, { "div", fdivs, fdivd, fdivq },
    };

    for ( size_t o = 0; o < COUNT( ops ); o++ )
    {
        printf( "f%s:\n", ops[ o ].name );
        for ( size_t i = 0; i < COUNT( s_rs1 ); i++ )
        {
            for ( size_t j = 0; j < COUNT( s_rs2 ); j++ )
            {
                s_t rs; d_t rd; q_t rq;
                ops[ o ].s( &s_rs1[ i ], &s_rs2[ j ], &rs );
                ops[ o ].d( &d_rs1[ i ], &d_rs2[ j ], &rd );
                ops[ o ].q( &q_rs1[ i ], &q_rs2[ j ], &rq );
                printf( "  %-4s %-4s s ", operand_names[ i ], operand_names[ j ] );
                SHOW( rs );
                printf( " d " );
                SHOW( rd );
                printf( " q " );
                SHOW( rq );
                printf( "\n" );
            }
        }
    }

    printf( "fsmuld and fdmulq:\n" );
    for ( size_t i = 0; i < COUNT( s_rs1 ); i++ )
    {
        for ( size_t j = 0; j < COUNT( s_rs2 ); j++ )
        {
            d_t rd; q_t rq;
            fsmuld( &s_rs1[ i ], &s_rs2[ j ], &rd );
            fdmulq( &d_rs1[ i ], &d_rs2[ j ], &rq );
            printf( "  %-4s %-4s fsmuld ", operand_names[ i ], operand_names[ j ] );
            SHOW( rd );
            printf( " fdmulq " );
            SHOW( rq );
            printf( "\n" );
        }
    }

    printf( "conversions:\n" );
    for ( size_t i = 0; i < COUNT( s_conv ); i++ )
    {
        d_t d; q_t q; s_t s;
        printf( "  %s\n", conv_names[ i ] );

        printf( "    s " ); SHOW( s_conv[ i ] );
        fstod( &s_conv[ i ], &d ); printf( " fstod " ); SHOW( d );
        fstoq( &s_conv[ i ], &q ); printf( " fstoq " ); SHOW( q );
        fstoi( &s_conv[ i ], &s ); printf( " fstoi %d\n", (int32_t) s.w[ 0 ] );

        printf( "    d " ); SHOW( d_conv[ i ] );
        fdtos( &d_conv[ i ], &s ); printf( " fdtos " ); SHOW( s );
        fdtoq( &d_conv[ i ], &q ); printf( " fdtoq " ); SHOW( q );
        fdtoi( &d_conv[ i ], &s ); printf( " fdtoi %d\n", (int32_t) s.w[ 0 ] );

        printf( "    q " ); SHOW( q_conv[ i ] );
        fqtos( &q_conv[ i ], &s ); printf( " fqtos " ); SHOW( s );
        fqtod( &q_conv[ i ], &d ); printf( " fqtod " ); SHOW( d );
        fqtoi( &q_conv[ i ], &s ); printf( " fqtoi %d\n", (int32_t) s.w[ 0 ] );
    }

    printf( "tfpnan completed with great success\n" );
    return 0;
} //main

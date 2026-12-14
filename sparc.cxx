// Emulates a sparc v8 cpu. No supervisor support.
// August 24, 2025 by David Lee
// these instuctions don't exist on sparc v7: umul, umulcc, smul, smulcc, udiv, udivcc, sdiv, sdivcc
// quad floating point: sparc v7 implemented 80-bit fp. sparc v8 implemented 128-bit fp.
//                      Both were implemented in software (the cpu trapped on these instructions).
//                      This emulator implements the 128-bit sparc v8 instructions with the bundled
//                      Berkeley SoftFloat (third_party/softfloat) on every host and compiler, so
//                      results are correctly rounded and identical everywhere. See sparc.hxx.

#include <stdint.h>
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include <cmath>

#include <djltrace.hxx>
#include "sparc.hxx"

static uint32_t g_State = 0; // 32 instead of 8 bits is faster with the msft compiler

const uint32_t stateTraceInstructions = 1;
const uint32_t stateEndEmulation = 2;

bool Sparc::trace_instructions( bool t )
{
    bool previous = ( 0 != ( g_State & stateTraceInstructions ) );
    if ( t )
        g_State |= stateTraceInstructions;
    else
        g_State &= ~stateTraceInstructions;
    return previous;
} //trace_instructions

void Sparc::end_emulation() { g_State |= stateEndEmulation; }

static inline bool sign32( uint32_t l )
{
    return( 0 != ( 0x80000000 & l ) );
} //sign32

const char * Sparc::render_flags()
{
    static char flags[ 5 ] = { 0 };
    flags[ 0 ] = flag_n() ? 'N' : 'n';
    flags[ 1 ] = flag_z() ? 'Z' : 'z';
    flags[ 2 ] = flag_v() ? 'V' : 'v';
    flags[ 3 ] = flag_c() ? 'C' : 'c';
    return flags;
} //render_flags

const uint32_t fccE = 0;   // equal
const uint32_t fccL = 1;   // less than
const uint32_t fccG = 2;   // greater than
const uint32_t fccU = 3;   // unordered

static const char fcc_flags[] = { 'E', 'L', 'G', 'U' };

const char Sparc::render_fflag()
{
    assert( get_fcc() < _countof( fcc_flags ) );
    return fcc_flags[ get_fcc() ];
} //render_fflag

static const char * freg_strings[ 32 ] =
{
    "f0",  "f1",  "f2",  "f3",  "f4",  "f5",  "f6",  "f7",
    "f8",  "f9",  "f10", "f11", "f12", "f13", "f14", "f15",
    "f16", "f17", "f18", "f19", "f20", "f21", "f22", "f23",
    "f24", "f25", "f26", "f27", "f28", "f29", "f30", "f31"
};

static const char * fregstr( uint32_t r )
{
    assert( r < 32 );
    return freg_strings[ r ];
} //fregstr

static const char * reg_strings[ 32 ] =
{
    "g0", "g1", "g2", "g3", "g4", "g5", "g6", "g7",
    "o0", "o1", "o2", "o3", "o4", "o5", "sp", "o7",
    "l0", "l1", "l2", "l3", "l4", "l5", "l6", "l7",
    "i0", "i1", "i2", "i3", "i4", "i5", "fp", "i7"
};

static const char * regstr( uint32_t r )
{
    assert( r < 32 );
    return reg_strings[ r ];
} //regstr

#ifdef _WIN32
__declspec(noinline)
#endif
void Sparc::unhandled()
{
    printf( "unhandled opcode %x\n", opcode );
    tracer.Trace( "unhandled opcode %x\n", opcode );
    emulator_hard_termination( *this, "opcode not handled:", opcode ); // there won't be a a handler for gcc apps so terminate
} //unhandled

const char * condition_strings[ 16 ] = { "n", "e", "le", "l", "leu", "cs", "neg", "vs", "a", "ne", "g", "ge", "gu", "cc", "pos", "vc" };

inline const char * Sparc::condition_string( uint32_t cond )
{
    assert( cond <= _countof( condition_strings ) );
    return condition_strings[ cond ];
} //condition_string

bool Sparc::check_condition( uint32_t cond )
{
    switch( cond )
    {
        case 0: return false;                                      // never
        case 1: return flag_z();                                   // equal
        case 2: return ( flag_z() || ( flag_n() ^ flag_v() ) );    // less or equal
        case 3: return ( flag_n() ^ flag_v() );                    // less
        case 4: return ( flag_c() || flag_z() );                   // less or equal unsigned
        case 5: return flag_c();                                   // carry set
        case 6: return flag_n();                                   // negative
        case 7: return flag_v();                                   // overflow set
        case 8: return true;                                       // always
        case 9: return !flag_z();                                  // not equal
        case 10: return ! ( flag_z() || ( flag_n() ^ flag_v() ) ); // greater
        case 11: return ! ( flag_n() ^ flag_v() );                 // greater or equal
        case 12: return ! ( flag_c() || flag_z() );                // greater unsigned
        case 13: return !flag_c();                                 // carry clear == greater than or equal unsigned
        case 14: return !flag_n();                                 // positive
        case 15: return !flag_v();                                 // overflow clear
        default: unhandled(); assume_false;
    }
} //check_condition

const char * fcondition_strings[ 16 ] = { "n", "ne", "lg", "ul", "l", "ug", "g", "u", "a", "e", "ue", "ge", "uge", "le", "ule", "o" };

inline const char * Sparc::fcondition_string( uint32_t cond )
{
    assert( cond <= _countof( fcondition_strings ) );
    return fcondition_strings[ cond ];
} //fcondition_string

bool Sparc::check_fcondition( uint32_t cond )
{
    uint32_t fcc = get_fcc();
    switch( cond ) // note that the floating point and integer conditions are quite different!
    {
        case 0: return false;                           // never
        case 1: return ( fccE != fcc );                 // not equal
        case 2: return ( fccL == fcc || fccG == fcc );  // less or greater
        case 3: return ( fccU == fcc || fccL == fcc );  // unordered or less
        case 4: return ( fccL == fcc );                 // less
        case 5: return ( fccU == fcc || fccG == fcc );  // unordered or greater
        case 6: return ( fccG == fcc );                 // greater
        case 7: return ( fccU == fcc );                 // unordered
        case 8: return true;                            // always
        case 9: return ( fccE == fcc );                 // equal
        case 10: return ( fccU == fcc || fccE == fcc ); // unordered or equal
        case 11: return ( fccG == fcc || fccE == fcc ); // greater or equal
        case 12: return ( fccL != fcc );                // unordered or greater or equal
        case 13: return ( fccL == fcc || fccE == fcc ); // less or equal
        case 14: return ( fccG != fcc );                // unordered or less or equal
        case 15: return ( fccU != fcc );                // ordered
        default: unhandled(); assume_false;
    }
} //check_fcondition

void Sparc::trace_canonical( const char * instruction, bool shift )
{
    uint32_t rd = opbits( 25, 5 );
    uint32_t rs1 = opbits( 14, 5 );
    if ( opbit( 13 ) ) // immediate
    {
        int32_t simm13 = sign_extend( opcode, 12 );
        if ( shift )
            simm13 &= 0x1f;
        tracer.Trace( "%s %s, %#x, %s\n", instruction, regstr( rs1 ), simm13, regstr( rd ) );
    }
    else
    {
        uint32_t rs2 = opbits( 0, 5 );
        tracer.Trace( "%s %s, %s, %s\n", instruction, regstr( rs1 ), regstr( rs2 ), regstr( rd ) );
    }
} //trace_canonical

void Sparc::trace_ld_canonical( const char * instruction, bool fp )
{
    uint32_t rd = opbits( 25, 5 );
    uint32_t rs1 = opbits( 14, 5 );
    const char * dest = fp ? fregstr( rd ) : regstr( rd );
    if ( opbit( 13 ) ) // immediate
    {
        int32_t simm13 = sign_extend( opcode, 12 );
        tracer.Trace( "%s [%s + %#x], %s\n", instruction, regstr( rs1 ), simm13, dest );
    }
    else
    {
        uint32_t rs2 = opbits( 0, 5 );
        if ( 0 == rs2 )
            tracer.Trace( "%s [%s], %s\n", instruction, regstr( rs1 ), dest );
        else
            tracer.Trace( "%s [%s + %s], %s\n", instruction, regstr( rs1 ), regstr( rs2 ), dest );
    }
} //trace_ld_canonical

void Sparc::trace_st_canonical( const char * instruction, bool fp )
{
    uint32_t rd = opbits( 25, 5 );
    uint32_t rs1 = opbits( 14, 5 );
    const char * dest = fp ? fregstr( rd ) : regstr( rd );
    if ( opbit( 13 ) ) // immediate
    {
        int32_t simm13 = sign_extend( opcode, 12 );
        tracer.Trace( "%s %s, [%s + %#x]\n", instruction, dest, regstr( rs1 ), simm13 );
    }
    else
    {
        uint32_t rs2 = opbits( 0, 5 );
        if ( 0 == rs2 )
            tracer.Trace( "%s %s, [%s]\n", instruction, dest, regstr( rs1 ) );
        else
            tracer.Trace( "%s %s, [%s + %s]\n", instruction, dest, regstr( rs1 ), regstr( rs2 ) );
    }
} //trace_st_canonical

void Sparc::trace_state()
{
    //tracer.TraceBinaryData( getmem( 0x10500 ), 16, 4 );

    static const char * previous_symbol = 0;
    uint32_t offset;
    const char * symbol_name = emulator_symbol_lookup( pc, offset );
    if ( symbol_name == previous_symbol )
        symbol_name = "";
    else
        previous_symbol = symbol_name; // the symbol changed, so trace the new one

    char symbol_offset[40];
    symbol_offset[ 0 ] = 0;

    if ( 0 != symbol_name[ 0 ] )
    {
        if ( 0 != offset )
            snprintf( symbol_offset, _countof( symbol_offset ), " + %x", offset );
        strcat( symbol_offset, "\n            " );
    }

    static char acregs[ 32 * 16 + 10 ]; // way too much.
    acregs[ 0 ] = 0;
    int len = 0;
    for ( int r = 0; r < 32; r++ )
        if ( 0 != Sparc_reg( r ) )
            len += snprintf( & acregs[ len ], 16, "%s:%x ", regstr( r ), Sparc_reg( r ) );

    if ( 0 != y )
        len += snprintf( & acregs[ len ], 16, "y:%x ", y );

    tracer.Trace( "pc %8x %s%sop %8x %s %c c:%u w:%x %s=> ", pc, symbol_name, symbol_offset, opcode, render_flags(), render_fflag(), get_cwp(), wim, acregs );

    uint32_t op = opbits( 30, 2 );
    if ( 0 == op ) // format 2: sethi & branches ( Bicc, FBfcc, CBccc )
    {
        uint32_t op2 = opbits( 22, 3 );
        uint32_t imm22 = opbits( 0, 22 );
        int32_t disp22 = sign_extend( imm22, 21 );
        uint32_t a = opbit( 29 );
        uint32_t cond = opbits( 25, 4 );

        if ( 0 == op2 ) // unimp
            tracer.Trace( "unimp\n" );
        else if ( 2 == op2 ) // Bicc
            tracer.Trace( "b%s%s %#x # %#lx\n", condition_string( cond ), a ? ",a" : "", (uint32_t) disp22 << 2, pc + ( (uint32_t) disp22 << 2 ) );
        else if ( 4 == op2 ) // sethi
        {
            uint32_t rd = opbits( 25, 5 );
            if ( 0 == rd && 0 == imm22 )
                tracer.Trace( "nop\n" );
            else
                tracer.Trace( "sethi %#x, %s\n", imm22, regstr( rd ) );
        }
        else if ( 6 == op2 ) // FBfcc
            tracer.Trace( "fb%s%s %#x # %#lx\n", fcondition_string( cond ), a ? ",a" : "", (uint32_t) disp22 << 2, pc + ( (uint32_t) disp22 << 2 ) );
        else if ( 7 == op2 ) // CBccc. There is no coprocessor
            tracer.Trace( "cb%s%s %#x\n", condition_string( cond ), a ? ",a" : "", (uint32_t) disp22 << 2 );
        else
            unhandled();
    }
    else if ( 1 == op ) // format 1. call
    {
        int32_t disp30 = sign_extend( opcode, 29 );
        tracer.Trace( "call %#x\n", 4 * disp30 );
    }
    else // format 3: op=2/3. remaining instructions
    {
        uint32_t rd = opbits( 25, 5 );
        uint32_t op3 = opbits( 19, 6 );
        uint32_t rs1 = opbits( 14, 5 );
        uint32_t i = opbit( 13 );
        uint32_t rs2 =  opbits( 0, 5 );
        int32_t simm13 = sign_extend( opcode, 12 );

        if ( 2 == op ) // arithmetic, logical, shift, and remaining
        {
            switch( op3 )
            {
                case 0: { trace_canonical( "add" ); break; }
                case 1: { trace_canonical( "and" ); break; }
                case 2:
                {
                    if ( 0 == rs1 )
                        if ( i )
                            if ( 0 == simm13 )
                                tracer.Trace( "clr %s\n", regstr( rd ) );
                            else
                                tracer.Trace( "mov %#x, %s\n", simm13, regstr( rd ) );
                        else
                            tracer.Trace( "mov %s, %s\n", regstr( rs2 ), regstr( rd ) );
                    else
                        trace_canonical( "or" );
                    break;
                }
                case 3: { trace_canonical( "xor" ); break; }
                case 4: { trace_canonical( "sub" ); break; }
                case 5: { trace_canonical( "andn" ); break; }
                case 6: { trace_canonical( "orn" ); break; }
                case 7: { trace_canonical( "xnor" ); break; }
                case 8: { trace_canonical( "addx" ); break; }
                case 0xa: { trace_canonical( "umul" ); break; }
                case 0xb: { trace_canonical( "smul" ); break; }
                case 0xc: { trace_canonical( "subx" ); break; }
                case 0xe: { trace_canonical( "udiv" ); break; }
                case 0xf: { trace_canonical( "sdiv" ); break; }
                case 0x10: { trace_canonical( "addcc" ); break; }
                case 0x11: { trace_canonical( "andcc" ); break; }
                case 0x12: // orcc
                {
                    if ( 0 == rs1 && 0 == rd && !i )
                        tracer.Trace( "tst %s\n", regstr( rs2 ) );
                    else if ( 0 == rs2 && 0 == rd && !i )
                        tracer.Trace( "tst %s\n", regstr( rs1 ) );
                    else
                        trace_canonical( "orcc" );
                    break;
                }
                case 0x13: { trace_canonical( "xorcc" ); break; }
                case 0x14:
                {
                    if ( 0 == rd )
                        if ( i )
                            tracer.Trace( "cmp %s, %#x\n", regstr( rs1 ), simm13 );
                        else
                            tracer.Trace( "cmp %s, %s\n", regstr( rs1 ), regstr( rs2 ) );
                    else
                        trace_canonical( "subcc" );
                    break;
                }
                case 0x15: { trace_canonical( "andncc" ); break; }
                case 0x16: { trace_canonical( "orncc" ); break; }
                case 0x17: { trace_canonical( "xnorcc" ); break; }
                case 0x18: { trace_canonical( "addxcc" ); break; }
                case 0x1a: { trace_canonical( "umulcc" ); break; }
                case 0x1b: { trace_canonical( "smulcc" ); break; }
                case 0x1c: { trace_canonical( "subxcc" ); break; }
                case 0x1e: { trace_canonical( "udivcc" ); break; }
                case 0x1f: { trace_canonical( "sdivcc" ); break; }
                case 0x20: { trace_canonical( "taddcc" ); break; }
                case 0x21: { trace_canonical( "tsubcc" ); break; }
                case 0x22: { trace_canonical( "taddcctv" ); break; }
                case 0x23: { trace_canonical( "tsubcctv" ); break; }
                case 0x24: { trace_canonical( "mulscc" ); break; }
                case 0x25: { trace_canonical( "sll", true ); break; }
                case 0x26: { trace_canonical( "srl", true ); break; }
                case 0x27: { trace_canonical( "sra", true ); break; }
                case 0x28: // rdy
                {
                    if ( 0 == rs1 ) // rdy
                        tracer.Trace( "rd y, %s\n", regstr( rd ) );
                    else if ( 0xf == rs1 ) // stbar
                        tracer.Trace( "stbar\n" );
                    else
                        unhandled();
                    break;
                }
                case 0x30: // wry, wrasr, wrpsr, wrwim, wrtbr
                {
                    if ( 0 == rd ) // wry
                        if ( i )
                            tracer.Trace( "wr %#x ^ %s, y\n", simm13, regstr( rs1 ) );
                        else
                            tracer.Trace( "wr %s ^ %s, y\n", regstr( rs1 ), regstr( rs2 ) );
                    else
                        unhandled();
                    break;
                }
                case 0x34:
                {
                    uint32_t opf = opbits( 5, 9 );
                    switch( opf )
                    {
                        case 1: tracer.Trace( "fmovs %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 5: tracer.Trace( "fnegs %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 9: tracer.Trace( "fabss %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x29: tracer.Trace( "fsqrts %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x2a: tracer.Trace( "fsqrtd %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x2b: tracer.Trace( "fsqrtq %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x41: tracer.Trace( "fadds %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x42: tracer.Trace( "faddd %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x43: tracer.Trace( "faddq %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x45: tracer.Trace( "fsubs %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x46: tracer.Trace( "fsubd %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x47: tracer.Trace( "fsubq %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x49: tracer.Trace( "fmuls %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x4a: tracer.Trace( "fmuld %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x4b: tracer.Trace( "fmulq %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x4d: tracer.Trace( "fdivs %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x4e: tracer.Trace( "fdivd %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x4f: tracer.Trace( "fdivq %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x69: tracer.Trace( "fsmuld %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0x6e: tracer.Trace( "fdmulq %s, %s, %s\n", fregstr( rs1 ), fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xc4: tracer.Trace( "fitos %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xc6: tracer.Trace( "fdtos %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xc7: tracer.Trace( "fqtos %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xc8: tracer.Trace( "fitod %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xc9: tracer.Trace( "fstod %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xcb: tracer.Trace( "fqtod %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xcc: tracer.Trace( "fitoq %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xcd: tracer.Trace( "fstoq %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xce: tracer.Trace( "fdtoq %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xd1: tracer.Trace( "fstoi %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xd2: tracer.Trace( "fdtoi %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        case 0xd3: tracer.Trace( "fqtoi %s, %s\n", fregstr( rs2 ), fregstr( rd ) ); break;
                        default: unhandled();
                    }
                    break;
                }
                case 0x35: // fcmps, fcpmd, fpmpq and exception variants
                {
                    uint32_t opf = opbits( 5, 9 );
                    switch( opf )
                    {
                        case 0x51: tracer.Trace( "fcmps %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        case 0x52: tracer.Trace( "fcmpd %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        case 0x53: tracer.Trace( "fcmpq %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        case 0x55: tracer.Trace( "fcmpes %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        case 0x56: tracer.Trace( "fcmped %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        case 0x57: tracer.Trace( "fcmpeq %s, %s\n", fregstr( rs1 ), fregstr( rs2 ) ); break;
                        default: unhandled();
                    }
                    break;
                }
                case 0x38: // jmpl
                {
                    if ( 0 == rd )
                        if ( i && 8 == simm13 )
                            if ( 31 == rs1 )
                                tracer.Trace( "ret\n" );
                            else if ( 15 == rs1 )
                                tracer.Trace( "retl\n" );
                            else
                                trace_canonical( "jmpl" );
                        else
                            if ( i )
                                tracer.Trace( "jmp %s + %d\n", regstr( rs1 ), simm13 );
                            else
                                tracer.Trace( "jmp %s + %s\n", regstr( rs1 ), regstr( rs2 ) );
                    else if ( 15 == rd )
                        if ( i )
                            tracer.Trace( "call %s + %d\n", regstr( rs1 ), simm13 );
                        else if ( 0 == rs2 )
                            tracer.Trace( "call %s\n", regstr( rs1 ) );
                        else
                            tracer.Trace( "call %s + %s\n", regstr( rs1 ), regstr( rs2 ) );
                    else
                        trace_canonical( "jmpl" );
                    break;
                }
                case 0x3a: // tcc
                {
                    uint32_t cond = opbits( 25, 4 );
                    if ( i )
                        tracer.Trace( "t%s %#x, %s\n", condition_string( cond ), opbits( 0, 7 ), regstr( rs1 ) ); // imm7, not simm13
                    else
                        tracer.Trace( "t%s %s, %s\n", condition_string( cond ), regstr( rs1 ), regstr( rs2 ) );
                    break;
                }
                case 0x3b: // flush
                {
                    if ( i )
                        tracer.Trace( "flush %s + %d\n", regstr( rs1 ), simm13 );
                    else
                        tracer.Trace( "flush %s + %s\n", regstr( rs1 ), regstr( rs2 ) );
                    break;
                }
                case 0x3c: { trace_canonical( "save" ); break; }// save
                case 0x3d: { trace_canonical( "restore" ); break; }// restore
                default:
                {
                    tracer.Trace( "op %d, rd %d, op3 %#x, rs1 %d, rs2 %d, i %d\n", op, rd, op3, rs1, rs2, i );
                    unhandled();
                }
            }
        }
        else // 3 == op. memory
        {
            assert( 3 == op );
            switch( op3 )
            {
                case 0: { trace_ld_canonical( "ld" ); break; }
                case 1: { trace_ld_canonical( "ldub" ); break; }
                case 2: { trace_ld_canonical( "lduh" ); break; }
                case 3: { trace_ld_canonical( "ldd" ); break; }
                case 4: { trace_st_canonical( "st" ); break; }
                case 5: { trace_st_canonical( "stb" ); break; }
                case 6: { trace_st_canonical( "sth" ); break; }
                case 7: { trace_st_canonical( "std" ); break; }
                case 9: { trace_ld_canonical( "ldsb" ); break; }
                case 0xa: { trace_ld_canonical( "ldsh" ); break; }
                case 0xd: { trace_ld_canonical( "ldstub" ); break; }
                case 0xf: { trace_ld_canonical( "swap" ); break; }
                case 0x20: { trace_ld_canonical( "ldf", true ); break; }
                case 0x21: // ldfsr
                {
                    if ( i )
                        tracer.Trace( "ld [%s + %#x], fsr\n", regstr( rs1 ), simm13 );
                    else
                        tracer.Trace( "ld [%s + %s], fsr\n", regstr( rs1 ), regstr( rs2 ) );
                    break;
                }
                case 0x23: { trace_ld_canonical( "lddf", true ); break; }
                case 0x24: { trace_st_canonical( "stf", true ); break; }
                case 0x25: // stfsr
                {
                    if ( i )
                        tracer.Trace( "st fsr, [%s + %#x]\n", regstr( rs1 ), simm13 );
                    else
                        tracer.Trace( "st fsr, [%s + %s]\n", regstr( rs1 ), regstr( rs2 ) );
                    break;
                }
                case 0x27: { trace_st_canonical( "stdf", true ); break; }
                default:
                {
                    tracer.Trace( "op 3 op %d, rd %d, op3 %#x, rs1 %d, rs2 %d, i %d\n", op, rd, op3, rs1, rs2, i );
                    unhandled();
                }
            }
        }
    }
} //trace_state

static const char * sparc_traps[] =
{
  /*  0 */  0, "instruction_access_exception", "illegal_instruction", "privileged_instruction", "fp_disabled", "window_overflow", "window_underflow", "mem_address_not_aligned",
  /*  8 */  "fp_exception", "data_access_exception", "tag_overflow", "watchpoint_detected", 0, 0, 0, 0,
  /* 10 */  0, 0, 0, 0, 0, 0, 0, 0,
  /* 18 */  0, 0, 0, 0, 0, 0, 0, 0,
  /* 20 */  "r_register_access_error", "instruction_access_error", 0, 0, "cp_disabled", "unimplemented_FLUSH", 0, 0,
  /* 28 */  "cp_exception", "data_access_error", "division_by_zero", "data_store_error", "data_access_MMU_miss", 0, 0, 0,
  /* 30 */  0, 0, 0, 0, 0, 0, 0, 0,
  /* 38 */  0, 0, 0, 0, "instruction_access_MMU_miss", 0, 0, 0,
};

static const char * sparc_trap_name( uint32_t trap )
{
    const char * name = 0;
    if ( trap < _countof( sparc_traps ) )
        name = sparc_traps[ trap ];
    if ( 0 == name )
    {
        static char name_buf[ 40 ];
        name_buf[ 0 ] = 0;
        if ( trap >= 0x11 && trap <= 0x1f )
            snprintf( name_buf, _countof( name_buf ), "interrupt_level_%u", trap );
        else if ( 0x82 == trap )
            strcpy( name_buf, "sparc v7 software divide by zero" );
        else if ( 0x83 == trap )
            strcpy( name_buf, "register window flush" );
        else if ( 0x90 == trap )
            strcpy( name_buf, "linux syscall" );
        else
            strcpy( name_buf, "unknown" );

        return name_buf;
    }

    return name;
} //sparc_trap_name

void Sparc::handle_trap( uint32_t trap )
{
    assert( trap < 256 );
    tbr &= ~ ( 255 << 4 );  // clear the old trap address
    tbr |= ( trap << 4 );   // set the new trap address

    if ( g_State & stateTraceInstructions )
        tracer.Trace( "handle_trap %#x %s, tbr %#x\n", trap, sparc_trap_name( trap), tbr );

    if ( !is_address_valid( tbr ) || ( 0 == getui32( tbr ) ) ) // if no trap handler is installed, special-case some conditions for the emulator
    {
        switch( trap )
        {
            case 5:     // overflow trap from a save instruction. could also be written in sparc assembly and installed with a trap handler.
            {
                emulator_invoke_sparc_trap5( *this );
                return;
            }
            case 6:     // underflow trap from a restore instruction.
            {
                emulator_invoke_sparc_trap6( *this );
                return;
            }
            case 8:     // fp_exception. the gnu compiler generates FCMPEx instructions with no trap handler installed. Ignore those traps.
            case 0x2a:  // division_by_zero. ignore for now
            case 0x82:  // sparc v7 software integer divide by zero. ignore for now
                return;
            case 0x83:  // Linux flush register windows (ta 3)
            {
                // GCC's unwinder walks and edits the saved frames in guest memory.
                uint32_t original = get_cwp();
                uint32_t window = next_restore_cwp( original );
                for ( uint32_t count = 0; count < NWINDOWS - 1; ++count )
                {
                    if ( wim & ( 1u << window ) )
                        break;
                    set_cwp( window );
                    spill_window();
                    window = next_restore_cwp( window );
                }
                set_cwp( original );
                // Reload callers from memory on restore, including unwinder edits.
                wim = 1u << next_restore_cwp( original );
                return;
            }
            case 0x90:  // linux syscall
            {
                emulator_invoke_svc( *this );
                return;
            }
            default:
                emulator_hard_termination( *this, "no handler installed for trap ", trap );
        }
    }

    psr &= ~ ( 1 << 5 ); // set Enable Traps ET to 0
    uint32_t supervisor = get_bit32( psr, 7 );
    psr &= ~ ( 1 << 6 ); // clear previous supervisor PS
    psr |= ( supervisor << 6 ); // set previous supervisor PS if needed
    psr |= ( 1 << 7 ); // enable supervisor bit

    set_cwp( next_save_cwp( get_cwp() ) );
    Sparc_reg( 17 ) = pc;      // overwrite the record regardless of its state
    Sparc_reg( 18 ) = npc;
    npc = tbr;
} //handle_trap

// NaN handling per the SPARC V8 manual, Appendix N "SPARC IEEE 754 Implementation Recommendations".
// Hosts differ from SPARC (and from each other) in the NaN an invalid operation creates and in which
// NaN operand propagates, so NaNs are handled here at the bit level rather than left to the host:
//   - an invalid operation with no NaN operand, such as sqrt( -1.0 ) or 0.0 / 0.0, produces the
//     default NaN: sign 0, exponent all 1s, fraction all 1s (0x7fffffff for single precision).
//   - a single NaN operand propagates. A signaling NaN has its quiet bit set first.
//   - with two NaN operands a signaling NaN wins over a quiet NaN, and rs2 wins over rs1 when
//     both are signaling or both are quiet.
//   - converting a NaN to another floating point format keeps the sign and the most significant
//     fraction bits and sets the quiet bit.

namespace SparcNaN
{
    template <typename T> struct Bits;

    template <> struct Bits<float>
    {
        static uint32_t get( float f ) { uint32_t u; memcpy( &u, &f, sizeof( u ) ); return u; }
        static float put( uint32_t u ) { float f; memcpy( &f, &u, sizeof( f ) ); return f; }

        static bool is_nan( float f ) { uint32_t u = get( f ); return ( 0x7f800000 == ( u & 0x7f800000 ) ) && ( 0 != ( u & 0x007fffff ) ); }
        static bool is_inf( float f ) { return 0x7f800000 == ( get( f ) & 0x7fffffff ); }
        static bool is_signaling( float f ) { return is_nan( f ) && ( 0 == ( get( f ) & 0x00400000 ) ); }
        static bool sign( float f ) { return 0 != ( get( f ) >> 31 ); }
        static float quiet( float f ) { return put( get( f ) | 0x00400000 ); }
        static float default_nan() { return put( 0x7fffffff ); }

        // fraction left-aligned in 64 bits, for converting NaNs between formats
        static uint64_t fraction( float f ) { return ( (uint64_t) ( get( f ) & 0x007fffff ) ) << 41; }
        static float make_nan( bool s, uint64_t frac ) { return put( ( s ? 0x80000000 : 0 ) | 0x7fc00000 | (uint32_t) ( frac >> 41 ) ); }
    }; //Bits<float>

    template <> struct Bits<double>
    {
        static uint64_t get( double d ) { uint64_t u; memcpy( &u, &d, sizeof( u ) ); return u; }
        static double put( uint64_t u ) { double d; memcpy( &d, &u, sizeof( d ) ); return d; }

        static bool is_nan( double d ) { uint64_t u = get( d ); return ( 0x7ff0000000000000ull == ( u & 0x7ff0000000000000ull ) ) && ( 0 != ( u & 0x000fffffffffffffull ) ); }
        static bool is_inf( double d ) { return 0x7ff0000000000000ull == ( get( d ) & 0x7fffffffffffffffull ); }
        static bool is_signaling( double d ) { return is_nan( d ) && ( 0 == ( get( d ) & 0x0008000000000000ull ) ); }
        static bool sign( double d ) { return 0 != ( get( d ) >> 63 ); }
        static double quiet( double d ) { return put( get( d ) | 0x0008000000000000ull ); }
        static double default_nan() { return put( 0x7fffffffffffffffull ); }

        static uint64_t fraction( double d ) { return ( get( d ) & 0x000fffffffffffffull ) << 12; }
        static double make_nan( bool s, uint64_t frac ) { return put( ( s ? 0x8000000000000000ull : 0 ) | 0x7ff8000000000000ull | ( frac >> 12 ) ); }
    }; //Bits<double>

#if HAS_QUADFP_PRECISION

    template <> struct Bits<quadfp_t> // IEEE binary128: sign, 15-bit exponent, 112-bit fraction
    {
        struct parts { uint64_t hi, lo; }; // hi holds the sign, exponent, and top 48 fraction bits

        static parts get( quadfp_t q )
        {
            uint64_t w[ 2 ];
            memcpy( w, &q, sizeof( w ) );
            #ifdef TARGET_BIG_ENDIAN
                return { w[ 0 ], w[ 1 ] };
            #else
                return { w[ 1 ], w[ 0 ] };
            #endif
        } //get

        static quadfp_t put( parts p )
        {
            #ifdef TARGET_BIG_ENDIAN
                uint64_t w[ 2 ] = { p.hi, p.lo };
            #else
                uint64_t w[ 2 ] = { p.lo, p.hi };
            #endif
            quadfp_t q;
            memcpy( &q, w, sizeof( q ) );
            return q;
        } //put

        static bool is_nan( quadfp_t q )
        {
            parts p = get( q );
            return ( 0x7fff000000000000ull == ( p.hi & 0x7fff000000000000ull ) ) && ( ( 0 != ( p.hi & 0x0000ffffffffffffull ) ) || ( 0 != p.lo ) );
        } //is_nan

        static bool is_inf( quadfp_t q ) { parts p = get( q ); return ( 0x7fff000000000000ull == ( p.hi & 0x7fffffffffffffffull ) ) && ( 0 == p.lo ); }
        static bool is_signaling( quadfp_t q ) { return is_nan( q ) && ( 0 == ( get( q ).hi & 0x0000800000000000ull ) ); }
        static bool sign( quadfp_t q ) { return 0 != ( get( q ).hi >> 63 ); }
        static quadfp_t quiet( quadfp_t q ) { parts p = get( q ); p.hi |= 0x0000800000000000ull; return put( p ); }
        static quadfp_t default_nan() { return put( { 0x7fffffffffffffffull, 0xffffffffffffffffull } ); }

        static uint64_t fraction( quadfp_t q ) { parts p = get( q ); return ( ( p.hi & 0x0000ffffffffffffull ) << 16 ) | ( p.lo >> 48 ); }

        static quadfp_t make_nan( bool s, uint64_t frac )
        {
            return put( { ( s ? 0x8000000000000000ull : 0 ) | 0x7fff800000000000ull | ( frac >> 16 ), frac << 48 } );
        } //make_nan
    }; //Bits<quadfp_t>

#else // quadfp_t isn't binary128 here (see sparc.hxx), so treat it like a double. q instructions are known to be wrong

    template <> struct Bits<quadfp_t>
    {
        static bool is_nan( quadfp_t q ) { return Bits<double>::is_nan( (double) q ); }
        static bool is_inf( quadfp_t q ) { return Bits<double>::is_inf( (double) q ); }
        static bool is_signaling( quadfp_t q ) { return Bits<double>::is_signaling( (double) q ); }
        static bool sign( quadfp_t q ) { return Bits<double>::sign( (double) q ); }
        static quadfp_t quiet( quadfp_t q ) { return (quadfp_t) Bits<double>::quiet( (double) q ); }
        static quadfp_t default_nan() { return (quadfp_t) Bits<double>::default_nan(); }
        static uint64_t fraction( quadfp_t q ) { return Bits<double>::fraction( (double) q ); }
        static quadfp_t make_nan( bool s, uint64_t frac ) { return (quadfp_t) Bits<double>::make_nan( s, frac ); }
    }; //Bits<quadfp_t>

#endif

    // if either operand is a NaN, set result to the NaN SPARC produces and return true. a is rs1 and b is rs2

    template <typename T> inline bool propagate( T a, T b, T & result )
    {
        using B = Bits<T>;
        if ( B::is_signaling( b ) )
            result = B::quiet( b );
        else if ( B::is_signaling( a ) )
            result = B::quiet( a );
        else if ( B::is_nan( b ) )
            result = b;
        else if ( B::is_nan( a ) )
            result = a;
        else
            return false;
        return true;
    } //propagate

    template <typename T> inline bool propagate( T a, T & result )
    {
        if ( !Bits<T>::is_nan( a ) )
            return false;
        result = Bits<T>::quiet( a );
        return true;
    } //propagate

    template <typename To, typename From> inline To convert( From v )
    {
        if ( Bits<From>::is_nan( v ) )
            return Bits<To>::make_nan( Bits<From>::sign( v ), Bits<From>::fraction( v ) );
        return (To) v;
    } //convert
} //SparcNaN

template <typename T> inline uint32_t Sparc::compare_floating( T a, T b, bool NaN_trap )
{
#if 0
    uint8_t * pa = (uint8_t *) &a;
    uint8_t * pb = (uint8_t *) &b;
    for ( int i = 0; i < sizeof( T ); i++ )
    {
        tracer.Trace( "pa[ %u ] = %#x\n", i, pa[ i ] );
        tracer.Trace( "pb[ %u ] = %#x\n", i, pb[ i ] );
    }

    tracer.Trace( "a as double %lf, b as double %lf\n", (double) a, (double) b );
#endif

    using B = SparcNaN::Bits<T>;

    bool anan = B::is_nan( a );
    bool bnan = B::is_nan( b );

    if ( ( NaN_trap && ( anan || bnan ) ) || ( B::is_signaling( a ) || B::is_signaling( b ) ) )
    {
        handle_trap( 8 );
        return fccU;
    }

    if ( a == b )
        return fccE;
    if ( a < b )
        return fccL;
    if ( a > b )
        return fccG;

    return fccU;
} //compare_floating

void Sparc::trace_fregs()
{
    if ( g_State & stateTraceInstructions )
    {
        for ( uint32_t r = 0; r < 32; r++ )
        {
            if ( 0.0 != fregs[ r ] )
                tracer.Trace( "freg[%u] = %f / %#x\n", r, fregs[ r ], * (uint32_t *) & fregs[ r ] );
            if ( ( 0 == ( r & 1 ) ) )
            {
                double d = get_dreg( r );
                if ( 0.0 != d )
                    tracer.Trace( "dreg[%u] = %lf / %#llx\n", r, d, * (uint64_t *) & d );
            }

            #if HAS_QUADFP_PRECISION
                if ( ( 0 == ( r & 3 ) ) )
                {
                    quadfp_t q = get_qreg( r );
                    if ( ! ( quadfp_t( 0 ) == q ) )
                    {
                        char buffer[ 128 ];
                        #if USE_QUADMATH
                            quadmath_snprintf( buffer, sizeof( buffer ), "%.30Qe", q );
                        #else
                            // quadfp_t is SoftFloat binary128, not long double: show its bits and nearest double.
                            auto bits = SparcNaN::Bits<quadfp_t>::get( q );
                            snprintf( buffer, sizeof( buffer ), "0x%016llx%016llx (~%.17g)",
                                      (unsigned long long) bits.hi, (unsigned long long) bits.lo, (double) q );
                        #endif
                        tracer.Trace( "qreg[%u] = %s\n", r, buffer );
                    }
                }
            #endif
        }
    }
} //trace_fregs

// a is rs1 and b is rs2. NaN operands and invalid operations are handled per SparcNaN above;
// everything else uses the IEEE 754 arithmetic of the host or the quad-precision backend.

template <typename T> T do_fadd( T a, T b )
{
    using B = SparcNaN::Bits<T>;
    T r;
    if ( SparcNaN::propagate( a, b, r ) )
        return r;
    if ( B::is_inf( a ) && B::is_inf( b ) && ( B::sign( a ) != B::sign( b ) ) )
        return B::default_nan(); // inf + -inf
    return a + b;
} //do_fadd

template <typename T> T do_fsub( T a, T b )
{
    using B = SparcNaN::Bits<T>;
    T r;
    if ( SparcNaN::propagate( a, b, r ) )
        return r;
    if ( B::is_inf( a ) && B::is_inf( b ) && ( B::sign( a ) == B::sign( b ) ) )
        return B::default_nan(); // inf - inf
    return a - b;
} //do_fsub

template <typename T> T do_fmul( T a, T b )
{
    using B = SparcNaN::Bits<T>;
    T r;
    if ( SparcNaN::propagate( a, b, r ) )
        return r;
    if ( ( B::is_inf( a ) && ( (T) 0.0 == b ) ) || ( ( (T) 0.0 == a ) && B::is_inf( b ) ) )
        return B::default_nan(); // inf * 0
    return a * b;
} //do_fmul

template <typename T> T do_fdiv( T a, T b )
{
    using B = SparcNaN::Bits<T>;
    T r;
    if ( SparcNaN::propagate( a, b, r ) )
        return r;
    if ( ( B::is_inf( a ) && B::is_inf( b ) ) || ( ( (T) 0.0 == a ) && ( (T) 0.0 == b ) ) )
        return B::default_nan(); // inf / inf or 0 / 0
    return a / b;
} //do_fdiv

// fsmuld and fdmulq multiply two operands into a result twice as wide. NaN selection happens
// in the operands' format so a signaling NaN is still recognized before conversion quiets it.

template <typename Wide, typename T> Wide do_fmul_widen( T a, T b )
{
    T r;
    if ( SparcNaN::propagate( a, b, r ) )
        return SparcNaN::convert<Wide>( r );
    return do_fmul( (Wide) a, (Wide) b ); // exact: the wider format holds the full product
} //do_fmul_widen

static inline float sqrt_of( float a ) { return sqrtf( a ); }
static inline double sqrt_of( double a ) { return sqrt( a ); }
static inline quadfp_t sqrt_of( quadfp_t a ) { return sqrtq( a ); }

template <typename T> T do_fsqrt( T a )
{
    T r;
    if ( SparcNaN::propagate( a, r ) )
        return r;
    if ( (T) 0.0 > a )
        return SparcNaN::Bits<T>::default_nan(); // square root of a negative non-zero value or -inf. sqrt( -0 ) is -0
    return sqrt_of( a );
} //do_fsqrt

template <typename T> int32_t saturate_int32( T v ) // F[sdq]TOi: round towards 0, ignoring RD in FSR
{
    // per Appendix N.7, NaN, infinity, and out of range values produce 2147483647 when the sign bit is 0
    // and -2147483648 when it's 1

    if ( SparcNaN::Bits<T>::is_nan( v ) )
        return SparcNaN::Bits<T>::sign( v ) ? INT32_MIN : INT32_MAX;

    if ( v >= (T) 2147483648.0 )
        return INT32_MAX;
    if ( v <= (T) -2147483649.0 ) // for float this rounds to -2147483648.0, which also yields INT32_MIN
        return INT32_MIN;

    return (int32_t) v; // in range, and the conversion truncates towards 0
} //saturate_int32

#ifdef SPARC_FAST_TIER

/*
    The fast tier: a compact interpreter loop for the instructions that dominate most apps. It's purely an optimization.

    run() calls run_fast(), which executes instructions until it reaches one it doesn't implement. It then stores its state and
    returns so run() can execute that one instruction (and report it if it's invalid), after which the fast tier resumes.
    Only run() handles traps, tracing, ending emulation, and syscalls, so g_State can't change while the fast tier is running.

    It's faster than the main loop for these reasons:
        * pc, npc, the opcode, and the integer condition codes are locals in host registers instead of members in memory.
        * Condition codes are kept as the values they're derived from. Few instructions that set them are followed by one
          that needs more than one or two of them.
        * One jump through a table selects the instruction, and whether its second operand is a register or an immediate.
        * Each instruction ends with its own jump to the next one. Host CPUs predict many jumps better than one shared jump.

    Delay slots need no special handling because, as on hardware, ip is the current instruction and nip is the next one.
    Branches change only what follows nip.

    There is nothing here that isn't also in run(). To add an instruction, implement it there first. Build with
    -DSPARC_NO_FAST_TIER to check whether the fast tier is responsible for a bug. Debug builds don't use it, so they validate
    memory references and the stack for every instruction.
*/

// Guest memory is big-endian and may be unaligned

#ifdef TARGET_BIG_ENDIAN
    static always_inlined uint8_t guest_endian( uint8_t x ) { return x; }
    static always_inlined uint16_t guest_endian( uint16_t x ) { return x; }
    static always_inlined uint32_t guest_endian( uint32_t x ) { return x; }
#else
    static always_inlined uint8_t guest_endian( uint8_t x ) { return x; }
    static always_inlined uint16_t guest_endian( uint16_t x ) { return flip_endian16( x ); }
    static always_inlined uint32_t guest_endian( uint32_t x ) { return flip_endian32( x ); }
#endif

template <typename T> static always_inlined T ld( const uint8_t * p ) { T x; memcpy( &x, p, sizeof( x ) ); return guest_endian( x ); }
template <typename T> static always_inlined void st( uint8_t * p, T x ) { x = guest_endian( x ); memcpy( p, &x, sizeof( x ) ); }

// Executes instructions starting at npc, and returns how many. On return run() must execute the next instruction. If it's in
// a delay slot then delay is set to 1, pc is its address, and npc is the branch target. Otherwise, npc is its address.

uint64_t Sparc::run_fast( uint32_t & delay )
{
    #define SAME4( label ) label, label, label, label
    #define SAME8( label ) SAME4( label ), SAME4( label )
    #define SAME16( label ) SAME8( label ), SAME8( label )

    // Indexed by op then op3. Format 2 instructions have op2 in the high 3 bits of op3's position and data in the rest.
    // s is the suffix of labels for the form of an instruction: _r if the second operand is a register or _i if it's an immediate.

    #define JUMPS( s ) \
        /* op 0 */      SAME16( &&slow ), SAME8( &&bicc ), SAME8( &&slow ), SAME8( &&sethi ), SAME8( &&slow ), SAME8( &&fbfcc ), SAME8( &&slow ), \
        /* op 1 */      SAME16( &&call ), SAME16( &&call ), SAME16( &&call ), SAME16( &&call ), \
        /* op 2, 0 */   &&add##s, &&and##s, &&or##s, &&xor##s, &&sub##s, &&andn##s, &&orn##s, &&xnor##s, \
        /* 8 */         &&addx##s, &&slow, &&umul##s, &&smul##s, &&subx##s, &&slow, &&udiv##s, &&sdiv##s, \
        /* 0x10 */      &&addcc##s, &&andcc##s, &&orcc##s, &&xorcc##s, &&subcc##s, &&andncc##s, &&orncc##s, &&xnorcc##s, \
        /* 0x18 */      &&addxcc##s, &&slow, &&slow, &&slow, &&subxcc##s, &&slow, &&slow, &&slow, \
        /* 0x20 */      SAME4( &&slow ), &&mulscc##s, &&sll##s, &&srl##s, &&sra##s, \
        /* 0x28 */      &&rdy, &&slow, &&slow, &&slow, SAME4( &&slow ), \
        /* 0x30 */      &&wry##s, &&slow, &&slow, &&slow, &&fpop1, &&fpop2, &&slow, &&slow, \
        /* 0x38 */      &&jmpl##s, &&slow, &&slow, &&slow, &&save##s, &&restore##s, &&slow, &&slow, \
        /* op 3, 0 */   &&ld##s, &&ldub##s, &&lduh##s, &&ldd##s, &&st##s, &&stb##s, &&sth##s, &&std##s, \
        /* 8 */         &&slow, &&ldsb##s, &&ldsh##s, &&slow, &&slow, &&ldstub##s, &&slow, &&swap##s, \
        /* 0x10 */      SAME16( &&slow ), \
        /* 0x20 */      &&ldf##s, &&slow, &&slow, &&lddf##s, &&stf##s, &&slow, &&slow, &&stdf##s, SAME8( &&slow ), \
        /* 0x30 */      SAME16( &&slow )

    static const void * const jumps[ 512 ] = { JUMPS( _r ), JUMPS( _i ) };

    // Bicc is indexed by the annul bit then cond

    static const void * const bicc_jumps[ 32 ] =
    {
        &&bn, &&be, &&ble, &&bl, &&bleu, &&bcs, &&bneg, &&bvs, &&ba, &&bne, &&bg, &&bge, &&bgu, &&bcc, &&bpos, &&bvc,
        &&bn_a, &&be_a, &&ble_a, &&bl_a, &&bleu_a, &&bcs_a, &&bneg_a, &&bvs_a, &&ba_a, &&bne_a, &&bg_a, &&bge_a, &&bgu_a, &&bcc_a, &&bpos_a, &&bvc_a,
    };

    // For each FBfcc cond, the bits 1 << fcc for which it branches. This must match check_fcondition()

    const uint8_t E = 1 << fccE, L = 1 << fccL, G = 1 << fccG, U = 1 << fccU;
    static const uint8_t fcc_masks[ 16 ] = { 0, L | G | U, L | G, L | U, L, G | U, G, U, E | L | G | U, E, E | U, E | G, E | G | U, E | L, E | L | U, E | L | G };

    uint8_t * const m = membase;
    const uint8_t * ip = m + npc;   // the current instruction
    const uint8_t * nip = ip + 4;   // the next instruction
    uint64_t count = 0;             // instructions started
    uint32_t op;                    // the opcode at ip
    uint32_t a, b;                  // operands
    uint32_t x;                     // scratch, and the result for instructions that set condition codes

    // Z is set if cc is 0. N is the high bit of cc, and V is the high bit of cc_v. C is cc_c, and always 0 or 1.

    uint32_t cc = flag_z() ? 0 : flag_n() ? 0x80000000 : 1;
    uint32_t cc_v = flag_v() ? 0x80000000 : 0;
    uint32_t cc_c = flag_c();

    #define DISPATCH { op = ld<uint32_t>( ip ); count++; goto *jumps[ ( ( op >> 5 ) & 0x100 ) | ( ( op >> 24 ) & 0xc0 ) | ( ( op >> 19 ) & 0x3f ) ]; }
    #define NEXT { ip = nip; nip += 4; DISPATCH }
    #define RD ( ( op >> 25 ) & 0x1f )
    #define RS1 ( ( op >> 14 ) & 0x1f )
    #define RS2 ( op & 0x1f )
    #define SIMM13 ( (uint32_t) ( (int32_t) ( op << 19 ) >> 19 ) )
    #define GUEST( p ) ( (uint32_t) ( ( p ) - m ) )

    // Restoring g0 after writing a register is faster than checking whether rd is g0

    #define SET( reg, val ) { uint32_t set_val = ( val ); regs[ reg ] = set_val; regs[ 0 ] = 0; }

    // Defines both forms of an instruction

    #define OP( name, ... ) \
        name##_r: { a = regs[ RS1 ]; b = regs[ RS2 ]; __VA_ARGS__ } NEXT \
        name##_i: { a = regs[ RS1 ]; b = SIMM13; __VA_ARGS__ } NEXT

    // Defines both forms of a bitwise instruction, with and without setting condition codes

    #define BITWISE( name, expression ) \
        OP( name, SET( RD, expression ) ) \
        OP( name##cc, x = ( expression ); cc = x; cc_v = 0; cc_c = 0; SET( RD, x ) )

    #define ADD_OVERFLOW ( ~( a ^ b ) & ( a ^ x ) )
    #define SUB_OVERFLOW ( ( a ^ b ) & ( a ^ x ) )

    DISPATCH

    OP( add, SET( RD, a + b ) )
    OP( sub, SET( RD, a - b ) )
    OP( addx, SET( RD, a + b + cc_c ) )
    OP( subx, SET( RD, a - b - cc_c ) )
    OP( addcc, x = a + b; cc = x; cc_c = ( x < a ); cc_v = ADD_OVERFLOW; SET( RD, x ) )
    OP( subcc, x = a - b; cc = x; cc_c = ( a < b ); cc_v = SUB_OVERFLOW; SET( RD, x ) )
    OP( addxcc, uint64_t wide = (uint64_t) a + b + cc_c; x = (uint32_t) wide; cc = x; cc_c = (uint32_t) ( wide >> 32 ); cc_v = ADD_OVERFLOW; SET( RD, x ) )
    OP( subxcc, uint64_t wide = (uint64_t) a - b - cc_c; x = (uint32_t) wide; cc = x; cc_c = (uint32_t) ( wide >> 63 ); cc_v = SUB_OVERFLOW; SET( RD, x ) )

    BITWISE( and, a & b )
    BITWISE( or, a | b )
    BITWISE( xor, a ^ b )
    BITWISE( andn, a & ~b )
    BITWISE( orn, a | ~b )
    BITWISE( xnor, ~( a ^ b ) )

    OP( sll, SET( RD, a << ( b & 0x1f ) ) )
    OP( srl, SET( RD, a >> ( b & 0x1f ) ) )
    OP( sra, SET( RD, (uint32_t) ( (int32_t) a >> ( b & 0x1f ) ) ) )

    OP( umul, uint64_t wide = (uint64_t) a * b; y = (uint32_t) ( wide >> 32 ); SET( RD, (uint32_t) wide ) )
    OP( smul, uint64_t wide = (uint64_t) ( (int64_t) (int32_t) a * (int32_t) b ); y = (uint32_t) ( wide >> 32 ); SET( RD, (uint32_t) wide ) )

    // The dividend is 64 bits, with y the high half. Leave most that don't fit in 32 bits, and all overflows, to run()

    OP( udiv, if ( 0 == b || 0 != y ) goto slow; SET( RD, a / b ) )
    OP( sdiv, if ( 0 == b || UINT32_MAX == b || y != (uint32_t) ( (int32_t) a >> 31 ) ) goto slow; SET( RD, (uint32_t) ( (int32_t) a / (int32_t) b ) ) )

    OP( mulscc,
        uint32_t low_bit = a << 31;
        a = ( a >> 1 ) | ( ( cc ^ cc_v ) & 0x80000000 );
        if ( 0 == ( y & 1 ) )
            b = 0;
        y = ( y >> 1 ) | low_bit;
        x = a + b;
        cc = x;
        cc_c = ( x < a );
        cc_v = ADD_OVERFLOW;
        SET( RD, x ) )

    rdy:
        if ( 0 != RS1 ) // stbar
            goto slow;
        SET( RD, y )
        NEXT

    OP( wry, if ( 0 != RD ) goto slow; y = a ^ b; )

    sethi:
        SET( RD, op << 10 )
        NEXT

    // Loads and stores. 8-byte forms use an even and odd register, and ignore the low bit of rd

    #define ADDRESS ( m + (uint32_t) ( a + b ) )
    #define EVEN ( RD & 0x1e )

    OP( ld, SET( RD, ld<uint32_t>( ADDRESS ) ) )
    OP( ldub, SET( RD, * ADDRESS ) )
    OP( lduh, SET( RD, ld<uint16_t>( ADDRESS ) ) )
    OP( ldsb, SET( RD, (uint32_t) (int32_t) (int8_t) * ADDRESS ) )
    OP( ldsh, SET( RD, (uint32_t) (int32_t) (int16_t) ld<uint16_t>( ADDRESS ) ) )
    OP( ldd, const uint8_t * p = ADDRESS; regs[ EVEN + 1 ] = ld<uint32_t>( p + 4 ); SET( EVEN, ld<uint32_t>( p ) ) )
    OP( st, st<uint32_t>( ADDRESS, regs[ RD ] ); )
    OP( stb, * ADDRESS = (uint8_t) regs[ RD ]; )
    OP( sth, st<uint16_t>( ADDRESS, (uint16_t) regs[ RD ] ); )
    OP( std, uint8_t * p = ADDRESS; st<uint32_t>( p, regs[ EVEN ] ); st<uint32_t>( p + 4, regs[ EVEN + 1 ] ); )
    OP( ldstub, uint8_t * p = ADDRESS; SET( RD, * p ) * p = 0xff; )
    OP( swap, uint8_t * p = ADDRESS; x = ld<uint32_t>( p ); st<uint32_t>( p, regs[ RD ] ); SET( RD, x ) )

    // Copy floating-point values as integers so hosts can't change NaNs

    #define COPY_TO_FREG( reg, val ) { uint32_t bits = ( val ); memcpy( & fregs[ reg ], & bits, sizeof( bits ) ); }
    #define COPY_FROM_FREG( reg ) memcpy( & x, & fregs[ reg ], sizeof( x ) )

    OP( ldf, COPY_TO_FREG( RD, ld<uint32_t>( ADDRESS ) ) )
    OP( lddf, const uint8_t * p = ADDRESS; COPY_TO_FREG( EVEN, ld<uint32_t>( p ) ) COPY_TO_FREG( EVEN + 1, ld<uint32_t>( p + 4 ) ) )
    OP( stf, COPY_FROM_FREG( RD ); st<uint32_t>( ADDRESS, x ); )
    OP( stdf, uint8_t * p = ADDRESS; COPY_FROM_FREG( EVEN ); st<uint32_t>( p, x ); COPY_FROM_FREG( EVEN + 1 ); st<uint32_t>( p + 4, x ); )

    // Branches. disp22 is shifted left 10 to remove other fields, then right 8 because it's a count of instructions

    #define DISP22 ( (int32_t) ( op << 10 ) >> 8 )
    #define JUMP( target ) { const uint8_t * t = ( target ); ip = nip; nip = t; DISPATCH }  // the delay slot then the target
    #define ANNUL { ip = nip + 4; nip = ip + 4; DISPATCH }                                  // skip the delay slot
    #define BRANCH( name, condition ) \
        name: if ( condition ) JUMP( ip + DISP22 ) NEXT \
        name##_a: if ( condition ) JUMP( ip + DISP22 ) ANNUL

    #define LESS ( (int32_t) ( cc ^ cc_v ) < 0 )

    bicc:
        goto *bicc_jumps[ ( op >> 25 ) & 0x1f ];

    BRANCH( be, 0 == cc )
    BRANCH( bne, 0 != cc )
    BRANCH( bl, LESS )
    BRANCH( bge, !LESS )
    BRANCH( ble, ( 0 == cc ) || LESS )
    BRANCH( bg, ( 0 != cc ) && !LESS )
    BRANCH( bcs, 0 != cc_c )
    BRANCH( bcc, 0 == cc_c )
    BRANCH( bleu, ( 0 != cc_c ) || ( 0 == cc ) )
    BRANCH( bgu, ( 0 == cc_c ) && ( 0 != cc ) )
    BRANCH( bneg, (int32_t) cc < 0 )
    BRANCH( bpos, (int32_t) cc >= 0 )
    BRANCH( bvs, (int32_t) cc_v < 0 )
    BRANCH( bvc, (int32_t) cc_v >= 0 )

    bn: NEXT
    bn_a: ANNUL
    ba: JUMP( ip + DISP22 )

    ba_a: // "branch always" is the only taken branch that annuls its delay slot
        ip += DISP22;
        nip = ip + 4;
        DISPATCH

    fbfcc:
        x = ( op >> 25 ) & 0x1f;
        if ( 0x18 == x )
            goto ba_a;
        if ( ( fcc_masks[ x & 0xf ] >> get_fcc() ) & 1 )
            JUMP( ip + DISP22 )
        if ( x & 0x10 )
            ANNUL
        NEXT

    call:
        x = GUEST( ip );
        regs[ 15 ] = x; // 15 is o7
        JUMP( m + (uint32_t) ( x + ( op << 2 ) ) )

    jmpl_r:
        b = regs[ RS2 ];
        goto jmpl;
    jmpl_i:
        b = SIMM13;
    jmpl:
        a = regs[ RS1 ];
        SET( RD, GUEST( ip ) )
        JUMP( ADDRESS )

    // Window overflow and underflow traps are left to run()

    #define SWITCH_WINDOW( next_cwp ) \
        x = next_cwp( get_cwp() ); \
        if ( get_bit32( wim, x ) ) \
            goto slow; \
        set_cwp( x ); \
        SET( RD, a + b )

    OP( save, SWITCH_WINDOW( next_save_cwp ) )
    OP( restore, SWITCH_WINDOW( next_restore_cwp ) )

    // Floating point other than quad. If the result is a NaN, leave it to run() to create the NaN that SPARC does

    #define MATH( get, set, type, expression ) \
        { \
            type f1 = get( RS1 ), f2 = get( RS2 ); \
            type result = ( expression ); \
            if ( SparcNaN::Bits<type>::is_nan( result ) ) \
                goto slow; \
            set( RD, result ); \
            NEXT \
        }
    #define CONVERT( get, from, set, to ) \
        { \
            from val = get( RS2 ); \
            if ( SparcNaN::Bits<from>::is_nan( val ) ) \
                goto slow; \
            set( RD, (to) val ); \
            NEXT \
        }
    #define COMPARE( get, type ) \
        { \
            type f1 = get( RS1 ), f2 = get( RS2 ); \
            if ( SparcNaN::Bits<type>::is_nan( f1 ) || SparcNaN::Bits<type>::is_nan( f2 ) ) \
                goto slow; \
            set_fcc( ( f1 == f2 ) ? fccE : ( f1 < f2 ) ? fccL : fccG ); \
            NEXT \
        }

    fpop1:
        switch ( ( op >> 5 ) & 0x1ff )
        {
            case 1:    COPY_FROM_FREG( RS2 ); COPY_TO_FREG( RD, x ) NEXT                                // fmovs
            case 5:    COPY_FROM_FREG( RS2 ); COPY_TO_FREG( RD, x ^ 0x80000000 ) NEXT                   // fnegs
            case 9:    COPY_FROM_FREG( RS2 ); COPY_TO_FREG( RD, x & 0x7fffffff ) NEXT                   // fabss
            case 0x29: MATH( get_freg, set_freg, float, ( (void) f1, sqrtf( f2 ) ) )                    // fsqrts
            case 0x2a: MATH( get_dreg, set_dreg, double, ( (void) f1, sqrt( f2 ) ) )                    // fsqrtd
            case 0x41: MATH( get_freg, set_freg, float, f1 + f2 )                                       // fadds
            case 0x42: MATH( get_dreg, set_dreg, double, f1 + f2 )                                      // faddd
            case 0x45: MATH( get_freg, set_freg, float, f1 - f2 )                                       // fsubs
            case 0x46: MATH( get_dreg, set_dreg, double, f1 - f2 )                                      // fsubd
            case 0x49: MATH( get_freg, set_freg, float, f1 * f2 )                                       // fmuls
            case 0x4a: MATH( get_dreg, set_dreg, double, f1 * f2 )                                      // fmuld
            case 0x4d: MATH( get_freg, set_freg, float, f1 / f2 )                                       // fdivs
            case 0x4e: MATH( get_dreg, set_dreg, double, f1 / f2 )                                      // fdivd
            case 0x69: MATH( get_freg, set_dreg, double, f1 * f2 )                                      // fsmuld
            case 0xc4: COPY_FROM_FREG( RS2 ); set_freg( RD, (float) (int32_t) x ); NEXT                 // fitos
            case 0xc8: COPY_FROM_FREG( RS2 ); set_dreg( RD, (double) (int32_t) x ); NEXT                // fitod
            case 0xc6: CONVERT( get_dreg, double, set_freg, float )                                     // fdtos
            case 0xc9: CONVERT( get_freg, float, set_dreg, double )                                     // fstod
            case 0xd1: COPY_TO_FREG( RD, (uint32_t) saturate_int32( get_freg( RS2 ) ) ) NEXT            // fstoi
            case 0xd2: COPY_TO_FREG( RD, (uint32_t) saturate_int32( get_dreg( RS2 ) ) ) NEXT            // fdtoi
            default:   goto slow;
        }

    fpop2:
        switch ( ( op >> 5 ) & 0x1ff )
        {
            case 0x51: // fcmps
            case 0x55: // fcmpes
                COMPARE( get_freg, float )
            case 0x52: // fcmpd
            case 0x56: // fcmped
                COMPARE( get_dreg, double )
            default:
                goto slow;
        }

    slow:
        psr &= ~ ( 0xf << 20 );
        psr |= ( cc & 0x80000000 ) >> 8;             // N is bit 23
        psr |= (uint32_t) ( 0 == cc ) << 22;         // Z
        psr |= ( cc_v & 0x80000000 ) >> 10;          // V is bit 21
        psr |= cc_c << 20;                           // C

        if ( nip == ip + 4 )
            npc = GUEST( ip );
        else
        {
            pc = GUEST( ip );
            npc = GUEST( nip );
            delay = 1;
        }
        return count - 1;

    #undef SAME4
    #undef SAME8
    #undef SAME16
    #undef JUMPS
    #undef DISPATCH
    #undef NEXT
    #undef RD
    #undef RS1
    #undef RS2
    #undef SIMM13
    #undef GUEST
    #undef SET
    #undef OP
    #undef BITWISE
    #undef ADD_OVERFLOW
    #undef SUB_OVERFLOW
    #undef ADDRESS
    #undef EVEN
    #undef COPY_TO_FREG
    #undef COPY_FROM_FREG
    #undef DISP22
    #undef JUMP
    #undef ANNUL
    #undef BRANCH
    #undef LESS
    #undef SWITCH_WINDOW
    #undef MATH
    #undef CONVERT
    #undef COMPARE
} //run_fast

#endif // SPARC_FAST_TIER

uint64_t Sparc::run()
{
    tracer.Trace( "code at pc %x:\n", pc );
    tracer.TraceBinaryData( getmem( pc ), 128, 4 );

    uint32_t delay_instruction = 0; // 0 == no delay, 1 == execute delay, 2 == after a save/restore in a delay slot trap
    uint64_t cycles = 0; // really just an instruction count but sparc makes claims about 1 clock cycle per instruction

    for ( ;; )
    {
        #ifndef NDEBUG
            if ( Sparc_reg( 14 ) > stack_top ) // 14 is sp
                emulator_hard_termination( *this, "sp is higher than the top of the stack", Sparc_reg( 14 ) );
            if ( Sparc_reg( 14 ) <= ( stack_top - stack_size ) ) // 14 is sp
                emulator_hard_termination( *this, "sp is lower than the bottom of the stack", Sparc_reg( 14 ) );
            if ( pc < base )
                emulator_hard_termination( *this, "pc is lower than memory:", pc );
            if ( pc >= ( base + mem_size - stack_size ) )
                emulator_hard_termination( *this, "pc is higher than it should be:", pc );
            if ( ( 32 != NWINDOWS ) && ( 0 != ( wim & ~( ( 1 << NWINDOWS ) - 1 ) ) ) )
                emulator_hard_termination( *this, "wim is invalid:", wim );
            if ( 0 != Sparc_reg( 0 ) )
                emulator_hard_termination( *this, "g0 isn't zero:", Sparc_reg( 0 ) );
            if ( 0 != ( pc & 3 ) ) // to avoid alignment faults
                emulator_hard_termination( *this, "the pc isn't 4-byte aligned:", pc );
        #endif

        #ifdef SPARC_FAST_TIER
            if ( ( 0 == g_State ) && ( 1 != delay_instruction ) )
            {
                delay_instruction = 0;
                cycles += run_fast( delay_instruction );
            }
        #endif

        if ( 1 == delay_instruction )   // 1 means the delay slot instruction is being executed, so don't move pc or npc
            delay_instruction++;
        else                            // 0 or 2
        {
            assert( delay_instruction <= 2 );
            pc = npc;
            npc += 4;
            delay_instruction = 0;
        }

        cycles++; // typical sparc v8 implementations execute 1 instruction per cycle. branches, int mul/div, floating point, y register access, and traps take more.
        opcode = getui32( pc );

        if ( 0 != g_State )
        {
            if ( g_State & stateEndEmulation )
            {
                g_State &= ~stateEndEmulation;
                break;
            }
            if ( g_State & stateTraceInstructions )
                trace_state();
        }

        uint32_t op = opbits( 30, 2 );
        if ( 0 == op ) // format 2: sethi & branches ( Bicc, FBfcc, CBccc )
        {
            uint32_t op2 = opbits( 22, 3 );
            uint32_t imm22 = opbits( 0, 22 );

            switch( op2 )
            {
                case 0: { handle_trap( 2 ); break; } // unimp
                case 2: // Bicc
                case 6: // FBfcc
                {
                    uint32_t a = opbit( 29 );
                    uint32_t cond = opbits( 25, 4 );
                    bool branch = ( 2 == op2 ) ?  check_condition( cond ) : check_fcondition( cond );
                    if ( branch )
                    {
                        int32_t disp22 = sign_extend( imm22, 21 );
                        uint32_t target = pc + ( (uint32_t) disp22 << 2 );
                        if ( ! ( ( 8 == cond ) && a ) ) // delay slot instructions always executed unless it's BA (branch always) and annulled
                        {
                            delay_instruction = 1;
                            pc = npc; // the delay slot. If this branch is itself in a delay slot then this is the target of the prior branch
                        }
                        npc = target;
                    }
                    else if ( a )
                        npc += 4; // skip the annulled delay slot instruction
                    break;
                }
                case 4: // sethi
                {
                    uint32_t rd = opbits( 25, 5 );
                    if ( 0 != rd )
                        Sparc_reg( rd ) = ( imm22 << 10 );
                    break;
                }
                case 7: // CBccc. There is no coprocessor
                default:
                    unhandled();
            }
        }
        else if ( 1 == op ) // format 1. call
        {
            int32_t disp30 = sign_extend( opcode, 29 );
            Sparc_reg( 15 ) = pc; // 15 is o7
            uint32_t target = pc + ( (uint32_t) disp30 << 2 ); // where to branch after the delay slot instruction
            delay_instruction = 1;
            pc = npc; // point to the delay instruction
            npc = target;
        }
        else // format 3: op=2/3. remaining instructions
        {
            uint32_t result;
            uint32_t rs2 = opbits( 0, 5 );
            uint32_t i = opbit( 13 );
            uint32_t rs1 = opbits( 14, 5 );
            uint32_t op3 = opbits( 19, 6 );
            uint32_t rd = opbits( 25, 5 );
            uint32_t val1 = Sparc_reg( rs1 );
            uint32_t val2 = i ? sign_extend( opcode, 12 ) : Sparc_reg( rs2 );

            if ( 2 == op ) // arithmetic, logical, shift, and remaining
            {
                switch( op3 )
                {
                    case 0: // add
                    case 8: // addx
                    case 0x10: // addcc
                    case 0x18: // addxcc
                    case 0x20: // taddcc
                    {
                        uint32_t c = ( (op3 & 0xf) == 0x8 ) ? flag_c() : 0;
                        uint64_t result64 = (uint64_t) val1 + (uint64_t) val2 + (uint64_t) c;
                        uint32_t result32 = 0xffffffff & result64;
                        if ( 0 != rd )
                            Sparc_reg( rd ) = result32;
                        if ( op3 >= 0x10 )
                        {
                            set_zn( result32 );
                            setflag_c( 0 != ( 0xffffffff00000000 & result64 ) );
                            bool sign1 = sign32( val1 );
                            bool sign2 = sign32( val2 );
                            bool signresult = sign32( result32 );
                            setflag_v( ( ( sign1 == sign2 ) && ( sign1 != signresult ) ) ||
                                       ( ( 0x20 == op3 ) && ( ( val1 & 3 ) || ( val2 & 3 ) ) ) );
                        }
                        break;
                    }
                    case 0x22: // taddcctv
                    {
                        uint64_t result64 = (uint64_t) val1 + (uint64_t) val2;
                        uint32_t result32 = (uint32_t) result64;
                        bool sign1 = sign32( val1 );
                        bool sign2 = sign32( val2 );
                        bool signresult = sign32( result32 );
                        bool overflow = ( ( val1 & 3 ) || ( val2 & 3 ) || ( ( sign1 == sign2 ) && ( sign1 != signresult ) ) );
                        if ( overflow )
                            handle_trap( 0xa );
                        else
                        {
                            if ( 0 != rd )
                                Sparc_reg( rd ) = result32;
                            set_zn( result32 );
                            setflag_c( 0 != ( 0xffffffff00000000 & result64 ) );
                            setflag_v( false );
                        }
                        break;
                    }
                    case 1:    // and
                    case 0x11: // andcc
                            result = val1 & val2; // and
                            goto finish_bitwise;
                    case 2:    // or
                    case 0x12: // orcc
                            result = val1 | val2; // or
                            goto finish_bitwise;
                    case 3:    // xor
                    case 0x13: // xorcc
                            result = val1 ^ val2; // xor
                            goto finish_bitwise;
                    case 5:    // andn
                    case 0x15: // andncc
                            result = ( val1 & ~val2 ); // andn
                            goto finish_bitwise;
                    case 6:    // orn
                    case 0x16: // orncc
                            result = ( val1 | ~val2 ); // orn
                            goto finish_bitwise;
                    case 7:    // xnor
                    case 0x17: // xnorcc
                            result = ~ ( val1 ^ val2 ); // xnor
                    finish_bitwise:
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = result;
                        if ( 0x10 & op3 ) // cc
                        {
                            set_zn( result );
                            clear_cv();
                        }
                        break;
                    }
                    case 4: // sub
                    case 0xc: // subx
                    case 0x14: // subcc
                    case 0x1c: // subxcc
                    case 0x21: // tsubcc
                    {
                        uint32_t c = ( (op3 & 0xf) == 0xc ) ? flag_c() : 0;
                        uint32_t diff = val1 - val2 - c;
                        if ( 0 != rd )
                            Sparc_reg( rd ) = diff;
                        if ( op3 >= 0x14 )
                        {
                            set_zn( diff );
                            bool sign1 = sign32( val1 );
                            bool sign2 = sign32( val2 );
                            bool signdiff = sign32( diff );
                            setflag_c( ( !sign1 && sign2 ) || ( signdiff && ( !sign1 || sign2 ) ) );
                            setflag_v( ( ( sign1 != sign2 ) && ( signdiff != sign1 ) ) ||
                                       ( ( 0x21 == op3 ) && ( ( val1 & 3 ) || ( val2 & 3 ) ) ) );
                        }
                        break;
                    }
                    case 0x23: // tsubcctv
                    {
                        uint32_t diff = val1 - val2;
                        bool sign1 = sign32( val1 );
                        bool sign2 = sign32( val2 );
                        bool signdiff = sign32( diff );
                        bool overflow = ( ( val1 & 3 ) || ( val2 & 3 ) || ( ( sign1 != sign2 ) && ( signdiff != sign1 ) ) );
                        if ( overflow )
                            handle_trap( 0xa );
                        else
                        {
                            if ( 0 != rd )
                                Sparc_reg( rd ) = diff;
                            set_zn( diff );
                            setflag_c( ( !sign1 && sign2 ) || ( signdiff && ( !sign1 || sign2 ) ) );
                            setflag_v( false );
                        }
                        break;
                    }
                    case 0xa: // umul
                    case 0x1a: // umulcc
                    {
                        uint64_t result64 = (uint64_t) val1 * (uint64_t) val2;
                        uint32_t result32 = (uint32_t) ( result64 & 0xffffffff );
                        y = (uint32_t) ( 0xffffffff & ( result64 >> 32 ) );
                        if ( 0 != rd )
                            Sparc_reg( rd ) = result32;
                        if ( 0x1a == op3 )
                        {
                            set_zn( result32 );
                            clear_cv();
                        }
                        break;
                    }
                    case 0xb: // smul
                    case 0x1b: // smulcc
                    {
                        int64_t result64 = (int64_t) (int32_t) val1 * (int64_t) (int32_t) val2;
                        uint32_t result32 = (uint32_t) ( result64 & 0xffffffff );
                        y = (uint32_t) ( 0xffffffff & ( result64 >> 32 ) );
                        if ( 0 != rd )
                            Sparc_reg( rd ) = result32;
                        if ( 0x1b == op3 )
                        {
                            set_zn( result32 );
                            clear_cv();
                        }
                        break;
                    }
                    case 0xe: // udiv
                    case 0x1e: // udivcc
                    {
                        uint64_t dividend = ( ( (uint64_t) y ) << 32 ) | val1;
                        if ( 0 == val2 )
                           handle_trap( 0x2a );
                        else
                        {
                            uint64_t result64 = dividend / (uint64_t ) val2;
                            bool overflow = ( result64 & 0xffffffff00000000 );
                            uint32_t result32 = overflow ? 0xffffffff : (uint32_t) result64;
                            if ( 0x1e == op3 )
                            {
                                set_zn( result32 );
                                setflag_c( false );
                                setflag_v( overflow );
                            }
                            if ( 0 != rd )
                                Sparc_reg( rd ) = result32;
                        }
                        break;
                    }
                    case 0xf: // sdiv
                    case 0x1f: // sdivcc
                    {
                        int64_t dividend = ( ( (uint64_t) y ) << 32 ) | val1;
                        if ( 0 == val2 )
                           handle_trap( 0x2a );
                        else
                        {
                            int32_t divisor = (int32_t) val2;
                            bool int64_overflow = ( INT64_MIN == dividend && -1 == divisor );
                            int64_t result64 = int64_overflow ? INT64_MAX : dividend / divisor;
                            bool overflow = int64_overflow || result64 < INT32_MIN || result64 > INT32_MAX;
                            uint32_t result32 = (uint32_t) result64;
                            if ( overflow )
                                result32 = ( result64 < 0 ) ? 0x80000000 : 0x7fffffff;
                            if ( 0x1f == op3 )
                            {
                                set_zn( result32 );
                                setflag_c( false );
                                setflag_v( overflow );
                            }
                            if ( 0 != rd )
                                Sparc_reg( rd ) = result32;
                        }
                        break;
                    }
                    case 0x24: // mulscc.  Use gcc's -mcpu=v7 flag to generate usage of this instruction for integer multiplication (sparc v8 has native integer multiplication)
                    {
                        // op1 = (n XOR v) CONCAT r[rs1]<31:1>
                        // if (Y<0> = 0) op2 = 0, else op2 = r[rs2] or sign extnd(simm13)
                        // r[rd] <== op1 + op2
                        // Y <== r[rs1]<0> CONCAT Y<31:1>
                        // n <== r[rd]<31>
                        // z <== if [r[rd]]=0 then 1, else 0
                        // v <== ((op1<31> AND op2<31> AND not r[rd]<31>) OR (not op1<31> AND not op2<31> AND r[rd]<31>))
                        // c <== ((op1<31> AND op2<31>) OR (not r[rd]<31> AND (op1<31> OR op2<31>))

                        uint32_t operand1 = ( val1 >> 1 ) | ( ( flag_n() ^ flag_v() ) << 31 );
                        uint32_t operand2 = ( y & 1 ) ? val2 : 0;
                        uint32_t rdval = operand1 + operand2;
                        if ( 0 != rd )
                            Sparc_reg( rd ) = rdval;
                        y = ( y >> 1 ) | ( ( val1 & 1 ) << 31 );
                        set_zn( rdval );
                        bool sign_op1 = sign32( operand1 );
                        bool sign_op2 = sign32( operand2 );
                        bool sign_rdval = sign32( rdval );
                        setflag_v( ( sign_op1 & sign_op2 & !sign_rdval ) | ( !sign_op1 & !sign_op2 & sign_rdval ) );
                        setflag_c( ( sign_op1 & sign_op2 ) | ( !sign_rdval & ( sign_op1 | sign_op2 ) ) );
                        break;
                    }
                    case 0x25: // sll
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = val1 << ( 0x1f & val2 );
                        break;
                    }
                    case 0x26: // srl
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = val1 >> ( 0x1f & val2 );
                        break;
                    }
                    case 0x27: // sra
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = ( (int32_t) val1 ) >> ( 0x1f & val2 );
                        break;
                    }
                    case 0x28: // rdy
                    {
                        if ( 0 == rs1 ) // rdy
                        {
                            if ( 0 != rd )
                                Sparc_reg( rd ) = y;
                        }
                        else if ( 0xf == rs1 ) // stbar
                            { /* do nothing */ }
                        else
                            unhandled();
                        break;
                    }
                    case 0x30: // wry, wrasr, wrpsr, wrwim, wrtbr
                    {
                        if ( 0 == rd ) // wry
                            y = val1 ^ val2;
                        else
                            unhandled();
                        break;
                    }
                    case 0x34: // fmovs, fnegs, fabss, fmuls, fmuld, fmulq, fsmuld, fsmulq, fdivs, fdivd, fdivq
                    {
                        uint32_t opf = opbits( 5, 9 );
                        switch( opf )
                        {
                            case 1:    set_freg( rd, get_freg( rs2 ) ); break;                                                 // fmovs
                            case 5:    set_freg( rd, - get_freg( rs2 ) ); break;                                               // fnegs
                            case 9:    set_freg( rd, fabsf( get_freg( rs2 ) ) ); break;                                        // fabss
                            case 0x29: set_freg( rd, do_fsqrt( get_freg( rs2 ) ) ); break;                                     // fsqrts
                            case 0x2a: set_dreg( rd, do_fsqrt( get_dreg( rs2 ) ) ); break;                                     // fsqrtd
                            case 0x2b: set_qreg( rd, do_fsqrt( get_qreg( rs2 ) ) ); break;                                     // fsqrtq
                            case 0x41: set_freg( rd, do_fadd( get_freg( rs1 ), get_freg( rs2 ) ) ); break;                     // fadds
                            case 0x42: set_dreg( rd, do_fadd( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;                     // faddd
                            case 0x43: set_qreg( rd, do_fadd( get_qreg( rs1 ), get_qreg( rs2 ) ) ); break;                     // faddq
                            case 0x45: set_freg( rd, do_fsub( get_freg( rs1 ), get_freg( rs2 ) ) ); break;                     // fsubs
                            case 0x46: set_dreg( rd, do_fsub( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;                     // fsubd
                            case 0x47: set_qreg( rd, do_fsub( get_qreg( rs1 ), get_qreg( rs2 ) ) ); break;                     // fsubq
                            case 0x49: set_freg( rd, do_fmul( get_freg( rs1 ), get_freg( rs2 ) ) ); break;                     // fmuls
                            case 0x4a: set_dreg( rd, do_fmul( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;                     // fmuld
                            case 0x4b: set_qreg( rd, do_fmul( get_qreg( rs1 ), get_qreg( rs2 ) ) ); break;                     // fmulq
                            case 0x4d: set_freg( rd, do_fdiv( get_freg( rs1 ), get_freg( rs2 ) ) ); break;                     // fdivs
                            case 0x4e: set_dreg( rd, do_fdiv( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;                     // fdivd
                            case 0x4f: set_qreg( rd, do_fdiv( get_qreg( rs1 ), get_qreg( rs2 ) ) ); break;                     // fdivq
                            case 0x69: set_dreg( rd, do_fmul_widen<double>( get_freg( rs1 ), get_freg( rs2 ) ) ); break;      // fsmuld
                            case 0x6e: set_qreg( rd, do_fmul_widen<quadfp_t>( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;    // fdmulq
                            case 0xc4: set_freg( rd, (float) ( * (int32_t *) &fregs[ rs2 ] ) ); break;                         // fitos
                            case 0xc6: set_freg( rd, SparcNaN::convert<float>( get_dreg( rs2 ) ) ); break;                     // fdtos
                            case 0xc7: set_freg( rd, SparcNaN::convert<float>( get_qreg( rs2 ) ) ); break;                     // fqtos
                            case 0xc8: set_dreg( rd, (double) ( * (int32_t *) &fregs[ rs2 ] ) ); break;                        // fitod
                            case 0xc9: set_dreg( rd, SparcNaN::convert<double>( get_freg( rs2 ) ) ); break;                    // fstod
                            case 0xcb: set_dreg( rd, SparcNaN::convert<double>( get_qreg( rs2 ) ) ); break;                    // fqtod
                            case 0xcc: set_qreg( rd, (quadfp_t) ( * (int32_t *) &fregs[ rs2 ] ) ); break;                      // fitoq
                            case 0xcd: set_qreg( rd, SparcNaN::convert<quadfp_t>( get_freg( rs2 ) ) ); break;                  // fstoq
                            case 0xce: set_qreg( rd, SparcNaN::convert<quadfp_t>( get_dreg( rs2 ) ) ); break;                  // fdtoq
                            case 0xd1: * (int32_t *) & fregs[ rd ] = saturate_int32( get_freg( rs2 ) ); break;                 // fstoi  these 3 round towards 0 and ignore RD in FSR
                            case 0xd2: * (int32_t *) & fregs[ rd ] = saturate_int32( get_dreg( rs2 ) ); break;                 // fdtoi
                            case 0xd3: * (int32_t *) & fregs[ rd ] = saturate_int32( get_qreg( rs2 ) ); break;                 // fqtoi
                            default: unhandled();
                        }
                        trace_fregs();
                        break;
                    }
                    case 0x35: // fcmps, fcpmd, fpmpq and exception variants
                    {
                        uint32_t opf = opbits( 5, 9 );
                        switch( opf )
                        {
                            case 0x51: set_fcc( compare_floating( get_freg( rs1 ), get_freg( rs2 ) ) ); break;        // fcmps
                            case 0x52: set_fcc( compare_floating( get_dreg( rs1 ), get_dreg( rs2 ) ) ); break;        // fcmpd
                            case 0x53: set_fcc( compare_floating( get_qreg( rs1 ), get_qreg( rs2 ) ) ); break;        // fcmpq
                            case 0x55: set_fcc( compare_floating( get_freg( rs1 ), get_freg( rs2 ), true ) ); break;  // fcmpes
                            case 0x56: set_fcc( compare_floating( get_dreg( rs1 ), get_dreg( rs2 ), true ) ); break;  // fcmped
                            case 0x57: set_fcc( compare_floating( get_qreg( rs1 ), get_qreg( rs2 ), true ) ); break;  // fcmpeq
                            default: unhandled();
                        }
                        trace_fregs();
                        break;
                    }
                    case 0x38: // jmpl
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = pc;
                        delay_instruction = 1;
                        pc = npc; // the delay slot
                        npc = val1 + val2; // jump to here after executing instruction in the delay slot
                        break;
                    }
                    case 0x3a: // tcc
                    {
                        uint32_t cond = opbits( 25, 4 );
                        if ( check_condition( cond ) )
                        {
                            uint32_t trap_operand2 = i ? opbits( 0, 7 ) : Sparc_reg( rs2 ); // imm7 is 7 bits, not simm13
                            handle_trap( 128 + ( 0x7f & ( val1 + trap_operand2 ) ) );       // mask the sum, not val1 alone
                        }
                        break;
                    }
                    case 0x3b: { break; } // flush
                    case 0x3c: // save
                    case 0x3d: // restore
                    {
                        uint32_t cwp_new = ( 0x3c == op3 ) ? next_save_cwp( get_cwp() ) : next_restore_cwp( get_cwp() );
                        if ( get_bit32( wim, cwp_new ) ) // generate overflow/underflow trap
                        {
                            handle_trap( ( 0x3c == op3 ) ? 5 : 6 );
                            if ( 2 == delay_instruction ) // if save/restore was in a delay slot, remember that
                                delay_instruction = 1;
                            else
                                npc = pc; // re-execute and this time there will be no trap
                            break;
                        }
                        else
                        {
                            set_cwp( cwp_new ); // math from old cwp and store the result in the new cwp
                            if ( 0 != rd )
                                Sparc_reg( rd ) = val1 + val2;
                        }
                        break;
                    }
                    default: unhandled();
                }
            }
            else // 3 == op. memory load and store. no alignment checks; assume compilers generate good code.
            {
                uint32_t address = val1 + val2;
                switch( op3 )
                {
                    case 0: // ld
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = getui32( address );
                        break;
                    }
                    case 1: // ldub
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = getui8( address );
                        break;
                    }
                    case 2: // lduh
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = getui16( address );
                        break;
                    }
                    case 3: // ldd
                    {
                        rd &= 0x1e; // 8-byte loads and stores use an even and odd register, and ignore the low bit of rd
                        if ( 0 != rd )
                            Sparc_reg( rd ) = getui32( address );
                        Sparc_reg( rd + 1 ) = getui32( address + 4 );
                        break;
                    }
                    case 4: // st
                    {
                        setui32( address, Sparc_reg( rd ) );
                        break;
                    }
                    case 5: // stb
                    {
                        setui8( address, 0xff & Sparc_reg( rd ) );
                        break;
                    }
                    case 6: // sth
                    {
                        setui16( address, 0xffff & Sparc_reg( rd ) );
                        break;
                    }
                    case 7: // std
                    {
                        rd &= 0x1e;
                        setui32( address, Sparc_reg( rd ) );
                        setui32( address + 4, Sparc_reg( rd + 1 ) );
                        break;
                    }
                    case 9: // ldsb
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = (int8_t) getui8( address );
                        break;
                    }
                    case 0xa: // ldsh
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = (int16_t) getui16( address );
                        break;
                    }
                    case 0xd: // ldstub
                    {
                        if ( 0 != rd )
                            Sparc_reg( rd ) = getui8( address );
                        setui8( address, 0xff );
                        break;
                    }
                    case 0xf: // swap
                    {
                        uint32_t val = getui32( address );
                        setui32( address, Sparc_reg( rd ) );
                        if ( 0 != rd )
                            Sparc_reg( rd ) = val;
                        break;
                    }
                    case 0x20: // ldf
                    {
                        fregs[ rd ] = getfloat( address );
                        trace_fregs();
                        break;
                    }
                    case 0x21: // ldfsr
                    {
                        fsr = getui32( address );
                        break;
                    }
                    case 0x23: // lddf
                    {
                        rd &= 0x1e;
                        fregs[ rd ] = getfloat( address );
                        fregs[ rd + 1 ] = getfloat( address + 4 );
                        trace_fregs();
                        break;
                    }
                    case 0x24: // stf
                    {
                        setfloat( address, fregs[ rd ] );
                        break;
                    }
                    case 0x25: // stfsr
                    {
                        setui32( address, fsr );
                        break;
                    }
                    case 0x27: // stdf
                    {
                        rd &= 0x1e;
                        setfloat( address, fregs[ rd ] );
                        setfloat( address + 4, fregs[ rd + 1 ] );
                        break;
                    }
                    default: unhandled();
                }
            }
        }
    } // for

    return cycles; // for now, instructions not cycles
} //run

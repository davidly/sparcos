/*
    Differential tester for the two instruction loops in sparc.cxx. tests/test_fast_tier.py drives it.

    Build this file twice: with -DNDEBUG (the fast tier) and with -DNDEBUG -DSPARC_NO_FAST_TIER (only the original loop).
        fuzz dump file count seed    write random programs and their starting registers
        fuzz play file               run them, printing one hash per program of every window's registers, condition codes,
                                     floating-point state, pc, npc, instruction count, and memory
        fuzz play file N             run only program N, and print its instructions and final registers
    Both builds must print the same hashes.

    Programs are saved to a file instead of being regenerated because C++ leaves argument evaluation order, and so the
    sequence of random numbers, up to the compiler. That also allows the same file to be played on big-endian hosts:
    cross-compile with -DTARGET_BIG_ENDIAN and run under m68 or sparcos.
*/
#include "djl_os.hxx"
#include "sparc.cxx"
#include <random>

CDJLTrace tracer;
void emulator_invoke_svc( Sparc & cpu ) { cpu.end_emulation(); }
const char * emulator_symbol_lookup( uint32_t, uint32_t & offset ) { offset = 0; return ""; }
void emulator_hard_termination( Sparc &, const char * message, uint64_t value )
{
    printf( "HARD %s %llx\n", message, (unsigned long long) value );
    exit( 1 );
} //emulator_hard_termination

// These do the same thing as the handlers in sparcos.cxx

void emulator_invoke_sparc_trap5( Sparc & cpu )
{
    uint32_t original = cpu.get_cwp();
    uint32_t invalid = cpu.next_save_cwp( original );
    cpu.set_cwp( cpu.next_save_cwp( invalid ) );
    cpu.spill_window();
    cpu.wim = 1u << cpu.get_cwp();
    cpu.set_cwp( original );
} //emulator_invoke_sparc_trap5

void emulator_invoke_sparc_trap6( Sparc & cpu )
{
    uint32_t original = cpu.get_cwp();
    cpu.set_cwp( cpu.next_restore_cwp( original ) );
    cpu.fill_window();
    cpu.wim = 1u << cpu.next_restore_cwp( cpu.get_cwp() );
    cpu.set_cwp( original );
} //emulator_invoke_sparc_trap6

static mt19937_64 rng;
static uint32_t rnd( uint32_t n ) { return (uint32_t) ( rng() % n ); }

/*
    Programs store only near the pointer registers, so they can't overwrite themselves or the stack. Every stack pointer is
    stack_middle plus a multiple of 64, and the stack starts out filled with stack_middle. So whatever mix of save and restore
    executes, windows reloaded from the stack have valid stack and frame pointers.
*/

const uint32_t guest_base = 0x10000, guest_size = 0x40000;
const uint32_t stack_start = 0x10000, stack_size = 0x8000, stack_middle = guest_base + stack_start + stack_size / 2;
const uint32_t data_start = 0x1a000, data_size = 0xc000;
const uint32_t exit_trap = 0x91d02010; // ta 0x10
const uint32_t nop = 0x01000000;
const uint32_t sp = 14, fp = 30;
static const uint32_t pointers[] = { 2, 3 };

static vector<uint32_t> code;
static void emit( uint32_t x ) { code.push_back( x ); }

static uint32_t enc( uint32_t op, uint32_t rd, uint32_t op3, uint32_t rs1, uint32_t low14 )
{
    return ( op << 30 ) | ( rd << 25 ) | ( op3 << 19 ) | ( rs1 << 14 ) | low14;
} //enc

static uint32_t imm13( int32_t i ) { return 0x2000 | ( (uint32_t) i & 0x1fff ); }
static uint32_t enc_branch( uint32_t op2, uint32_t cond, uint32_t annul, int32_t count ) // count of instructions
{
    return ( annul << 29 ) | ( cond << 25 ) | ( op2 << 22 ) | ( (uint32_t) count & 0x3fffff );
} //enc_branch

// values biased toward boundary cases

static uint32_t edge()
{
    static const uint32_t e[] = { 0, 1, 2, 3, 4, 0x1f, 0x20, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff, 0x7ffffffe, 0x7fffffff, 0x80000000, 0x80000001, 0xffffffff, 0xfffffffe };
    switch ( rnd( 3 ) )
    {
        case 0: return e[ rnd( _countof( e ) ) ];
        case 1: return rnd( 256 );
        default: return (uint32_t) rng();
    }
} //edge

static int32_t small_edge() // for immediates
{
    static const int32_t e[] = { 0, 1, -1, 2, 3, 4, 31, 32, 4095, -4096 };
    return rnd( 2 ) ? e[ rnd( _countof( e ) ) ] : (int32_t) rnd( 8192 ) - 4096;
} //small_edge

// a register that instructions can change

static uint32_t random_rd()
{
    for ( ;; )
    {
        uint32_t r = rnd( 32 );
        if ( 2 != r && 3 != r && sp != r && fp != r )
            return r;
    }
} //random_rd

// A register number for 8-byte loads. Odd numbers are the same as the even number below them.

static uint32_t random_rd_pair()
{
    for ( ;; )
    {
        uint32_t r = rnd( 32 );
        if ( 1 != r / 2 && sp / 2 != r / 2 && fp / 2 != r / 2 )
            return r;
    }
} //random_rd_pair

static uint32_t operand2() { return rnd( 2 ) ? imm13( small_edge() ) : rnd( 32 ); }

// One instruction that isn't a branch. It's safe to execute or skip, including when it's in a delay slot.

static uint32_t one()
{
    static const uint32_t common[] = { 0, 1, 2, 3, 4, 5, 6, 7, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x25, 0x26, 0x27 };
    static const uint32_t other[] = { 8, 0xc, 0x18, 0x1c, 0xa, 0xb, 0xe, 0xf, 0x1a, 0x1b, 0x1e, 0x1f, 0x20, 0x21, 0x24, 0x24, 0x3b };
    static const uint32_t loads[] = { 0, 1, 2, 9, 0xa, 0xd, 0xf };
    static const uint32_t stores[] = { 4, 5, 6, 7 };
    static const uint32_t float_memory[] = { 0x20, 0x21, 0x23, 0x24, 0x25, 0x27 };
    static const uint32_t single[] = { 1, 5, 9, 0x29, 0x41, 0x45, 0x49, 0x4d, 0xc4, 0xd1 };
    static const uint32_t both[] = { 0x2a, 0x42, 0x46, 0x4a, 0x4e, 0x69, 0xc6, 0xc8, 0xc9, 0xd2 };
    static const uint32_t quad[] = { 0x2b, 0x43, 0x47, 0x4b, 0x4f, 0x6e, 0xc7, 0xcb, 0xcc, 0xcd, 0xce, 0xd3 };

    // base registers never change, and g0 is always 0, so addresses are always near a pointer
    uint32_t address = ( pointers[ rnd( _countof( pointers ) ) ] << 14 ) | ( rnd( 4 ) ? imm13( (int32_t) rnd( 8192 ) - 4096 ) : 0 );
    if ( 0 == ( address & 0x2000 ) && rnd( 2 ) )
        address = ( address >> 14 ); // rs1 is g0 and rs2 is the pointer

    switch ( rnd( 20 ) )
    {
        case 0: case 1: case 2: case 3: case 4: case 5:
            return enc( 2, random_rd(), common[ rnd( _countof( common ) ) ], rnd( 32 ), operand2() );
        case 6: case 7: case 8:
            return enc( 2, random_rd(), other[ rnd( _countof( other ) ) ], rnd( 32 ), operand2() );
        case 9:
            if ( rnd( 2 ) )
                return ( random_rd() << 25 ) | ( 4 << 22 ) | rnd( 1 << 22 );             // sethi
            if ( rnd( 2 ) )                                                             // y
                return rnd( 2 ) ? enc( 2, random_rd(), 0x28, 0, 0 ) : enc( 2, 0, 0x30, rnd( 32 ), operand2() );
            return rnd( 2 ) ? enc( 2, 0, 0x28, 15, 0 ) : enc( 2, 0, 0x30, 0, imm13( (int32_t) rnd( 3 ) - 1 ) );
        case 10: case 11:
            if ( 0 == rnd( 5 ) )
                return enc( 3, random_rd_pair(), 3, 0, address );                       // ldd
            return enc( 3, random_rd(), loads[ rnd( _countof( loads ) ) ], 0, address );
        case 12: case 13: return enc( 3, rnd( 32 ), stores[ rnd( _countof( stores ) ) ], 0, address );
        case 14: return enc( 3, rnd( 32 ), float_memory[ rnd( _countof( float_memory ) ) ], 0, address );
        case 15: return enc( 2, rnd( 32 ), 0x34, rnd( 32 ), ( single[ rnd( _countof( single ) ) ] << 5 ) | rnd( 32 ) );
        case 16: return enc( 2, rnd( 16 ) * 2, 0x34, rnd( 16 ) * 2, ( both[ rnd( _countof( both ) ) ] << 5 ) | ( rnd( 16 ) * 2 ) );
        case 17:
            if ( 0 == rnd( 4 ) )
                return enc( 2, rnd( 8 ) * 4, 0x34, rnd( 8 ) * 4, ( quad[ rnd( _countof( quad ) ) ] << 5 ) | ( rnd( 8 ) * 4 ) );
            return enc( 2, 0, 0x35, rnd( 8 ) * 4, ( ( 0x51 + rnd( 3 ) + 4 * rnd( 2 ) ) << 5 ) | ( rnd( 4 ) ? rnd( 8 ) * 4 : 0 ) );
        case 18:
            if ( 0 == rnd( 4 ) )
                return enc( 2, rnd( 16 ), 0x3a, 0, imm13( 3 ) );                         // conditionally trap to flush windows
            return enc( 2, sp, 0x3c, sp, imm13( -64 * (int32_t) ( 1 + rnd( 3 ) ) ) );    // save
        default: return enc( 2, random_rd(), 0x3d, rnd( 32 ), operand2() );              // restore
    }
} //one

/*
    A sequence of instructions, some of which are branches to others later in it. A branch can be in the delay slot of another.
    Every branch is forward so the sequence always ends: two steps later, the lower of pc and npc is always larger.
*/

static void sequence()
{
    uint32_t count = 2 + rnd( 12 );
    for ( uint32_t i = 0; i < count; i++ )
    {
        if ( rnd( 3 ) )
        {
            emit( one() );
            continue;
        }
        uint32_t distance = 1 + rnd( count - i );
        uint32_t kind = rnd( 10 );
        if ( 0 == kind )
            emit( ( 1u << 30 ) | distance );                                            // call
        else
            emit( enc_branch( ( kind < 4 ) ? 6 : 2, rnd( 16 ), rnd( 2 ), (int32_t) distance ) );
    }
    emit( nop );
    emit( nop );
} //sequence

static void load_constant( uint32_t reg, uint32_t value )
{
    emit( ( reg << 25 ) | ( 4 << 22 ) | ( value >> 10 ) );          // sethi
    emit( enc( 2, reg, 2, reg, 0x2000 | ( value & 0x3ff ) ) );      // or
} //load_constant

// The program file is little-endian on every host.

static FILE * program_file;

static void put_file( uint32_t v )
{
    for ( int i = 0; i < 4; i++ )
        fputc( (int) ( v >> ( 8 * i ) ) & 255, program_file );
} //put_file

static uint32_t get_file()
{
    uint32_t v = 0;
    for ( int i = 0; i < 4; i++ )
        v |= (uint32_t) (uint8_t) fgetc( program_file ) << ( 8 * i );
    return v;
} //get_file

static uint32_t float_edge()
{
    static const uint32_t f[] = { 0, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00001, 0x7f800001, 1, 0x807fffff, 0x7f7fffff, 0x4f000000, 0xcf000000,
                                  0x3ff00000, 0xbff00000, 0x7ff00000, 0xfff00000, 0x7ff80000, 0x7ff00001, 0x41e00000, 0xc1e00000, 0x3fff0000, 0x7fff0000, 0x7fff8000, 0x401e0000 };
    if ( rnd( 2 ) )
        return f[ rnd( _countof( f ) ) ];
    if ( rnd( 3 ) )
    {
        float y = (float) ( (int) rnd( 20000 ) - 10000 ) / 7;
        uint32_t u;
        memcpy( &u, &y, 4 );
        return u;
    }
    return (uint32_t) rng();
} //float_edge

static void dump_program()
{
    // Finish with a jump to the exit trap. It's far away, in either direction, to test large offsets.
    bool low = rnd( 2 );
    uint32_t start = low ? 0x2000 : 0x30000 + 4 * rnd( 0x800 );
    code.clear();
    for ( int k = 1 + rnd( 8 ); k > 0; k-- )
    {
        sequence();
        if ( 0 == rnd( 4 ) ) // divide with y as the sign extension of the dividend, like compilers do
        {
            static const uint32_t dividends[] = { 0x80000000, 0x7fffffff, 0xffffffff, 0, 1 };
            load_constant( 5, rnd( 2 ) ? dividends[ rnd( _countof( dividends ) ) ] : edge() );
            emit( enc( 2, 4, 0x27, 5, imm13( 31 ) ) );                                  // sra
            emit( enc( 2, 0, 0x30, 4, imm13( 0 ) ) );                                   // wry
            emit( enc( 2, random_rd(), rnd( 4 ) ? 0xf : 0x1f, 5, rnd( 2 ) ? imm13( (int32_t) rnd( 5 ) - 2 ) : operand2() ) );
        }
        if ( 0 == rnd( 4 ) ) // jmpl over an instruction
        {
            uint32_t here = guest_base + start + 4 * (uint32_t) code.size();
            load_constant( 5, here + 20 );
            emit( enc( 2, random_rd(), 0x38, 5, rnd( 2 ) ? imm13( 0 ) : 0 ) );
            emit( one() );
            emit( one() );
        }
    }

    uint32_t here = start + 4 * (uint32_t) code.size();
    uint32_t target = low ? 0x30000 + 4 * rnd( 0x3000 ) : 0x1000 + 4 * rnd( 0x3000 );
    int32_t distance = ( (int32_t) target - (int32_t) here ) / 4;
    switch ( rnd( 4 ) )
    {
        case 0: emit( enc_branch( rnd( 2 ) ? 2 : 6, 8, rnd( 2 ), distance ) ); break;
        case 1: emit( ( 1u << 30 ) | ( (uint32_t) distance & 0x3fffffff ) ); break;
        case 2: // the condition is true
            emit( enc( 2, 0, 0x14, 0, 0 ) );
            emit( enc_branch( 2, 1, rnd( 2 ), distance - 1 ) );
            break;
        default:
            load_constant( 5, guest_base + target + 8 );
            emit( enc( 2, random_rd(), 0x38, 5, imm13( -8 ) ) );
            break;
    }
    emit( one() );

    put_file( start );
    put_file( target );
    put_file( (uint32_t) code.size() );
    for ( size_t i = 0; i < code.size(); i++ )
        put_file( code[ i ] );
    for ( uint32_t i = 0; i < 32; i++ )
    {
        uint32_t v = edge();
        if ( 0 == i )
            v = 0;
        else if ( sp == i || fp == i )
            v = stack_middle;
        else if ( 2 == i || 3 == i )
            v = guest_base + data_start + 0x1800 + rnd( data_size - 0x3000 );
        put_file( v );
    }
    for ( int i = 0; i < 32; i++ )
        put_file( float_edge() );
    put_file( edge() );                                             // y
    put_file( rnd( 16 ) << 20 );                                    // condition codes
    put_file( ( rnd( 4 ) << 10 ) | ( rnd( 4 ) << 30 ) );            // fsr
} //dump_program

static void play_program( const vector<uint8_t> & initial, bool run, bool show )
{
    uint32_t start = get_file();
    uint32_t target = get_file();
    code.resize( get_file() );
    for ( size_t i = 0; i < code.size(); i++ )
        code[ i ] = get_file();
    uint32_t regs[ 32 ], fregs[ 32 ];
    for ( int i = 0; i < 32; i++ )
        regs[ i ] = get_file();
    for ( int i = 0; i < 32; i++ )
        fregs[ i ] = get_file();
    uint32_t y = get_file();
    uint32_t icc = get_file();
    uint32_t fsr = get_file();
    if ( !run )
        return;
    if ( 0x00c00000 == ( icc & 0x00c00000 ) ) // a result can't be both zero and negative
        icc &= ~ ( 1u << 23 );

    vector<uint8_t> mem = initial;
    Sparc cpu( mem, guest_base, guest_base + start, 0x1000, guest_base + guest_size );
    for ( size_t i = 0; i < code.size(); i++ )
        cpu.setui32( guest_base + start + 4 * (uint32_t) i, code[ i ] );
    cpu.setui32( guest_base + target, exit_trap );
    cpu.setui32( guest_base + target + 4, nop );
    cpu.setui32( guest_base + target + 8, nop ); // emulation ends after reading, but not executing, the next instruction
    for ( uint32_t i = 0; i < stack_size; i += 4 )
        cpu.setui32( guest_base + stack_start + i, stack_middle );

    for ( uint32_t i = 0; i < 32; i++ )
        cpu.Sparc_reg( i ) = regs[ i ];
    memcpy( cpu.fregs, fregs, sizeof( fregs ) );
    cpu.y = y;
    cpu.psr |= icc;
    cpu.fsr = fsr;
    cpu.wim = 2; // as sparcos does
    uint64_t count = cpu.run();

    uint64_t h = 1469598103934665603ull;
    #define MIX( v ) h = ( h ^ (uint64_t) ( v ) ) * 1099511628211ull, h ^= h >> 29
    MIX( cpu.psr );
    MIX( cpu.wim );
    MIX( cpu.y );
    MIX( cpu.fsr );
    MIX( cpu.pc );
    MIX( cpu.npc );
    MIX( count );
    uint32_t cwp = cpu.get_cwp();
    for ( uint32_t w = 0; w < cpu.NWINDOWS; w++ )
    {
        cpu.set_cwp( w );
        for ( uint32_t i = 0; i < 32; i++ )
            MIX( cpu.Sparc_reg( i ) );
    }
    cpu.set_cwp( cwp );
    memcpy( fregs, cpu.fregs, sizeof( fregs ) );
    for ( int i = 0; i < 32; i++ )
        MIX( fregs[ i ] );
    for ( uint32_t i = 0; i < guest_size; i += 4 )
        MIX( cpu.getui32( guest_base + i ) );

    if ( !show )
    {
        printf( "%016llx\n", (unsigned long long) h );
        return;
    }
    for ( size_t i = 0; i < code.size(); i++ )
        printf( "%x: %08x\n", guest_base + start + 4 * (uint32_t) i, code[ i ] );
    for ( uint32_t i = 0; i < 32; i++ )
        printf( "r%u %08x f%u %08x\n", i, cpu.Sparc_reg( i ), i, fregs[ i ] );
    printf( "pc %x npc %x psr %x wim %x y %x fsr %x count %llu hash %016llx\n", cpu.pc, cpu.npc, cpu.psr, cpu.wim, cpu.y, cpu.fsr,
            (unsigned long long) count, (unsigned long long) h );
} //play_program

int main( int argc, char ** argv )
{
    bool dump = argc > 1 && !strcmp( argv[ 1 ], "dump" );
    if ( argc < ( dump ? 5 : 3 ) )
    {
        printf( "usage: fuzz dump file count seed | fuzz play file [program]\n" );
        return 1;
    }
    program_file = fopen( argv[ 2 ], dump ? "wb" : "rb" );
    if ( !program_file )
    {
        printf( "can't open %s\n", argv[ 2 ] );
        return 1;
    }

    if ( dump )
    {
        uint32_t count = (uint32_t) strtoul( argv[ 3 ], 0, 10 );
        uint64_t seed = strtoull( argv[ 4 ], 0, 10 );
        put_file( count );
        for ( uint32_t i = 0; i < count; i++ )
        {
            rng.seed( seed * 1000003 + i );
            dump_program();
        }
    }
    else
    {
        vector<uint8_t> initial( guest_size );
        uint32_t x = 12345;
        for ( size_t i = 0; i < initial.size(); i++ )
        {
            x = x * 1103515245u + 12345u;
            initial[ i ] = (uint8_t) ( x >> 16 );
        }
        uint32_t count = get_file();
        uint32_t show = argc > 3 ? (uint32_t) strtoul( argv[ 3 ], 0, 10 ) : count;
        for ( uint32_t i = 0; i < count; i++ )
            play_program( initial, show == count || show == i, show == i );
    }
    fclose( program_file );
    return 0;
} //main

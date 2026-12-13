#include <djl_os.hxx>

struct Sparc;

// callbacks from the cpu to the emulator

extern void emulator_invoke_svc( Sparc & cpu );                                                // called when the linux-style syscall instruction is executed
extern void emulator_invoke_sparc_trap5( Sparc & cpu );                                        // called for trap #5 overflow of register window from save
extern void emulator_invoke_sparc_trap6( Sparc & cpu );                                        // called for trap #6 underflow of register window from restore
extern const char * emulator_symbol_lookup( uint32_t address, uint32_t & offset );             // returns the best guess for a symbol name and offset for the address
extern void emulator_hard_termination( Sparc & cpu, const char *pcerr, uint64_t error_value ); // show an error and exit

// SPARC quad (IEEE binary128) math always uses the bundled Berkeley SoftFloat, on every
// host and compiler, so results are identical and correctly rounded everywhere. Host
// implementations differ: e.g. Ubuntu 22.04's libquadmath sqrtq( 2 ) is off by one ulp.
// Builds must compile and link third_party/softfloat (see tools/build-host.sh).
#include "sparc_quad.hxx"
#define HAS_QUADFP_PRECISION 1
#define USE_QUADMATH 0

// The fast tier is a second instruction loop for common instructions. See run_fast() in sparc.cxx.
// It jumps to addresses of labels, which MSVC doesn't support. Define SPARC_NO_FAST_TIER to turn it off.

#if defined( NDEBUG ) && defined( __GNUC__ ) && !defined( SPARC_NO_FAST_TIER )
    #define SPARC_FAST_TIER 1
#endif

struct Sparc
{
    bool trace_instructions( bool trace );         // enable/disable tracing each instruction
    void end_emulation( void );                    // make the emulator return at the start of the next instruction
    uint64_t run( void );                          // execute the instruction stream
    void trace_fregs();                            // debug trace the contents of the floating point registers

    Sparc( vector<uint8_t> & memory, uint32_t base_address, uint32_t start, uint32_t stack_commit, uint32_t top_of_stack )
    {
        reset( memory, base_address, start, stack_commit, top_of_stack );
    } //Sparc

    void reset( vector<uint8_t> & memory, uint32_t base_address, uint32_t start, uint32_t stack_commit, uint32_t top_of_stack )
    {
        memset( this, 0, sizeof( *this ) );
        wim = 0xffffffff;                          // set to this on reset then the OS owns its value
        stack_size = stack_commit;                 // remember how much of the top of RAM is allocated to the stack
        stack_top = top_of_stack;                  // where the stack started
        base = base_address;                       // lowest valid address in the app's address space, maps to offset 0 in mem. If not 0, can't update trap vectors.
        mem = memory.data();                       // save the pointer, but don't take ownership
        mem_size = (uint32_t) memory.size();       // how much RAM is allocated for the cpu
        beyond_mem = mem + memory.size();          // addresses beyond and later are illegal
        membase = mem - base;                      // real pointer to the start of the app's memory (prior to offset)

        if ( 0 != start )
        {
            npc = pc = start;                      // app start address
                                                   //               impl         version       enable FP    enable traps current window pointer is 0
            psr = (uint32_t) ( ( 0xd << 28 ) | ( 1 << 24 ) | ( 1 << 12 ) | ( 1 << 5 ) | 0 ); // reasonable defaults
            Sparc_reg( 14 ) = top_of_stack;
        }
        assert( ( NWINDOWS >= 3 ) && ( NWINDOWS <= 32 ) );
    } //Sparc

    inline uint32_t getui32( uint32_t o )
    {
        uint32_t x;
        memcpy( &x, getmem( o ), sizeof( x ) );
        #ifdef TARGET_BIG_ENDIAN
            return x;
        #else
            return flip_endian32( x );
        #endif
    } //getui32

    inline uint16_t getui16( uint32_t o )
    {
        uint16_t x;
        memcpy( &x, getmem( o ), sizeof( x ) );
        #ifdef TARGET_BIG_ENDIAN
            return x;
        #else
            return flip_endian16( x );
        #endif
    } //getui16

    inline uint8_t getui8( uint32_t o ) { return * (uint8_t *) getmem( o ); }

    inline void setui32( uint32_t o, uint32_t val )
    {
        #ifndef TARGET_BIG_ENDIAN
            val = flip_endian32( val );
        #endif
        memcpy( getmem( o ), &val, sizeof( val ) );
    } //setui32

    inline void setui16( uint32_t o, uint16_t val )
    {
        #ifndef TARGET_BIG_ENDIAN
            val = flip_endian16( val );
        #endif
        memcpy( getmem( o ), &val, sizeof( val ) );
    } //setui16

    inline void setui8( uint32_t o, uint8_t val ) { * (uint8_t *) getmem( o ) = val; }

    inline uint32_t get_vm_address( uint32_t offset )
    {
        return base + offset;
    } //get_vm_address

    inline uint8_t * getmem( uint32_t offset )
    {
        #ifdef NDEBUG
            return membase + offset;
        #else
            uint8_t * r = membase + offset;

            if ( r >= beyond_mem )
                emulator_hard_termination( *this, "memory reference beyond address space:", offset );

            if ( r < mem )
                emulator_hard_termination( *this, "memory reference prior to address space:", offset );

            return r;
        #endif
    } //getmem

    uint32_t host_to_vm_address( void * p )
    {
        return (uint32_t) ( (uint8_t *) p - mem + base );
    } //host_to_vm_address

    bool is_address_valid( uint32_t offset )
    {
        uint8_t * r = membase + offset;
        return ( ( r < beyond_mem ) && ( r >= mem ) );
    } //is_address_valid

    inline uint32_t getoffset( uint32_t address )
    {
        return address - base;
    } //getoffset

    uint32_t next_save_cwp( uint32_t w ) { return ( 0 == w ) ? ( NWINDOWS - 1 ) : ( w - 1 ); }
    uint32_t next_restore_cwp( uint32_t w ) { return ( ( NWINDOWS - 1 ) == w ) ? 0 : ( w + 1 ); }

    inline uint32_t get_cwp()
    {
        return ( psr & 0x1f );
    } //get_cwp

    inline void set_cwp( uint32_t x )
    {
        assert( x < NWINDOWS );
        uint32_t old = get_cwp();
        if ( old == x )
            return;

        // a window's outputs are the inputs of the window below it

        memcpy( & windows[ old * 16 ], & regs[ 16 ], 16 * sizeof( uint32_t ) );
        memcpy( & windows[ next_save_cwp( old ) * 16 + 8 ], & regs[ 8 ], 8 * sizeof( uint32_t ) );
        memcpy( & regs[ 16 ], & windows[ x * 16 ], 16 * sizeof( uint32_t ) );
        memcpy( & regs[ 8 ], & windows[ next_save_cwp( x ) * 16 + 8 ], 8 * sizeof( uint32_t ) );
        psr = ( psr & ~ 0x1f ) | x;
    } //set_cwp

    uint32_t regs[ 32 ];                           // the current window's registers: 8 each of global, output, local, and input
    const static uint32_t NWINDOWS = 8;            // 3..32. 8 is typical for SPARC V8 implementations. 3 for test coverage. 32 for performance.
    uint32_t windows[ NWINDOWS * 16 ];             // 8 local then 8 input registers per window. Stale for registers now in regs
    uint32_t psr;                                  // processor state register. includes 5 bits for cwp
    uint32_t wim;                                  // window invalid mask
    uint32_t tbr;                                  // trap base register. initialized to 0
    uint32_t y;                                    // multiply/divide register
    uint32_t pc;                                   // program counter
    uint32_t npc;                                  // next program counter

    alignas(16) float fregs[ 32 ];                 // 32 32-bit floating point registers. Also 16 64-bit doubles and 8 128-bit quad floats
    uint32_t fsr;                                  // floating-point state register

    inline uint32_t & Sparc_psr() { return psr; }
    inline uint32_t & Sparc_wim() { return wim; }
    inline uint32_t & Sparc_tbr() { return tbr; }

    uint32_t & Sparc_reg( uint32_t reg )
    {
        assert( reg < 32 ); // 8 each of global, output, local, and input
        return regs[ reg ];
    } //Sparc_reg

    // ABI spill slots are guest memory, including when read by a stack unwinder.
    void spill_window()
    {
        uint32_t sp = Sparc_reg( 14 );
        for ( uint32_t r = 16; r < 32; ++r )
            setui32( sp + ( r - 16 ) * 4, Sparc_reg( r ) );
    }

    void fill_window()
    {
        uint32_t sp = Sparc_reg( 14 );
        for ( uint32_t r = 16; r < 32; ++r )
            Sparc_reg( r ) = getui32( sp + ( r - 16 ) * 4 );
    }

    inline void setflag_c( bool f ) { psr &= ~( 1 << 20 ); psr |= ( ( 0 != f ) << 20 ); } // syscall success/failure is here

private:
    uint32_t opcode;                               // the currently executing opcode found at pc
    uint8_t * mem;                                 // RAM for the cpu is here
    uint8_t * beyond_mem;                          // first byte beyond the RAM
    uint32_t base;                                 // base address of the process per the elf file
    uint8_t * membase;                             // host pointer to base of vm's memory (mem - base) to make getmem() faster
    uint32_t stack_size;
    uint32_t stack_top;
    uint32_t mem_size;
    uint64_t cycles_so_far;                        // just an instruction count for now

    inline uint32_t opbits( uint32_t lowbit, uint32_t len ) const
    {
        uint32_t val = ( opcode >> lowbit );
        assert( 16 != len ); // the next line of code wouldn't work but there are no callers that do this
        return ( val & ( ( 1 << len ) - 1 ) );
    } //opbits

    inline uint32_t opbit( uint32_t bit ) const { return ( 1 & ( opcode >> bit ) ); }

    inline static int32_t sign_extend( uint32_t x, uint32_t high_bit )
    {
        assert( high_bit < 31 );
        x &= ( 1 << ( high_bit + 1 ) ) - 1; // clear bits above the high bit since they may contain noise
        const int32_t m = ( (uint32_t) 1 ) << high_bit;
        return ( x ^ m ) - m;
    } //sign_extend

    inline void setflag_v( bool f ) { psr &= ~( 1 << 21 ); psr |= ( ( 0 != f ) << 21 ); }
    inline void setflag_z( bool f ) { psr &= ~( 1 << 22 ); psr |= ( ( 0 != f ) << 22 ); }
    inline void setflag_n( bool f ) { psr &= ~( 1 << 23 ); psr |= ( ( 0 != f ) << 23 ); }

    inline bool flag_c() { return ( 0 != ( psr & ( 1 << 20 ) ) ); }
    inline bool flag_v() { return ( 0 != ( psr & ( 1 << 21 ) ) ); }
    inline bool flag_z() { return ( 0 != ( psr & ( 1 << 22 ) ) ); }
    inline bool flag_n() { return ( 0 != ( psr & ( 1 << 23 ) ) ); }

    inline void set_zn( uint32_t x )
    {
        setflag_z( 0 == x );
        setflag_n( 0 != ( 0x80000000 & x ) );
    } //set_zn

    inline void clear_cv()
    {
        psr &= ~ ( 3 << 20 );
    } //clear_cv

    static inline uint32_t get_bit32( uint32_t x, uint32_t bit_number )
    {
        assert( bit_number < 32 );
        return ( ( x >> bit_number ) & 1 );
    } //get_bit32

    static inline uint32_t get_bits32( uint32_t x, uint32_t lowbit, uint32_t len )
    {
        uint32_t val = ( x >> lowbit );
        assert( 32 != len ); // the next line of code wouldn't work but there are no callers that do this
        return ( val & ( ( 1 << len ) - 1 ) );
    } //get_bits32

    inline float getfloat( uint32_t o )
    {
        uint32_t u = getui32( o );
        float f; memcpy( &f, &u, sizeof( f ) ); return f;
    } //getfloat

    inline void setfloat( uint32_t o, float fval ) { uint32_t u; memcpy( &u, &fval, sizeof( u ) ); setui32( o, u ); }

    static inline uint64_t flip_dwords64( uint64_t x )
    {
        return ( x >> 32 ) | ( x << 32 );
    } //flip_dwords64

    inline void set_freg( uint32_t fr, float f ) { fregs[ fr ] = f; }
    inline float get_freg( uint32_t fr ) { return fregs[ fr ]; }

    inline void set_dreg( uint32_t fr, double d )
    {
        assert( 0 == ( fr & 1 ) );
        #ifdef TARGET_BIG_ENDIAN
            memcpy( &fregs[ fr ], &d, sizeof( d ) );
        #else
            uint64_t bits; memcpy( &bits, &d, sizeof( bits ) );
            bits = flip_dwords64( bits );
            memcpy( &fregs[ fr ], &bits, sizeof( bits ) );
        #endif
    } //set_dreg

    inline double get_dreg( uint32_t fr )
    {
        assert( 0 == ( fr & 1 ) );
        #ifdef TARGET_BIG_ENDIAN
            double d; memcpy( &d, &fregs[ fr ], sizeof( d ) ); return d;
        #else
            uint64_t bits; memcpy( &bits, &fregs[ fr ], sizeof( bits ) );
            bits = flip_dwords64( bits );
            double d; memcpy( &d, &bits, sizeof( d ) ); return d;
        #endif
    } //get_dreg

    static inline void flip_dwords128( uint32_t * pto, uint32_t * pfrom )
    {
        pto[ 0 ] = pfrom[ 3 ];
        pto[ 1 ] = pfrom[ 2 ];
        pto[ 2 ] = pfrom[ 1 ];
        pto[ 3 ] = pfrom[ 0 ];
    } //flip_dwords128

    inline void set_qreg( uint32_t fr, quadfp_t q )
    {
        assert( 0 == ( fr & 3 ) );

        #ifdef TARGET_BIG_ENDIAN
            memcpy( &fregs[ fr ], &q, sizeof( q ) );
        #else
            #if HAS_QUADFP_PRECISION
                flip_dwords128( (uint32_t *) & fregs[ fr ], (uint32_t *) & q );
            #else
                memcpy( &fregs[ fr ], &q, sizeof( q ) ); // wrong in many ways
            #endif
        #endif
    } //set_qreg
    
    inline quadfp_t get_qreg( uint32_t fr )
    {
        assert( 0 == ( fr & 3 ) );

        #ifdef TARGET_BIG_ENDIAN
            quadfp_t q; memcpy( &q, &fregs[ fr ], sizeof( q ) ); return q;
        #else
            #if HAS_QUADFP_PRECISION
                quadfp_t q;
                flip_dwords128( (uint32_t *) &q, (uint32_t *) & fregs[ fr ] );
                return q;
            #else
                quadfp_t q; memcpy( &q, &fregs[ fr ], sizeof( q ) ); return q; // wrong in many ways
            #endif
        #endif
    } //get_qreg

    inline uint32_t get_fcc() { return get_bits32( fsr, 10, 2 ); }
    inline uint32_t get_rounding_mode() { return get_bits32( fsr, 30, 2 ); }

    inline void set_fcc( uint32_t fcc )
    {
        fsr &= ~ ( 3 << 10 );
        fsr |= ( fcc << 10 );
    } //set_fcc

#ifdef SPARC_FAST_TIER
    uint64_t run_fast( uint32_t & delay );
#endif

    void handle_trap( uint32_t trap );
    template < typename T > uint32_t compare_floating( T a, T b, bool NaN_trap = false );
    void trace_state( void );                  // trace the machine current status
    void unhandled( void );
    const char * render_flags( void );
    const char render_fflag( void );
    bool check_condition( uint32_t cond );
    bool check_fcondition( uint32_t cond );
    void trace_canonical( const char * instruction, bool shift = false );
    void trace_ld_canonical( const char * instruction, bool fp = false );
    void trace_st_canonical( const char * instruction, bool fp = false );
    const char * condition_string( uint32_t cond );
    const char * fcondition_string( uint32_t cond );
};


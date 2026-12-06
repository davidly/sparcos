// Configuration shared by MSVC and GNU cross-builds of the binary128 subset.
#if defined(_MSC_VER) || (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
#define LITTLEENDIAN 1
#endif
#define INLINE static inline
#if defined(_MSC_VER)
#define THREAD_LOCAL __declspec(thread)
#elif defined(__m68k__)
// The bare-metal m68k/newlib target has no TLS. Each emulator is single-threaded.
#define THREAD_LOCAL
#else
#define THREAD_LOCAL __thread
#endif

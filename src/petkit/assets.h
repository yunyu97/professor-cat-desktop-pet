/* Puts files into the program: ASSET(id, "name", "path") for each file, then the table. */
#if defined(_WIN32)
#define AS_SECTION ".section .rdata,\"dr\"\n"
#define AS_SYM(id) #id
#define AS_BACK ".text\n"
#elif defined(__APPLE__)
#define AS_SECTION ".const_data\n"
#define AS_SYM(id) "_" #id
#define AS_BACK ".text\n"
#else
#define AS_SECTION ".section .rodata\n"
#define AS_SYM(id) #id
#define AS_BACK ".text\n"
#endif
#define ASSET_DATA(id, name, path) \
    __asm__(AS_SECTION ".globl " AS_SYM(as_##id) "\n.globl " AS_SYM(ae_##id) "\n.balign 16\n" AS_SYM(as_##id) ":\n.incbin \"" path "\"\n" \
            AS_SYM(ae_##id) ":\n.byte 0\n" AS_BACK); \
    extern const unsigned char as_##id[], ae_##id[];
#define ASSET_ROW(id, name, path) {name, as_##id, ae_##id},

/* The 68000 core includes setjmp.h but only uses it for address-error emulation, which Geolith has
 * switched off (M68K_EMULATE_ADDRESS_ERROR). WebAssembly has no setjmp, so declare just enough to
 * compile; a longjmp would stop the program rather than continue wrongly. */
#ifndef SHIM_SETJMP_H
#define SHIM_SETJMP_H
typedef int jmp_buf[1];
#define setjmp(env) ((void)(env), 0)
#define longjmp(env, value) __builtin_trap()
#endif

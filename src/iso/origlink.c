/* What both builds of the game logic share (ISO.R32 and the test-only ISO_shell.r32): where the
 * original is mapped, the debug output, the calls into code that may change EBX, ESI or EDI,
 * and the table of ported functions (ported.h; native.c sorts an index of it for FN()). */
#include "orig.h"
#include "iso.h" /* prototypes of everything in ported.h */
#include <stdarg.h>
#include "strfmt.h"
#include "platform.h"

uint8_t *g_orig;

void rt_debug(const char *fmt, ...)
{
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    str_vprintf(buf, fmt, ap);
    va_end(ap);
    plat_debug_print(buf);
}

#if UINTPTR_MAX == 0xffffffffu
__attribute__((naked)) uint32_t __cdecl orig_call2_unsafe(void *fn, uint32_t a, uint32_t b)
{
    (void)fn, (void)a, (void)b;
    __asm__ volatile("pushl %ebx\n\t"
                     "pushl %esi\n\t"
                     "pushl %edi\n\t"
                     "pushl %ebp\n\t"
                     "movl 20(%esp), %eax\n\t" /* fn */
                     "pushl 28(%esp)\n\t"      /* b */
                     "pushl 28(%esp)\n\t"      /* a */
                     "call *%eax\n\t"           /* stdcall: pops a and b */
                     "popl %ebp\n\t"
                     "popl %edi\n\t"
                     "popl %esi\n\t"
                     "popl %ebx\n\t"
                     "ret");
}

/* Same for any number of arguments: stdcall fn(args[0], ..., args[n-1]) */
__attribute__((naked)) uint32_t __cdecl orig_stdcall_unsafe(void *fn, uint32_t n, const uint32_t *args)
{
    (void)fn, (void)n, (void)args;
    __asm__ volatile("pushl %ebx\n\t"
                     "pushl %esi\n\t"
                     "pushl %edi\n\t"
                     "pushl %ebp\n\t"
                     "movl %esp, %ebp\n\t"   /* the stack is restored from here: some */
                     "movl 20(%ebp), %eax\n\t" /* routines remove the wrong number of */
                     "movl 24(%ebp), %ecx\n\t" /* arguments (0x10060c14 -> 0x1005fcec) */
                     "movl 28(%ebp), %edx\n\t"
                     "1: testl %ecx, %ecx\n\t"
                     "jz 2f\n\t"
                     "decl %ecx\n\t"
                     "pushl (%edx,%ecx,4)\n\t"
                     "jmp 1b\n\t"
                     "2: call *%eax\n\t"
                     "movl %ebp, %esp\n\t"
                     "popl %ebp\n\t"
                     "popl %edi\n\t"
                     "popl %esi\n\t"
                     "popl %ebx\n\t"
                     "ret");
}
#else
#include "unsafecall64.h"
#endif

const Hook g_ported[] = {
#define PORTED(addr, name) {addr, (void *)name, #name},
#include "ported.h"
#undef PORTED
    {0, NULL, NULL},
};

const uint32_t g_ported_count = sizeof g_ported / sizeof *g_ported - 1;

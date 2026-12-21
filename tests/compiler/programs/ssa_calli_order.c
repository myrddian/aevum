/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x2A
// An indirect call whose target is loaded last, on top of the stack, while its one argument is a
// value made earlier that lives on (&frame[21], stored through again after the call). The SSA
// lowering may take a two-operand operation's second operand in place and push the first after
// it, then exchange them; the call emitter never exchanges, so a call must not be reversed, or
// CALLI jumps to its argument. The void statements keep the block straight, as in the kernel's
// protected system call dispatcher, where ((void)0) probes first exposed this.

typedef int (*Fn)(unsigned *);

typedef struct {
    unsigned pad[2];
    Fn call;
} Service;

static int add(unsigned *a)
{
    return (int)(a[0] + a[1]);
}

static Service one = { { 0u, 0u }, &add };
static Service *table[1] = { &one };

static int via(unsigned *frame)
{
    Service *service = table[frame[20]];
    int result;

    ((void)0);
    result = service->call(&frame[21]);
    ((void)0);
    frame[21] = (unsigned)result;
    return result;
}

int main(void)
{
    unsigned frame[24];
    int i;

    for (i = 0; i < 24; i++) {
        frame[i] = 0u;
    }
    frame[21] = 40u;
    frame[22] = 2u;
    return via(frame) == 42 && frame[21] == 42u ? 42 : 0;
}

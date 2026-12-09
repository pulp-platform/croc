// Copyright (c) 2026 ETH Zurich and University of Bologna.
// Licensed under the Apache License, Version 2.0, see LICENSE for details.
// SPDX-License-Identifier: Apache-2.0
//
// Authors:
// - Roberto Neri <roberto.neri9@unibo.it>

// Directed check of the bootrom trap wrapper.
//
// The interrupted code holds known values in all 16 caller-saved registers (ra, t0-t6, a0-a7) and
// spins until a timer interrupt has been taken. The bootrom wrapper itself overwrites ra, t0, t1
// and a0, and the C handler overwrites all of them, as any compiled handler may. Only the wrapper
// can bring them back, so every value must be intact after the interrupt. The old wrapper, which
// saved only the RV32E set (ra, t0-t2, a0-a5), loses t3-t6, a6 and a7.

#include "util.h"
#include "obi_timer.h"
#include "config.h"

#define ROUNDS 4
#define NREGS  16

static volatile uint32_t irq_n;

void croc_interrupt_handler(uint32_t cause) {
    if (cause == IRQ_OBI_TIMER) {
        obi_timer_clear_expired();
        irq_n++;
    }
    // What a compiled handler is allowed to do with the caller-saved registers
    asm volatile("li ra, 0xbad00001\n"
                 "li t0, 0xbad00005\n"
                 "li t1, 0xbad00006\n"
                 "li t2, 0xbad00007\n"
                 "li a0, 0xbad0000a\n"
                 "li a1, 0xbad0000b\n"
                 "li a2, 0xbad0000c\n"
                 "li a3, 0xbad0000d\n"
                 "li a4, 0xbad0000e\n"
                 "li a5, 0xbad0000f\n"
                 "li a6, 0xbad00010\n"
                 "li a7, 0xbad00011\n"
                 "li t3, 0xbad0001c\n"
                 "li t4, 0xbad0001d\n"
                 "li t5, 0xbad0001e\n"
                 "li t6, 0xbad0001f\n"
                 :
                 :
                 : "ra", "t0", "t1", "t2", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "t3", "t4", "t5", "t6");
}

// Expected values, in register number order: the low byte is the register number (x1, x5, ...)
static const uint32_t expect[NREGS] = {
    0x13570001, // ra
    0x13570005, // t0
    0x13570006, // t1
    0x13570007, // t2
    0x1357000a, // a0
    0x1357000b, // a1
    0x1357000c, // a2
    0x1357000d, // a3
    0x1357000e, // a4
    0x1357000f, // a5
    0x13570010, // a6
    0x13570011, // a7
    0x1357001c, // t3
    0x1357001d, // t4
    0x1357001e, // t5
    0x1357001f, // t6
};

int main() {
    obi_timer_set(3000);
    set_interrupt_enable(1, IRQ_OBI_TIMER);
    set_global_irq_enable(1);

    uint32_t bad = 0, lost = 0;
    for (int round = 0; round < ROUNDS; round++) {
        uint32_t got[NREGS], start, now, left;
        // Known values in all 16 registers, wait until the interrupt count changes, then store the
        // 16 registers as they are after the interrupt. All caller-saved registers are clobbered,
        // so the compiler puts the operands (count, pointers, spin limit) in s registers.
        asm volatile("li   ra, 0x13570001\n"
                     "li   t0, 0x13570005\n"
                     "li   t1, 0x13570006\n"
                     "li   t2, 0x13570007\n"
                     "li   a0, 0x1357000a\n"
                     "li   a1, 0x1357000b\n"
                     "li   a2, 0x1357000c\n"
                     "li   a3, 0x1357000d\n"
                     "li   a4, 0x1357000e\n"
                     "li   a5, 0x1357000f\n"
                     "li   a6, 0x13570010\n"
                     "li   a7, 0x13570011\n"
                     "li   t3, 0x1357001c\n"
                     "li   t4, 0x1357001d\n"
                     "li   t5, 0x1357001e\n"
                     "li   t6, 0x1357001f\n"
                     "lw   %[start], 0(%[cnt])\n"
                     "li   %[left], 200000\n"
                     "1:\n"
                     "lw   %[now], 0(%[cnt])\n"
                     "bne  %[now], %[start], 2f\n"
                     "addi %[left], %[left], -1\n"
                     "bnez %[left], 1b\n"
                     "2:\n"
                     "sw   ra, 0(%[out])\n"
                     "sw   t0, 4(%[out])\n"
                     "sw   t1, 8(%[out])\n"
                     "sw   t2, 12(%[out])\n"
                     "sw   a0, 16(%[out])\n"
                     "sw   a1, 20(%[out])\n"
                     "sw   a2, 24(%[out])\n"
                     "sw   a3, 28(%[out])\n"
                     "sw   a4, 32(%[out])\n"
                     "sw   a5, 36(%[out])\n"
                     "sw   a6, 40(%[out])\n"
                     "sw   a7, 44(%[out])\n"
                     "sw   t3, 48(%[out])\n"
                     "sw   t4, 52(%[out])\n"
                     "sw   t5, 56(%[out])\n"
                     "sw   t6, 60(%[out])\n"
                     : [start] "=&r"(start), [now] "=&r"(now), [left] "=&r"(left)
                     : [cnt] "r"(&irq_n), [out] "r"(got)
                     : "ra", "t0", "t1", "t2", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "t3", "t4", "t5", "t6",
                       "memory");
        if (!left) lost++;
        for (int i = 0; i < NREGS; i++)
            if (got[i] != expect[i]) bad |= 1u << i; // bit i: register i of expect[]
    }

    obi_timer_set_enable(0);
    set_interrupt_enable(0, IRQ_OBI_TIMER);
    set_global_irq_enable(0);

    CHECK_ASSERT(1, lost == 0);
    CHECK_ASSERT(2, bad == 0);
    return 0;
}

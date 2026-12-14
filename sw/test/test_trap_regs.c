// Copyright (c) 2026 ETH Zurich and University of Bologna.
// Licensed under the Apache License, Version 2.0, see LICENSE for details.
// SPDX-License-Identifier: Apache-2.0

#include "util.h"
#include "obi_timer.h"
#include "config.h"

static volatile uint32_t irq_fired = 0;

// The handler may use every caller-saved register: the bootrom trap wrapper must restore them.
void croc_interrupt_handler(uint32_t cause) {
    if (cause == IRQ_OBI_TIMER) {
        obi_timer_clear_expired();
        irq_fired = 1;
    }
    asm volatile("li t3, 0\n li t4, 0\n li t5, 0\n li t6, 0\n li a6, 0\n li a7, 0\n" ::
                     : "t3", "t4", "t5", "t6", "a6", "a7");
}

int main() {
    static const uint32_t expected[6] = {0x13131313, 0x14141414, 0x15151515, 0x16161616, 0x17171717, 0x18181818};
    uint32_t seen[6];
    uint32_t fired_before_values = 0;
    uint32_t timeout             = 100000;

    obi_timer_set(500);
    set_interrupt_enable(1, IRQ_OBI_TIMER);

    // Interrupts are enabled only after the values are loaded, so the trap
    // must happen while t3-t6, a6 and a7 hold them.
    asm volatile("li   t3, 0x13131313\n"
                 "li   t4, 0x14141414\n"
                 "li   t5, 0x15151515\n"
                 "li   t6, 0x16161616\n"
                 "li   a6, 0x17171717\n"
                 "li   a7, 0x18181818\n"
                 "lw   %[before], 0(%[flag])\n"
                 "csrsi mstatus, 8\n"
                 "1:\n"
                 "lw   t0, 0(%[flag])\n"
                 "bnez t0, 2f\n"
                 "addi %[timeout], %[timeout], -1\n"
                 "bnez %[timeout], 1b\n"
                 "2:\n"
                 "csrci mstatus, 8\n"
                 "sw   t3,  0(%[seen])\n"
                 "sw   t4,  4(%[seen])\n"
                 "sw   t5,  8(%[seen])\n"
                 "sw   t6, 12(%[seen])\n"
                 "sw   a6, 16(%[seen])\n"
                 "sw   a7, 20(%[seen])\n"
                 : [before] "=&r"(fired_before_values), [timeout] "+r"(timeout)
                 : [flag] "r"(&irq_fired), [seen] "r"(seen)
                 : "t0", "t3", "t4", "t5", "t6", "a6", "a7", "memory");

    obi_timer_set_enable(0);
    set_interrupt_enable(0, IRQ_OBI_TIMER);

    CHECK_ASSERT(1, fired_before_values == 0);
    CHECK_ASSERT(2, irq_fired == 1);
    for (int i = 0; i < 6; i++) CHECK_ASSERT(3 + i, seen[i] == expected[i]);
    return 0;
}

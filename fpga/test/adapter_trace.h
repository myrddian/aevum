// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CONS32_ADAPTER_TRACE_H
#define CONS32_ADAPTER_TRACE_H

/* The trace of the C model's I/O adapter that fpga/test/adapter_test.sv replays (adapter_trace.c).
 * Each helper performs its edges on the model and prints the matching trace lines. */

#include "cons32_devices.h"

#include <stdbool.h>

#define DISK UINT32_C(0xf0054000)
#define V9_LBA (DISK + 0x200)
#define V9_STATUS (DISK + 0x204)
#define V9_COMMAND (DISK + 0x208)
#define V9_SECTORS (DISK + 0x20c)
#define TARGET (DISK + 0x210)
#define CDB0 (DISK + 0x214)
#define ISSUE (DISK + 0x220)
#define STATE (DISK + 0x224)
#define STATUS (DISK + 0x228)
#define RESIDUE (DISK + 0x22c)

uint32_t transact(uint32_t command, uint32_t address, uint32_t data, uint32_t lanes);
uint32_t get(uint32_t address);
void put(uint32_t address, uint32_t value);
/* Reads address each edge until it is not busy (1). */
void poll(uint32_t address);
void mount(uint32_t target, uint32_t sectors, uint32_t read_only);
void interrupt(void);
void reset_machine(void);
/* Answers the pending block step of the adapter, or of the v9 alias when v9 is set. */
void serve(bool v9, uint32_t success, uint32_t seed);
/* Writes TARGET and the CDB, then ISSUE 1. */
void load(uint32_t target, const uint8_t *cdb);
/* A command that ends on its command tick, checked edge by edge. */
void exact(uint32_t target, const uint8_t *cdb);
/* A command that writes data, polled to its end. */
void polled(uint32_t target, const uint8_t *cdb);
void dump(uint32_t words);
void pattern(uint32_t words, uint32_t seed);
void request_sense(uint32_t target, uint8_t allocation);

/* The cases, in the order main runs them (adapter_trace_cases.c). */
void registers(void);
void commands(void);
void checks(void);
void transfers(void);
void failures(void);
void alias(void);
void media(void);

#endif

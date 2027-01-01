/*
 * Copyright (C) 2013-2021 Apple Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE. 
 */

#include "config.h"

#if ENABLE(ASSEMBLER) && CPU(ARM_THUMB2)
#include "MacroAssembler.h"

#include "OperationResult.h"
#include "ProbeContext.h"
#include <wtf/InlineASM.h>

namespace JSC {

JSC_DECLARE_NOEXCEPT_JIT_OPERATION(ctiMasmProbeTrampoline, void, ());
JSC_ANNOTATE_JIT_OPERATION_PROBE(ctiMasmProbeTrampoline);

using namespace ARMRegisters;

// The following are offsets for Probe::State fields accessed
// by the ctiMasmProbeTrampoline stub.

#define PTR_SIZE 4
#define PROBE_PROBE_FUNCTION_OFFSET (0 * PTR_SIZE)
#define PROBE_ARG_OFFSET (1 * PTR_SIZE)
#define PROBE_INIT_STACK_FUNCTION_OFFSET (2 * PTR_SIZE)
#define PROBE_INIT_STACK_ARG_OFFSET (3 * PTR_SIZE)

#define PROBE_FIRST_GPREG_OFFSET (4 * PTR_SIZE)

#define GPREG_SIZE 4
#define PROBE_CPU_R0_OFFSET (PROBE_FIRST_GPREG_OFFSET + (0 * GPREG_SIZE))
#define PROBE_CPU_R1_OFFSET (PROBE_FIRST_GPREG_OFFSET + (1 * GPREG_SIZE))
#define PROBE_CPU_R2_OFFSET (PROBE_FIRST_GPREG_OFFSET + (2 * GPREG_SIZE))
#define PROBE_CPU_R3_OFFSET (PROBE_FIRST_GPREG_OFFSET + (3 * GPREG_SIZE))
#define PROBE_CPU_R4_OFFSET (PROBE_FIRST_GPREG_OFFSET + (4 * GPREG_SIZE))
#define PROBE_CPU_R5_OFFSET (PROBE_FIRST_GPREG_OFFSET + (5 * GPREG_SIZE))
#define PROBE_CPU_R6_OFFSET (PROBE_FIRST_GPREG_OFFSET + (6 * GPREG_SIZE))
#define PROBE_CPU_R7_OFFSET (PROBE_FIRST_GPREG_OFFSET + (7 * GPREG_SIZE))
#define PROBE_CPU_R8_OFFSET (PROBE_FIRST_GPREG_OFFSET + (8 * GPREG_SIZE))
#define PROBE_CPU_R9_OFFSET (PROBE_FIRST_GPREG_OFFSET + (9 * GPREG_SIZE))
#define PROBE_CPU_R10_OFFSET (PROBE_FIRST_GPREG_OFFSET + (10 * GPREG_SIZE))
#define PROBE_CPU_R11_OFFSET (PROBE_FIRST_GPREG_OFFSET + (11 * GPREG_SIZE))
#define PROBE_CPU_IP_OFFSET (PROBE_FIRST_GPREG_OFFSET + (12 * GPREG_SIZE))
#define PROBE_CPU_SP_OFFSET (PROBE_FIRST_GPREG_OFFSET + (13 * GPREG_SIZE))
#define PROBE_CPU_LR_OFFSET (PROBE_FIRST_GPREG_OFFSET + (14 * GPREG_SIZE))
#define PROBE_CPU_PC_OFFSET (PROBE_FIRST_GPREG_OFFSET + (15 * GPREG_SIZE))

#define PROBE_CPU_APSR_OFFSET (PROBE_FIRST_GPREG_OFFSET + (16 * GPREG_SIZE))
#define PROBE_CPU_FPSCR_OFFSET (PROBE_FIRST_GPREG_OFFSET + (17 * GPREG_SIZE))

#define PROBE_FIRST_FPREG_OFFSET (PROBE_FIRST_GPREG_OFFSET + (18 * GPREG_SIZE))

#define FPREG_SIZE 8
#define PROBE_CPU_D0_OFFSET (PROBE_FIRST_FPREG_OFFSET + (0 * FPREG_SIZE))
#define PROBE_CPU_D1_OFFSET (PROBE_FIRST_FPREG_OFFSET + (1 * FPREG_SIZE))
#define PROBE_CPU_D2_OFFSET (PROBE_FIRST_FPREG_OFFSET + (2 * FPREG_SIZE))
#define PROBE_CPU_D3_OFFSET (PROBE_FIRST_FPREG_OFFSET + (3 * FPREG_SIZE))
#define PROBE_CPU_D4_OFFSET (PROBE_FIRST_FPREG_OFFSET + (4 * FPREG_SIZE))
#define PROBE_CPU_D5_OFFSET (PROBE_FIRST_FPREG_OFFSET + (5 * FPREG_SIZE))
#define PROBE_CPU_D6_OFFSET (PROBE_FIRST_FPREG_OFFSET + (6 * FPREG_SIZE))
#define PROBE_CPU_D7_OFFSET (PROBE_FIRST_FPREG_OFFSET + (7 * FPREG_SIZE))
#define PROBE_CPU_D8_OFFSET (PROBE_FIRST_FPREG_OFFSET + (8 * FPREG_SIZE))
#define PROBE_CPU_D9_OFFSET (PROBE_FIRST_FPREG_OFFSET + (9 * FPREG_SIZE))
#define PROBE_CPU_D10_OFFSET (PROBE_FIRST_FPREG_OFFSET + (10 * FPREG_SIZE))
#define PROBE_CPU_D11_OFFSET (PROBE_FIRST_FPREG_OFFSET + (11 * FPREG_SIZE))
#define PROBE_CPU_D12_OFFSET (PROBE_FIRST_FPREG_OFFSET + (12 * FPREG_SIZE))
#define PROBE_CPU_D13_OFFSET (PROBE_FIRST_FPREG_OFFSET + (13 * FPREG_SIZE))
#define PROBE_CPU_D14_OFFSET (PROBE_FIRST_FPREG_OFFSET + (14 * FPREG_SIZE))
#define PROBE_CPU_D15_OFFSET (PROBE_FIRST_FPREG_OFFSET + (15 * FPREG_SIZE))

#if CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)
#define PROBE_CPU_D16_OFFSET (PROBE_FIRST_FPREG_OFFSET + (16 * FPREG_SIZE))
#define PROBE_CPU_D17_OFFSET (PROBE_FIRST_FPREG_OFFSET + (17 * FPREG_SIZE))
#define PROBE_CPU_D18_OFFSET (PROBE_FIRST_FPREG_OFFSET + (18 * FPREG_SIZE))
#define PROBE_CPU_D19_OFFSET (PROBE_FIRST_FPREG_OFFSET + (19 * FPREG_SIZE))
#define PROBE_CPU_D20_OFFSET (PROBE_FIRST_FPREG_OFFSET + (20 * FPREG_SIZE))
#define PROBE_CPU_D21_OFFSET (PROBE_FIRST_FPREG_OFFSET + (21 * FPREG_SIZE))
#define PROBE_CPU_D22_OFFSET (PROBE_FIRST_FPREG_OFFSET + (22 * FPREG_SIZE))
#define PROBE_CPU_D23_OFFSET (PROBE_FIRST_FPREG_OFFSET + (23 * FPREG_SIZE))
#define PROBE_CPU_D24_OFFSET (PROBE_FIRST_FPREG_OFFSET + (24 * FPREG_SIZE))
#define PROBE_CPU_D25_OFFSET (PROBE_FIRST_FPREG_OFFSET + (25 * FPREG_SIZE))
#define PROBE_CPU_D26_OFFSET (PROBE_FIRST_FPREG_OFFSET + (26 * FPREG_SIZE))
#define PROBE_CPU_D27_OFFSET (PROBE_FIRST_FPREG_OFFSET + (27 * FPREG_SIZE))
#define PROBE_CPU_D28_OFFSET (PROBE_FIRST_FPREG_OFFSET + (28 * FPREG_SIZE))
#define PROBE_CPU_D29_OFFSET (PROBE_FIRST_FPREG_OFFSET + (29 * FPREG_SIZE))
#define PROBE_CPU_D30_OFFSET (PROBE_FIRST_FPREG_OFFSET + (30 * FPREG_SIZE))
#define PROBE_CPU_D31_OFFSET (PROBE_FIRST_FPREG_OFFSET + (31 * FPREG_SIZE))

#define PROBE_SIZE (PROBE_FIRST_FPREG_OFFSET + (32 * FPREG_SIZE))
#else
#define PROBE_SIZE (PROBE_FIRST_FPREG_OFFSET + (16 * FPREG_SIZE))
#endif // CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)

#define OUT_SIZE GPREG_SIZE

// These ASSERTs remind you that if you change the layout of Probe::State,
// you need to change ctiMasmProbeTrampoline offsets above to match.
#define PROBE_OFFSETOF(x) offsetof(struct Probe::State, x)
static_assert(PROBE_OFFSETOF(probeFunction) == PROBE_PROBE_FUNCTION_OFFSET, "Probe::State::probeFunction's offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(arg) == PROBE_ARG_OFFSET, "Probe::State::arg's offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(initializeStackFunction) == PROBE_INIT_STACK_FUNCTION_OFFSET, "Probe::State::initializeStackFunction's offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(initializeStackArg) == PROBE_INIT_STACK_ARG_OFFSET, "Probe::State::initializeStackArg's offset matches ctiMasmProbeTrampoline");

static_assert(!(PROBE_CPU_R0_OFFSET & 0x3), "Probe::State::cpu.gprs[r0]'s offset should be 4 byte aligned");

static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r0]) == PROBE_CPU_R0_OFFSET, "Probe::State::cpu.gprs[r0]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r1]) == PROBE_CPU_R1_OFFSET, "Probe::State::cpu.gprs[r1]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r2]) == PROBE_CPU_R2_OFFSET, "Probe::State::cpu.gprs[r2]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r3]) == PROBE_CPU_R3_OFFSET, "Probe::State::cpu.gprs[r3]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r4]) == PROBE_CPU_R4_OFFSET, "Probe::State::cpu.gprs[r4]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r5]) == PROBE_CPU_R5_OFFSET, "Probe::State::cpu.gprs[r5]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r6]) == PROBE_CPU_R6_OFFSET, "Probe::State::cpu.gprs[r6]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r7]) == PROBE_CPU_R7_OFFSET, "Probe::State::cpu.gprs[r7]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r8]) == PROBE_CPU_R8_OFFSET, "Probe::State::cpu.gprs[r8]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r9]) == PROBE_CPU_R9_OFFSET, "Probe::State::cpu.gprs[r9]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r10]) == PROBE_CPU_R10_OFFSET, "Probe::State::cpu.gprs[r10]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::r11]) == PROBE_CPU_R11_OFFSET, "Probe::State::cpu.gprs[r11]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::ip]) == PROBE_CPU_IP_OFFSET, "Probe::State::cpu.gprs[ip]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::sp]) == PROBE_CPU_SP_OFFSET, "Probe::State::cpu.gprs[sp]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::lr]) == PROBE_CPU_LR_OFFSET, "Probe::State::cpu.gprs[lr]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.gprs[ARMRegisters::pc]) == PROBE_CPU_PC_OFFSET, "Probe::State::cpu.gprs[pc]'s offset matches ctiMasmProbeTrampoline");

static_assert(PROBE_OFFSETOF(cpu.sprs[ARMRegisters::apsr]) == PROBE_CPU_APSR_OFFSET, "Probe::State::cpu.sprs[apsr]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.sprs[ARMRegisters::fpscr]) == PROBE_CPU_FPSCR_OFFSET, "Probe::State::cpu.sprs[fpscr]'s offset matches ctiMasmProbeTrampoline");

static_assert(!(PROBE_CPU_D0_OFFSET & 0x7), "Probe::State::cpu.fprs[d0]'s offset should be 8 byte aligned");

static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d0]) == PROBE_CPU_D0_OFFSET, "Probe::State::cpu.fprs[d0]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d1]) == PROBE_CPU_D1_OFFSET, "Probe::State::cpu.fprs[d1]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d2]) == PROBE_CPU_D2_OFFSET, "Probe::State::cpu.fprs[d2]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d3]) == PROBE_CPU_D3_OFFSET, "Probe::State::cpu.fprs[d3]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d4]) == PROBE_CPU_D4_OFFSET, "Probe::State::cpu.fprs[d4]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d5]) == PROBE_CPU_D5_OFFSET, "Probe::State::cpu.fprs[d5]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d6]) == PROBE_CPU_D6_OFFSET, "Probe::State::cpu.fprs[d6]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d7]) == PROBE_CPU_D7_OFFSET, "Probe::State::cpu.fprs[d7]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d8]) == PROBE_CPU_D8_OFFSET, "Probe::State::cpu.fprs[d8]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d9]) == PROBE_CPU_D9_OFFSET, "Probe::State::cpu.fprs[d9]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d10]) == PROBE_CPU_D10_OFFSET, "Probe::State::cpu.fprs[d10]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d11]) == PROBE_CPU_D11_OFFSET, "Probe::State::cpu.fprs[d11]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d12]) == PROBE_CPU_D12_OFFSET, "Probe::State::cpu.fprs[d12]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d13]) == PROBE_CPU_D13_OFFSET, "Probe::State::cpu.fprs[d13]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d14]) == PROBE_CPU_D14_OFFSET, "Probe::State::cpu.fprs[d14]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d15]) == PROBE_CPU_D15_OFFSET, "Probe::State::cpu.fprs[d15]'s offset matches ctiMasmProbeTrampoline");

#if CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d16]) == PROBE_CPU_D16_OFFSET, "Probe::State::cpu.fprs[d16]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d17]) == PROBE_CPU_D17_OFFSET, "Probe::State::cpu.fprs[d17]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d18]) == PROBE_CPU_D18_OFFSET, "Probe::State::cpu.fprs[d18]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d19]) == PROBE_CPU_D19_OFFSET, "Probe::State::cpu.fprs[d19]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d20]) == PROBE_CPU_D20_OFFSET, "Probe::State::cpu.fprs[d20]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d21]) == PROBE_CPU_D21_OFFSET, "Probe::State::cpu.fprs[d21]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d22]) == PROBE_CPU_D22_OFFSET, "Probe::State::cpu.fprs[d22]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d23]) == PROBE_CPU_D23_OFFSET, "Probe::State::cpu.fprs[d23]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d24]) == PROBE_CPU_D24_OFFSET, "Probe::State::cpu.fprs[d24]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d25]) == PROBE_CPU_D25_OFFSET, "Probe::State::cpu.fprs[d25]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d26]) == PROBE_CPU_D26_OFFSET, "Probe::State::cpu.fprs[d26]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d27]) == PROBE_CPU_D27_OFFSET, "Probe::State::cpu.fprs[d27]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d28]) == PROBE_CPU_D28_OFFSET, "Probe::State::cpu.fprs[d28]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d29]) == PROBE_CPU_D29_OFFSET, "Probe::State::cpu.fprs[d29]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d30]) == PROBE_CPU_D30_OFFSET, "Probe::State::cpu.fprs[d30]'s offset matches ctiMasmProbeTrampoline");
static_assert(PROBE_OFFSETOF(cpu.fprs.fprs[ARMRegisters::d31]) == PROBE_CPU_D31_OFFSET, "Probe::State::cpu.fprs[d31]'s offset matches ctiMasmProbeTrampoline");
#endif // CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)

static_assert(sizeof(Probe::State) == PROBE_SIZE, "Probe::State's size matches ctiMasmProbeTrampoline");
#undef PROBE_OFFSETOF

struct IncomingRecord {
    uintptr_t lr;
    uintptr_t ip;
    uintptr_t apsr;
    uintptr_t r0;
    uintptr_t r1;
    uintptr_t r2;
    uintptr_t r3;
    uintptr_t alignmentPadding;
};

#define IN_LR_OFFSET (0 * PTR_SIZE)
#define IN_IP_OFFSET (1 * PTR_SIZE)
#define IN_APSR_OFFSET (2 * PTR_SIZE)
#define IN_R0_OFFSET (3 * PTR_SIZE)
#define IN_R1_OFFSET (4 * PTR_SIZE)
#define IN_R2_OFFSET (5 * PTR_SIZE)
#define IN_R3_OFFSET (6 * PTR_SIZE)
#define IN_ALIGNMENT_PADDING_OFFSET (7 * PTR_SIZE)
#define IN_SIZE      (8 * PTR_SIZE)

static_assert(IN_LR_OFFSET == offsetof(IncomingRecord, lr), "IN_LR_OFFSET is incorrect");
static_assert(IN_IP_OFFSET == offsetof(IncomingRecord, ip), "IN_IP_OFFSET is incorrect");
static_assert(IN_APSR_OFFSET == offsetof(IncomingRecord, apsr), "IN_APSR_OFFSET is incorrect");
static_assert(IN_R0_OFFSET == offsetof(IncomingRecord, r0), "IN_R0_OFFSET is incorrect");
static_assert(IN_R1_OFFSET == offsetof(IncomingRecord, r1), "IN_R1_OFFSET is incorrect");
static_assert(IN_R2_OFFSET == offsetof(IncomingRecord, r2), "IN_R2_OFFSET is incorrect");
static_assert(IN_R3_OFFSET == offsetof(IncomingRecord, r3), "IN_R3_OFFSET is incorrect");
static_assert(IN_ALIGNMENT_PADDING_OFFSET == offsetof(IncomingRecord, alignmentPadding), "IN_ALIGNMENT_PADDING_OFFSET is incorrect");
static_assert(IN_SIZE == sizeof(IncomingRecord), "IN_SIZE is incorrect");

__asm__(
    ".text" "\n"
    ".align 2" "\n"
    ".globl " SYMBOL_STRING(ctiMasmProbeTrampoline) "\n"
    HIDE_SYMBOL(ctiMasmProbeTrampoline) "\n"
    ".thumb" "\n"
    ".thumb_func " THUMB_FUNC_PARAM(ctiMasmProbeTrampoline) "\n"
    SYMBOL_STRING(ctiMasmProbeTrampoline) ":" "\n"

    // MacroAssemblerARMv7::probe() has already generated code to store some values.
    // The top of stack now contains the IncomingRecord.
    //
    // Incoming register values:
    //     r0: probe function
    //     r1: probe arg
    //     r2: Probe::executeJSCJITProbe
    //     ip: scratch, was ctiMasmProbeTrampoline
    //     lr: return address

    "mov       ip, sp" "\n"
    "str       r2, [ip, #-" STRINGIZE_VALUE_OF(PTR_SIZE) "]" "\n" // Stash Probe::executeJSCJITProbe.

    "mov       r2, sp" "\n"
    "sub       r2, r2, #" STRINGIZE_VALUE_OF(PROBE_SIZE + OUT_SIZE) "\n"

    // The ARM EABI specifies that the stack needs to be 16 byte aligned.
    "bic       r2, r2, #0xf" "\n"
    "mov       sp, r2" "\n" // Set the sp to protect the Probe::State from interrupts before we initialize it.
    "ldr       r2, [ip, #-" STRINGIZE_VALUE_OF(PTR_SIZE) "]" "\n" // Reload Probe::executeJSCJITProbe.

    "str       r0, [sp, #" STRINGIZE_VALUE_OF(PROBE_PROBE_FUNCTION_OFFSET) "]" "\n"
    "str       r1, [sp, #" STRINGIZE_VALUE_OF(PROBE_ARG_OFFSET) "]" "\n"
    "str       lr, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_PC_OFFSET) "]" "\n"

    "add       r0, ip, #" STRINGIZE_VALUE_OF(IN_SIZE) "\n"
    "str       r0, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_SP_OFFSET) "]" "\n"

    "add       lr, sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_R3_OFFSET) "\n"
    "stmia     lr, { r3-r11 }" "\n"

    "vmrs      lr, FPSCR" "\n"
    "str       lr, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_FPSCR_OFFSET) "]" "\n"

    "ldr       r4, [ip, #" STRINGIZE_VALUE_OF(IN_LR_OFFSET) "]" "\n"
    "ldr       r5, [ip, #" STRINGIZE_VALUE_OF(IN_IP_OFFSET) "]" "\n"
    "ldr       r6, [ip, #" STRINGIZE_VALUE_OF(IN_APSR_OFFSET) "]" "\n"
    "ldr       r7, [ip, #" STRINGIZE_VALUE_OF(IN_R0_OFFSET) "]" "\n"
    "ldr       r8, [ip, #" STRINGIZE_VALUE_OF(IN_R1_OFFSET) "]" "\n"
    "ldr       r9, [ip, #" STRINGIZE_VALUE_OF(IN_R2_OFFSET) "]" "\n"
    "str       r4, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_LR_OFFSET) "]" "\n"
    "str       r5, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_IP_OFFSET) "]" "\n"
    "str       r6, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_APSR_OFFSET) "]" "\n"
    "str       r7, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_R0_OFFSET) "]" "\n"
    "str       r8, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_R1_OFFSET) "]" "\n"
    "str       r9, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_R2_OFFSET) "]" "\n"

    "add       ip, sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_D0_OFFSET) "\n"
    "vstmia.64 ip!, { d0-d15 }" "\n"
#if CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)
    "vstmia.64 ip!, { d16-d31 }" "\n"
#endif

    // r5 is a callee saved register. We'll use it for preserving the Probe::State*.
    // https://stackoverflow.com/questions/261419/arm-to-c-calling-convention-registers-to-save#261496
    "mov       r5, sp" "\n"

    "mov       r0, sp" "\n" // the Probe::State* arg.
    "blx       r2" "\n" // Call Probe::executeJSCJITProbe.

    // Make sure the Probe::State is entirely below the result stack pointer so
    // that register values are still preserved when we call the initializeStack
    // function.
    "ldr       r1, [r5, #" STRINGIZE_VALUE_OF(PROBE_CPU_SP_OFFSET) "]" "\n" // Result sp.
    "add       r2, r5, #" STRINGIZE_VALUE_OF(PROBE_SIZE + OUT_SIZE) "\n" // End of ProveContext + buffer.
    "cmp       r1, r2" "\n"
    "bge     " LOCAL_LABEL_STRING(ctiMasmProbeTrampolineProbeStateIsSafe) "\n"

    // Allocate a safe place on the stack below the result stack pointer to stash the Probe::State.
    "sub       r1, r1, #" STRINGIZE_VALUE_OF(PROBE_SIZE + OUT_SIZE) "\n"
    "bic       r1, r1, #0xf" "\n" // The ARM EABI specifies that the stack needs to be 16 byte aligned.
    "mov       sp, r1" "\n" // Set the new sp to protect that memory from interrupts before we copy the Probe::State.

    // Copy the Probe::State to the safe place.
    // Note: we have to copy from low address to higher address because we're moving the
    // Probe::State to a lower address.
    "add       r7, r5, #" STRINGIZE_VALUE_OF(PROBE_SIZE) "\n"

    LOCAL_LABEL_STRING(ctiMasmProbeTrampolineCopyLoop) ":" "\n"
    "ldr       r3, [r5], #4" "\n"
    "ldr       r4, [r5], #4" "\n"
    "str       r3, [r1], #4" "\n"
    "str       r4, [r1], #4" "\n"
    "cmp       r5, r7" "\n"
    "blt     " LOCAL_LABEL_STRING(ctiMasmProbeTrampolineCopyLoop) "\n"

    "mov       r5, sp" "\n"

    // Call initializeStackFunction if present.
    LOCAL_LABEL_STRING(ctiMasmProbeTrampolineProbeStateIsSafe) ":" "\n"
    "ldr       r2, [r5, #" STRINGIZE_VALUE_OF(PROBE_INIT_STACK_FUNCTION_OFFSET) "]" "\n"
    "cbz       r2, " LOCAL_LABEL_STRING(ctiMasmProbeTrampolineRestoreRegisters) "\n"

    "mov       r0, r5" "\n" // Set the Probe::State* arg.
    "blx       r2" "\n" // Call the initializeStackFunction (loaded into r2 above).

    LOCAL_LABEL_STRING(ctiMasmProbeTrampolineRestoreRegisters) ":" "\n"

    "mov       sp, r5" "\n" // Ensure that sp points to the Probe::State*.

    // To enable probes to modify register state, we copy all registers
    // out of the Probe::State before returning.

#if CPU(ARM_NEON) || CPU(ARM_VFP_V3_D32)
    "add       ip, sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_D31_OFFSET + FPREG_SIZE) "\n"
    "vldmdb.64 ip!, { d16-d31 }" "\n"
    "vldmdb.64 ip!, { d0-d15 }" "\n"
#else
    "add       ip, sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_D15_OFFSET + FPREG_SIZE) "\n"
    "vldmdb.64 ip!, { d0-d15 }" "\n"
#endif

    "add       ip, sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_R11_OFFSET + GPREG_SIZE) "\n"
    "ldmdb     ip, { r0-r11 }" "\n"
    "ldr       ip, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_FPSCR_OFFSET) "]" "\n"
    "vmsr      FPSCR, ip" "\n"

    // There are 5 more registers left to restore: ip, sp, lr, pc, and apsr.

    // Set up the restore area for sp and pc.
    "ldr       lr, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_SP_OFFSET) "]" "\n"

    // Push the pc on to the restore area.
    "ldr       ip, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_PC_OFFSET) "]" "\n"
    "sub       lr, lr, #" STRINGIZE_VALUE_OF(OUT_SIZE) "\n"
    "str       ip, [lr]" "\n"
    // Point sp to the restore area.
    "str       lr, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_SP_OFFSET) "]" "\n"

    // All done with math i.e. won't trash the status register (apsr) and don't need
    // scratch registers (lr and ip) anymore. Restore apsr, lr, and ip.
    "ldr       ip, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_APSR_OFFSET) "]" "\n"
    "msr       APSR_nzcvq, ip" "\n"
    "ldr       lr, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_LR_OFFSET) "]" "\n"
    "ldr       ip, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_IP_OFFSET) "]" "\n"

    // Restore the sp and pc.
    "ldr       sp, [sp, #" STRINGIZE_VALUE_OF(PROBE_CPU_SP_OFFSET) "]" "\n"
    "pop       { pc }" "\n"
    ".previous" "\n"
);

void MacroAssembler::probe(Probe::Function function, void* arg)
{
    sub32(TrustedImm32(sizeof(IncomingRecord)), sp);

    store32(lr, Address(sp, offsetof(IncomingRecord, lr)));
    store32(ip, Address(sp, offsetof(IncomingRecord, ip)));
    m_assembler.mrs(ip, apsr);
    cachedDataTempRegister().invalidate();
    store32(ip, Address(sp, offsetof(IncomingRecord, apsr)));
    store32(r0, Address(sp, offsetof(IncomingRecord, r0)));
    store32(r1, Address(sp, offsetof(IncomingRecord, r1)));
    store32(r2, Address(sp, offsetof(IncomingRecord, r2)));
    store32(r3, Address(sp, offsetof(IncomingRecord, r3)));

    // The following may emit a T1 mov instruction, which is effectively a movs.
    // This means we must first preserve the apsr flags above first.
    move(TrustedImmPtr(reinterpret_cast<void*>(function)), r0);
    move(TrustedImmPtr(arg), r1);
    move(TrustedImmPtr(reinterpret_cast<void*>(Probe::executeJSCJITProbe)), r2);
    move(TrustedImmPtr(reinterpret_cast<void*>(ctiMasmProbeTrampoline)), ip);
    m_assembler.blx(ip);
}

#if CPU(ARM_NEON)

// The sequences for f64x2 comparisons, min, max, pmin and pmax, for f32x4.pmin, pmax and div, for i64x2 comparisons, abs, mul and
// all_true, and for narrowing and the dot product follow V8's Liftoff for ARM (src/wasm/baseline/arm/liftoff-assembler-arm-inl.h
// and src/codegen/arm/macro-assembler-arm.cc), whose notice is:
//
// Copyright 2017 the V8 project authors. All rights reserved.
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
//       notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
//       copyright notice, this list of conditions and the following
//       disclaimer in the documentation and/or other materials provided
//       with the distribution.
//     * Neither the name of Google Inc. nor the names of its
//       contributors may be used to endorse or promote products derived
//       from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Each of these functions may be given one register for several of its operands and for its result, unless the header says
// otherwise. That decides the order of many instructions below.

static constexpr uint8_t float64One = 0x70; // As VMOV's modified constant.

struct VectorImmediate {
    uint8_t cmode;
    bool op;
    uint8_t imm8;
};

// A constant of 64 bits as VMOV or VMVN takes it.
static std::optional<VectorImmediate> encodeVectorImmediate(uint64_t value)
{
    auto allBytesAreZeroOrOnes = [&] {
        for (unsigned i = 0; i < 64; i += 8) {
            uint8_t byte = value >> i;
            if (byte && byte != 0xff)
                return false;
        }
        return true;
    };

    uint32_t word = value;
    if (word == value >> 32) {
        uint16_t half = word;
        if (half == word >> 16) {
            uint8_t byte = half;
            if (byte == half >> 8)
                return { { 14, false, byte } };
            if (!(half & 0xff00))
                return { { 8, false, static_cast<uint8_t>(half) } };
            if (!(half & 0x00ff))
                return { { 10, false, static_cast<uint8_t>(half >> 8) } };
            uint16_t inverted = ~half;
            if (!(inverted & 0xff00))
                return { { 8, true, static_cast<uint8_t>(inverted) } };
            if (!(inverted & 0x00ff))
                return { { 10, true, static_cast<uint8_t>(inverted >> 8) } };
        }
        for (bool op : { false, true }) {
            uint32_t bits = op ? ~word : word;
            for (uint8_t i = 0; i < 4; ++i) {
                if (!(bits & ~(0xffu << (8 * i))))
                    return { { static_cast<uint8_t>(2 * i), op, static_cast<uint8_t>(bits >> (8 * i)) } };
            }
            if ((bits & 0xffff00ff) == 0xff)
                return { { 12, op, static_cast<uint8_t>(bits >> 8) } };
            if ((bits & 0xff00ffff) == 0xffff)
                return { { 13, op, static_cast<uint8_t>(bits >> 16) } };
        }
        // A float with a small exponent and four bits of fraction: aBbbbbbc defgh000 and 16 more zeros, where B is the opposite of b.
        uint32_t exponentTop = (word >> 25) & 0x3f;
        if (!(word & 0x7ffff) && (exponentTop == 0x1f || exponentTop == 0x20))
            return { { 15, false, static_cast<uint8_t>((word >> 24 & 0x80) | (word >> 19 & 0x7f)) } };
    }
    if (allBytesAreZeroOrOnes()) {
        uint8_t imm8 = 0;
        for (unsigned i = 0; i < 8; ++i)
            imm8 |= ((value >> (8 * i)) & 1) << i;
        return { { 14, true, imm8 } };
    }
    return std::nullopt;
}

bool MacroAssemblerARMv7::tryMove128ToVector(v128_t value, FPRegisterID dest)
{
    auto low = encodeVectorImmediate(value.u64x2[0]);
    if (value.u64x2[0] == value.u64x2[1]) {
        if (low) {
            m_assembler.vmov_imm(vectorRegister(dest), low->cmode, low->op, low->imm8);
            return true;
        }
        if (value.u32x4[0] == value.u32x4[1]) {
            RegisterID scratch = getCachedDataTempRegisterIDAndInvalidate();
            move(TrustedImm32(value.u32x4[0]), scratch);
            vectorSplat(SIMDLane::i32x4, scratch, dest);
            return true;
        }
        return false;
    }
    auto high = encodeVectorImmediate(value.u64x2[1]);
    if (!low || !high)
        return false;
    m_assembler.vmov_imm(vectorLowHalf(dest), low->cmode, low->op, low->imm8);
    m_assembler.vmov_imm(vectorHighHalf(dest), high->cmode, high->op, high->imm8);
    return true;
}

void MacroAssemblerARMv7::vectorReplaceLane(SIMDLane lane, TrustedImm32 laneIndex, FPRegisterID src, FPRegisterID dest)
{
    FPRegisterID half = vectorHalf(dest, lane, laneIndex);
    if (lane == SIMDLane::f64x2) {
        m_assembler.vmov(half, src);
        return;
    }
    ASSERT(lane == SIMDLane::f32x4);
    if (elementInHalf(lane, laneIndex)) {
        m_assembler.vsli(SIMDLane::i64x2, half, src, 32);
        return;
    }
    // Three NEON instructions would do it without a core register, but each waits for the one before.
    RegisterID scratch = getCachedDataTempRegisterIDAndInvalidate();
    moveFloatTo32(src, scratch);
    m_assembler.vmovToElement(lane, half, 0, scratch);
}

void MacroAssemblerARMv7::vectorBitwiseSelect(FPRegisterID left, FPRegisterID right, FPRegisterID selector, FPRegisterID dest)
{
    FPQuadRegisterID d = vectorRegister(dest);
    if (dest == selector)
        m_assembler.vbsl(d, vectorRegister(left), vectorRegister(right));
    else if (dest == left)
        m_assembler.vbif(d, vectorRegister(right), vectorRegister(selector));
    else if (dest == right)
        m_assembler.vbit(d, vectorRegister(left), vectorRegister(selector));
    else {
        moveVector(selector, dest);
        m_assembler.vbsl(d, vectorRegister(left), vectorRegister(right));
    }
}

void MacroAssemblerARMv7::vectorAdd(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest)
{
    if (info.lane == SIMDLane::f32x4)
        forEachFloat32Lane(left, right, dest, [&](auto l, auto r) { m_assembler.vadd(l, l, r); });
    else if (info.lane == SIMDLane::f64x2)
        forEachVectorHalf([&](auto half) { m_assembler.vadd(half(dest), half(left), half(right)); });
    else
        m_assembler.vadd_i(info.lane, vectorRegister(dest), vectorRegister(left), vectorRegister(right));
}

void MacroAssemblerARMv7::vectorSub(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest)
{
    if (info.lane == SIMDLane::f32x4)
        forEachFloat32Lane(left, right, dest, [&](auto l, auto r) { m_assembler.vsub(l, l, r); });
    else if (info.lane == SIMDLane::f64x2)
        forEachVectorHalf([&](auto half) { m_assembler.vsub(half(dest), half(left), half(right)); });
    else
        m_assembler.vsub_i(info.lane, vectorRegister(dest), vectorRegister(left), vectorRegister(right));
}

void MacroAssemblerARMv7::vectorMul(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest)
{
    if (info.lane == SIMDLane::f32x4)
        forEachFloat32Lane(left, right, dest, [&](auto l, auto r) { m_assembler.vmul(l, l, r); });
    else if (info.lane == SIMDLane::f64x2)
        forEachVectorHalf([&](auto half) { m_assembler.vmul(half(dest), half(left), half(right)); });
    else
        m_assembler.vmul_i(info.lane, vectorRegister(dest), vectorRegister(left), vectorRegister(right));
}

void MacroAssemblerARMv7::vectorMulInt64(FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    FPRegisterID leftLow = vectorLowHalf(scratch1);
    FPRegisterID leftHigh = vectorHighHalf(scratch1);
    FPRegisterID rightLow = leftLow;
    FPRegisterID rightHigh = leftHigh;
    FPQuadRegisterID d = vectorRegister(dest);
    m_assembler.vmovn(SIMDLane::i32x4, leftLow, vectorRegister(left));
    m_assembler.vshrn(SIMDLane::i32x4, leftHigh, vectorRegister(left), 32);
    if (left != right) {
        rightLow = vectorLowHalf(scratch2);
        rightHigh = vectorHighHalf(scratch2);
        m_assembler.vmovn(SIMDLane::i32x4, rightLow, vectorRegister(right));
        m_assembler.vshrn(SIMDLane::i32x4, rightHigh, vectorRegister(right), 32);
    }
    m_assembler.vmull(SIMDSignMode::Unsigned, SIMDLane::i32x4, d, leftLow, rightHigh);
    m_assembler.vmlal(SIMDSignMode::Unsigned, SIMDLane::i32x4, d, leftHigh, rightLow);
    m_assembler.vshl(SIMDLane::i64x2, d, d, 32u);
    m_assembler.vmlal(SIMDSignMode::Unsigned, SIMDLane::i32x4, d, leftLow, rightLow);
}

void MacroAssemblerARMv7::vectorMulInt64OfUInt32(FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    m_assembler.vmovn(SIMDLane::i32x4, vectorLowHalf(scratch), vectorRegister(left));
    m_assembler.vmovn(SIMDLane::i32x4, vectorHighHalf(scratch), vectorRegister(right));
    m_assembler.vmull(SIMDSignMode::Unsigned, SIMDLane::i32x4, vectorRegister(dest), vectorLowHalf(scratch), vectorHighHalf(scratch));
}

void MacroAssemblerARMv7::vectorDiv(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f64x2) {
        forEachVectorHalf([&](auto half) { m_assembler.vdiv(half(dest), half(left), half(right)); });
        return;
    }
    // The VFP divides, and its s registers are d0 to d15 only.
    ASSERT(info.lane == SIMDLane::f32x4);
    FPRegisterID dividend = vectorLowHalf(scratch);
    FPRegisterID divisor = vectorHighHalf(scratch);
    forEachVectorHalf([&](auto half) {
        m_assembler.vmov(dividend, half(left));
        m_assembler.vmov(divisor, half(right));
        m_assembler.vdiv(asSingle(dividend), asSingle(dividend), asSingle(divisor));
        m_assembler.vdiv(asSingleUpper(dividend), asSingleUpper(dividend), asSingleUpper(divisor));
        m_assembler.vmov(half(dest), dividend);
    });
}

void MacroAssemblerARMv7::vectorMinMaxFloat32(bool isMin, bool isPseudo, FPRegisterID left, FPRegisterID right, FPRegisterID dest)
{
    RegisterID rightBits = getCachedDataTempRegisterIDAndInvalidate();
    RegisterID equalBits = getCachedAddressTempRegisterIDAndInvalidate();
    forEachFloat32Lane(left, right, dest, [&](auto l, auto r) {
        m_assembler.vmov(rightBits, r);
        if (!isPseudo) {
            // For equal lanes select the right signed zero regardless of operand order.
            m_assembler.vmov(equalBits, l);
            if (isMin)
                or32(rightBits, equalBits);
            else
                and32(rightBits, equalBits);
        }
        m_assembler.vcmp(l, r);
        m_assembler.vmrs();
        m_assembler.it(isMin ? ARMv7Assembler::ConditionGT : ARMv7Assembler::ConditionMI);
        m_assembler.vmov(l, rightBits);
        // Pseudo min and max keep the left lane on equality or unordered inputs.
        if (!isPseudo) {
            m_assembler.it(ARMv7Assembler::ConditionEQ);
            m_assembler.vmov(l, equalBits);
            m_assembler.it(ARMv7Assembler::ConditionVS);
            m_assembler.vadd(l, l, r);
        }
    });
}

void MacroAssemblerARMv7::vectorMinMaxFloat64(bool isMin, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    FPRegisterID result = vectorLowHalf(scratch);
    FPRegisterID ifEqual = vectorHighHalf(scratch);
    forEachVectorHalf([&](auto half) {
        FPRegisterID l = half(left);
        FPRegisterID r = half(right);
        // Equal numbers have the same bits, except for 0 and -0: -0 is the lesser one.
        if (isMin)
            m_assembler.vorr(ifEqual, l, r);
        else
            m_assembler.vand(ifEqual, l, r);
        m_assembler.vcmp(l, r);
        m_assembler.vmrs();
        m_assembler.it(ARMv7Assembler::ConditionMI, false);
        m_assembler.vmov(result, isMin ? l : r);
        m_assembler.vmov(result, isMin ? r : l);
        m_assembler.it(ARMv7Assembler::ConditionEQ);
        m_assembler.vmov(result, ifEqual);
        m_assembler.it(ARMv7Assembler::ConditionVS);
        m_assembler.vadd(result, l, r); // Unordered: a quiet NaN.
        m_assembler.vmov(half(dest), result);
    });
}

void MacroAssemblerARMv7::vectorMin(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f32x4)
        vectorMinMaxFloat32(true, false, left, right, dest);
    else if (info.lane == SIMDLane::f64x2)
        vectorMinMaxFloat64(true, left, right, dest, scratch);
    else
        m_assembler.vmin_i(info.signMode, info.lane, vectorRegister(dest), vectorRegister(left), vectorRegister(right));
}

void MacroAssemblerARMv7::vectorMax(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f32x4)
        vectorMinMaxFloat32(false, false, left, right, dest);
    else if (info.lane == SIMDLane::f64x2)
        vectorMinMaxFloat64(false, left, right, dest, scratch);
    else
        m_assembler.vmax_i(info.signMode, info.lane, vectorRegister(dest), vectorRegister(left), vectorRegister(right));
}

// right < left ? right : left
void MacroAssemblerARMv7::vectorPmin(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f32x4) {
        vectorMinMaxFloat32(true, true, left, right, dest);
        return;
    } else {
        ASSERT(info.lane == SIMDLane::f64x2);
        forEachVectorHalf([&](auto half) {
            m_assembler.vcmp(half(right), half(left));
            m_assembler.vmrs();
            m_assembler.it(ARMv7Assembler::ConditionMI, false);
            m_assembler.vmov(half(scratch), half(right));
            m_assembler.vmov(half(scratch), half(left));
        });
    }
    moveVector(scratch, dest);
}

// left < right ? right : left
void MacroAssemblerARMv7::vectorPmax(SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f32x4) {
        vectorMinMaxFloat32(false, true, left, right, dest);
        return;
    } else {
        ASSERT(info.lane == SIMDLane::f64x2);
        forEachVectorHalf([&](auto half) {
            m_assembler.vcmp(half(left), half(right));
            m_assembler.vmrs();
            m_assembler.it(ARMv7Assembler::ConditionMI, false);
            m_assembler.vmov(half(scratch), half(right));
            m_assembler.vmov(half(scratch), half(left));
        });
    }
    moveVector(scratch, dest);
}

void MacroAssemblerARMv7::vectorAbs(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    FPQuadRegisterID d = vectorRegister(dest);
    FPQuadRegisterID source = vectorRegister(input);
    FPQuadRegisterID sign = vectorRegister(scratch);
    switch (info.lane) {
    case SIMDLane::f32x4:
        m_assembler.vabs_f32(d, source);
        return;
    case SIMDLane::f64x2:
        forEachVectorHalf([&](auto half) { m_assembler.vabs(half(dest), half(input)); });
        return;
    case SIMDLane::i64x2:
        m_assembler.vshr(SIMDSignMode::Signed, SIMDLane::i64x2, sign, source, 63);
        m_assembler.veor(d, source, sign);
        m_assembler.vsub_i(SIMDLane::i64x2, d, d, sign);
        return;
    default:
        m_assembler.vabs_i(info.lane, d, source);
    }
}

void MacroAssemblerARMv7::vectorNeg(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    switch (info.lane) {
    case SIMDLane::f32x4:
        m_assembler.vneg_f32(vectorRegister(dest), vectorRegister(input));
        return;
    case SIMDLane::f64x2:
        forEachVectorHalf([&](auto half) { m_assembler.vneg(half(dest), half(input)); });
        return;
    case SIMDLane::i64x2:
        moveZeroToVector(scratch);
        m_assembler.vsub_i(SIMDLane::i64x2, vectorRegister(dest), vectorRegister(scratch), vectorRegister(input));
        return;
    default:
        m_assembler.vneg_i(info.lane, vectorRegister(dest), vectorRegister(input));
    }
}

void MacroAssemblerARMv7::vectorSqrt(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f64x2) {
        forEachVectorHalf([&](auto half) { m_assembler.vsqrt(half(dest), half(input)); });
        return;
    }
    ASSERT(info.lane == SIMDLane::f32x4);
    moveVector(input, scratch);
    forEachVectorHalf([&](auto half) {
        FPRegisterID pair = half(scratch);
        m_assembler.vsqrt(asSingle(pair), asSingle(pair));
        m_assembler.vsqrt(asSingleUpper(pair), asSingleUpper(pair));
    });
    moveVector(scratch, dest);
}

void MacroAssemblerARMv7::compareIntegerVector(RelationalCondition cond, SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    FPQuadRegisterID d = vectorRegister(dest);
    FPQuadRegisterID l = vectorRegister(left);
    FPQuadRegisterID r = vectorRegister(right);

    if (info.lane == SIMDLane::i64x2) {
        // NEON doesn't compare elements of 64 bits. The sign of a difference that saturates instead of overflowing tells which is greater.
        auto isGreater = [&](FPQuadRegisterID l, FPQuadRegisterID r) {
            m_assembler.vqsub(SIMDSignMode::Signed, SIMDLane::i64x2, d, r, l);
            m_assembler.vshr(SIMDSignMode::Signed, SIMDLane::i64x2, d, d, 63);
        };
        switch (cond) {
        case Equal:
            m_assembler.vceq_i(SIMDLane::i32x4, d, l, r);
            m_assembler.vrev64(SIMDLane::i32x4, vectorRegister(scratch), d);
            m_assembler.vand(d, d, vectorRegister(scratch));
            return;
        case NotEqual:
            m_assembler.vceq_i(SIMDLane::i32x4, d, l, r);
            m_assembler.vrev64(SIMDLane::i32x4, vectorRegister(scratch), d);
            m_assembler.vmvn(d, d);
            m_assembler.vorn(d, d, vectorRegister(scratch));
            return;
        case GreaterThan:
            isGreater(l, r);
            return;
        case LessThan:
            isGreater(r, l);
            return;
        case GreaterThanOrEqual:
            isGreater(r, l);
            m_assembler.vmvn(d, d);
            return;
        case LessThanOrEqual:
            isGreater(l, r);
            m_assembler.vmvn(d, d);
            return;
        default: // WebAssembly has no unsigned ones.
            RELEASE_ASSERT_NOT_REACHED();
        }
    }

    switch (cond) {
    case Equal:
        m_assembler.vceq_i(info.lane, d, l, r);
        return;
    case NotEqual:
        m_assembler.vceq_i(info.lane, d, l, r);
        m_assembler.vmvn(d, d);
        return;
    case Above:
        m_assembler.vcgt_i(SIMDSignMode::Unsigned, info.lane, d, l, r);
        return;
    case AboveOrEqual:
        m_assembler.vcge_i(SIMDSignMode::Unsigned, info.lane, d, l, r);
        return;
    case Below:
        m_assembler.vcgt_i(SIMDSignMode::Unsigned, info.lane, d, r, l);
        return;
    case BelowOrEqual:
        m_assembler.vcge_i(SIMDSignMode::Unsigned, info.lane, d, r, l);
        return;
    case GreaterThan:
        m_assembler.vcgt_i(SIMDSignMode::Signed, info.lane, d, l, r);
        return;
    case GreaterThanOrEqual:
        m_assembler.vcge_i(SIMDSignMode::Signed, info.lane, d, l, r);
        return;
    case LessThan:
        m_assembler.vcgt_i(SIMDSignMode::Signed, info.lane, d, r, l);
        return;
    case LessThanOrEqual:
        m_assembler.vcge_i(SIMDSignMode::Signed, info.lane, d, r, l);
        return;
    }
    RELEASE_ASSERT_NOT_REACHED();
}

void MacroAssemblerARMv7::compareFloatingPointVector(DoubleCondition cond, SIMDInfo info, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    if (info.lane == SIMDLane::f64x2) {
        FPRegisterID mask = vectorLowHalf(scratch);
        FPRegisterID zero = vectorHighHalf(scratch);
        m_assembler.vmov_i32Zero(zero);
        forEachVectorHalf([&](auto half) {
            m_assembler.vmov_allOnes(mask);
            m_assembler.vcmp(half(left), half(right));
            m_assembler.vmrs();
            m_assembler.it(ARMv7Assembler::invert(armV7Condition(cond)));
            m_assembler.vmov(mask, zero);
            m_assembler.vmov(half(dest), mask);
        });
        return;
    }

    ASSERT(info.lane == SIMDLane::f32x4);
    RegisterID mask = getCachedDataTempRegisterIDAndInvalidate();
    forEachFloat32Lane(left, right, dest, [&](auto l, auto r) {
        m_assembler.vcmp(l, r);
        m_assembler.vmrs();
        m_assembler.it(armV7Condition(cond), false);
        m_assembler.mvn(mask, ARMThumbImmediate::makeUInt16(0));
        m_assembler.mov(mask, ARMThumbImmediate::makeUInt16(0));
        m_assembler.vmov(l, mask);
    });
}

void MacroAssemblerARMv7::vectorNarrow(SIMDInfo info, FPRegisterID lower, FPRegisterID upper, FPRegisterID dest, FPRegisterID scratch)
{
    SIMDLane lane = narrowedLane(info.lane);
    auto narrow = [&](FPRegisterID half, FPRegisterID source) {
        // The elements that go in are signed in both cases.
        if (info.signMode == SIMDSignMode::Signed)
            m_assembler.vqmovn(SIMDSignMode::Signed, lane, half, vectorRegister(source));
        else
            m_assembler.vqmovun(lane, half, vectorRegister(source));
    };
    if (dest != upper) {
        narrow(vectorLowHalf(dest), lower);
        narrow(vectorHighHalf(dest), upper);
    } else if (dest != lower) {
        narrow(vectorHighHalf(dest), upper);
        narrow(vectorLowHalf(dest), lower);
    } else {
        narrow(vectorLowHalf(scratch), lower);
        m_assembler.vmov(vectorLowHalf(dest), vectorLowHalf(scratch));
        m_assembler.vmov(vectorHighHalf(dest), vectorLowHalf(scratch));
    }
}

void MacroAssemblerARMv7::vectorDotProduct(FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    m_assembler.vmull(SIMDSignMode::Signed, SIMDLane::i16x8, vectorRegister(scratch), vectorLowHalf(left), vectorLowHalf(right));
    m_assembler.vmull(SIMDSignMode::Signed, SIMDLane::i16x8, vectorRegister(dest), vectorHighHalf(left), vectorHighHalf(right));
    m_assembler.vpadd_i(SIMDLane::i32x4, vectorHighHalf(dest), vectorLowHalf(dest), vectorHighHalf(dest));
    m_assembler.vpadd_i(SIMDLane::i32x4, vectorLowHalf(dest), vectorLowHalf(scratch), vectorHighHalf(scratch));
}

void MacroAssemblerARMv7::vectorCeil(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    vectorRound(RoundingMode::Ceil, info, input, dest, scratch1, scratch2);
}

void MacroAssemblerARMv7::vectorFloor(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    vectorRound(RoundingMode::Floor, info, input, dest, scratch1, scratch2);
}

void MacroAssemblerARMv7::vectorTrunc(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    vectorRound(RoundingMode::Trunc, info, input, dest, scratch1, scratch2);
}

void MacroAssemblerARMv7::vectorNearest(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    vectorRound(RoundingMode::Nearest, info, input, dest, scratch1, scratch2);
}

// ARMv7 has no instruction that rounds to a whole floating-point number.
void MacroAssemblerARMv7::vectorRound(RoundingMode mode, SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch1, FPRegisterID scratch2)
{
    ASSERT(input != dest && input != scratch2 && dest != scratch2);

    if (info.lane == SIMDLane::f64x2) {
        // Adding 2^52 to a positive number below it leaves no room for a fraction: the sum is rounded to nearest, ties to even.
        FPRegisterID magnitude = vectorLowHalf(scratch1);
        FPRegisterID rounded = vectorHighHalf(scratch1);
        FPRegisterID twoTo52 = vectorLowHalf(scratch2);
        FPRegisterID one = vectorHighHalf(scratch2);
        RegisterID low = getCachedDataTempRegisterIDAndInvalidate();
        RegisterID high = getCachedAddressTempRegisterIDAndInvalidate();
        move(TrustedImm32(0), low);
        move(TrustedImm32(0x43300000), high);
        m_assembler.vmov(twoTo52, low, high);
        if (mode != RoundingMode::Nearest)
            m_assembler.vmov_f64(one, float64One);

        auto copySign = [&] { m_assembler.vsli(SIMDLane::i64x2, rounded, magnitude, 63); }; // magnitude holds the sign in its lowest bit by then.
        forEachVectorHalf([&](auto half) {
            m_assembler.vabs(magnitude, half(input));
            m_assembler.vadd(rounded, magnitude, twoTo52);
            m_assembler.vsub(rounded, rounded, twoTo52);
            m_assembler.vcmp(magnitude, twoTo52);
            m_assembler.vmrs();
            m_assembler.it(ARMv7Assembler::ConditionGE); // Whole already. Not so for NaN, which the sum has made quiet.
            m_assembler.vmov(rounded, magnitude);
            if (mode == RoundingMode::Trunc) {
                m_assembler.vcmp(rounded, magnitude);
                m_assembler.vmrs();
                m_assembler.it(ARMv7Assembler::ConditionGT);
                m_assembler.vsub(rounded, rounded, one);
            }
            m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i64x2, magnitude, half(input), 63);
            copySign();
            if (mode == RoundingMode::Floor) {
                m_assembler.vcmp(rounded, half(input));
                m_assembler.vmrs();
                m_assembler.it(ARMv7Assembler::ConditionGT);
                m_assembler.vsub(rounded, rounded, one);
            } else if (mode == RoundingMode::Ceil) {
                m_assembler.vcmp(rounded, half(input));
                m_assembler.vmrs();
                m_assembler.it(ARMv7Assembler::ConditionMI);
                m_assembler.vadd(rounded, rounded, one);
                copySign(); // -0.5 becomes -0.
            }
            m_assembler.vmov(half(dest), rounded);
        });
        return;
    }

    ASSERT(info.lane == SIMDLane::f32x4);
    FPQuadRegisterID source = vectorRegister(input);
    FPQuadRegisterID d = vectorRegister(dest);
    FPQuadRegisterID rounded = vectorRegister(scratch1);
    FPQuadRegisterID x = vectorRegister(scratch2);
    FPQuadRegisterID signBit = x;
    auto moveTwoTo23 = [&] { m_assembler.vmov_imm(x, 6, false, 0x4b); }; // 0x4b000000 as a float. From there on every number is whole.
    if (mode == RoundingMode::Nearest) {
        signBit = d;
        moveTwoTo23();
        m_assembler.vabs_f32(rounded, source);
        m_assembler.vadd_f32(rounded, rounded, x);
        m_assembler.vsub_f32(rounded, rounded, x);
    } else {
        m_assembler.vcvt_f32ToI32(SIMDSignMode::Signed, rounded, source);
        m_assembler.vcvt_i32ToF32(SIMDSignMode::Signed, rounded, rounded);
    }
    m_assembler.vmov_imm(signBit, 6, false, 0x80);
    m_assembler.vbit(rounded, source, signBit);

    // One down or up where a fraction was cut off on the other side. Compared as integers: a subnormal number isn't 0.
    if (mode == RoundingMode::Floor) {
        m_assembler.vceq_i(SIMDLane::i32x4, d, rounded, source);
        m_assembler.vbic(d, source, d);
        m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i32x4, d, d, 31);
        m_assembler.vcvt_i32ToF32(SIMDSignMode::Signed, d, d);
        m_assembler.vsub_f32(rounded, rounded, d);
    } else if (mode == RoundingMode::Ceil) {
        m_assembler.vceq_i(SIMDLane::i32x4, d, rounded, source);
        m_assembler.vorr(d, d, source);
        m_assembler.vmvn(d, d);
        m_assembler.vshr(SIMDSignMode::Signed, SIMDLane::i32x4, d, d, 31);
        m_assembler.vcvt_i32ToF32(SIMDSignMode::Signed, d, d);
        m_assembler.vsub_f32(rounded, rounded, d);
    }

    // Large numbers stay as they are. Adding -0 makes NaNs quiet.
    m_assembler.vadd_f32(d, source, signBit);
    if (mode != RoundingMode::Nearest)
        moveTwoTo23();
    m_assembler.vacgt_f32(x, x, source);
    m_assembler.vbit(d, rounded, x);
}

void MacroAssemblerARMv7::vectorConvertLow(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    FPRegisterID integers = vectorLowHalf(scratch);
    m_assembler.vmov(integers, vectorLowHalf(input));
    if (info.signMode == SIMDSignMode::Signed) {
        m_assembler.vcvt_signedToFloatingPoint(vectorLowHalf(dest), asSingle(integers));
        m_assembler.vcvt_signedToFloatingPoint(vectorHighHalf(dest), asSingleUpper(integers));
    } else {
        m_assembler.vcvt_unsignedToFloatingPoint(vectorLowHalf(dest), asSingle(integers));
        m_assembler.vcvt_unsignedToFloatingPoint(vectorHighHalf(dest), asSingleUpper(integers));
    }
}

void MacroAssemblerARMv7::vectorTruncSat(SIMDInfo info, FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    // VCVT does what WebAssembly wants: it saturates, and NaN becomes 0.
    if (info.lane == SIMDLane::f32x4) {
        m_assembler.vcvt_f32ToI32(info.signMode, vectorRegister(dest), vectorRegister(input));
        return;
    }
    ASSERT(info.lane == SIMDLane::f64x2);
    FPRegisterID integers = vectorLowHalf(scratch);
    if (info.signMode == SIMDSignMode::Signed) {
        m_assembler.vcvt_floatingPointToSigned(asSingle(integers), vectorLowHalf(input));
        m_assembler.vcvt_floatingPointToSigned(asSingleUpper(integers), vectorHighHalf(input));
    } else {
        m_assembler.vcvt_floatingPointToUnsigned(asSingle(integers), vectorLowHalf(input));
        m_assembler.vcvt_floatingPointToUnsigned(asSingleUpper(integers), vectorHighHalf(input));
    }
    m_assembler.vmov_i32Zero(vectorHighHalf(scratch));
    moveVector(scratch, dest);
}

void MacroAssemblerARMv7::vectorPromote(FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    FPRegisterID floats = vectorLowHalf(scratch);
    m_assembler.vmov(floats, vectorLowHalf(input));
    m_assembler.vcvtds(vectorLowHalf(dest), asSingle(floats));
    m_assembler.vcvtds(vectorHighHalf(dest), asSingleUpper(floats));
}

void MacroAssemblerARMv7::vectorDemote(FPRegisterID input, FPRegisterID dest, FPRegisterID scratch)
{
    FPRegisterID floats = vectorLowHalf(scratch);
    m_assembler.vcvtsd(asSingle(floats), vectorLowHalf(input));
    m_assembler.vcvtsd(asSingleUpper(floats), vectorHighHalf(input));
    m_assembler.vmov_i32Zero(vectorHighHalf(scratch));
    moveVector(scratch, dest);
}

void MacroAssemblerARMv7::vectorSwizzle(FPRegisterID input, FPRegisterID control, FPRegisterID dest, FPRegisterID scratch)
{
    FPRegisterID result = dest == input || dest == control ? scratch : dest;
    vectorTableLookup(input, 1, control, result);
    moveVector(result, dest);
}

void MacroAssemblerARMv7::vectorTableLookup(FPRegisterID firstTable, unsigned registerCount, FPRegisterID control, FPRegisterID dest)
{
    forEachVectorHalf([&](auto half) { m_assembler.vtbl(half(dest), vectorLowHalf(firstTable), 2 * registerCount, half(control)); });
}

void MacroAssemblerARMv7::vectorTableLookupAndKeep(FPRegisterID table, FPRegisterID control, FPRegisterID dest)
{
    forEachVectorHalf([&](auto half) { m_assembler.vtbx(half(dest), vectorLowHalf(table), 2, half(control)); });
}

bool MacroAssemblerARMv7::tryVectorShuffle(v128_t pattern, FPRegisterID left, FPRegisterID right, FPRegisterID dest, FPRegisterID scratch)
{
    ASSERT(dest != left && dest != right);

    std::array<uint8_t, 16> indices;
    bool usesLeft = false;
    bool usesRight = false;
    for (unsigned i = 0; i < 16; ++i) {
        uint8_t index = pattern.u8x16[i];
        ASSERT(index < 32);
        if (left == right)
            index &= 15;
        (index < 16 ? usesLeft : usesRight) = true;
        indices[i] = index;
    }
    if (!usesLeft) {
        left = right;
        for (auto& index : indices)
            index -= 16;
    } else if (!usesRight)
        right = left;
    bool isUnary = left == right;

    auto matches = [&](auto&& indexAt) {
        for (unsigned i = 0; i < 16; ++i) {
            if (indices[i] != indexAt(i))
                return false;
        }
        return true;
    };
    // The register with the bytes 8 * i to 8 * i + 7 of both operands.
    auto source = [&](unsigned i) {
        FPRegisterID name = i < 2 ? left : right;
        return i & 1 ? vectorHighHalf(name) : vectorLowHalf(name);
    };
    // The element that bytes firstByte and following of the pattern pick, if they pick a whole one.
    auto wholeElement = [&](unsigned firstByte, unsigned bytes) -> std::optional<unsigned> {
        unsigned first = indices[firstByte];
        if (first % bytes)
            return std::nullopt;
        for (unsigned i = 1; i < bytes; ++i) {
            if (indices[firstByte + i] != first + i)
                return std::nullopt;
        }
        return first / bytes;
    };

    FPQuadRegisterID d = vectorRegister(dest);
    FPQuadRegisterID l = vectorRegister(left);
    FPQuadRegisterID r = vectorRegister(right);
    FPRegisterID low = vectorLowHalf(dest);
    FPRegisterID high = vectorHighHalf(dest);

    if (matches([](unsigned i) { return i; })) {
        moveVector(left, dest);
        return true;
    }

    static constexpr SIMDLane narrowLanes[] = { SIMDLane::i8x16, SIMDLane::i16x8, SIMDLane::i32x4 };
    for (SIMDLane lane : narrowLanes) {
        unsigned bytes = elementByteSize(lane);
        auto element = wholeElement(0, bytes);
        if (element && matches([&](unsigned i) { return *element * bytes + i % bytes; })) {
            m_assembler.vdup(lane, d, source(*element * bytes / 8), *element % (8 / bytes));
            return true;
        }
    }

    auto lowHalf = wholeElement(0, 8);
    auto highHalf = wholeElement(8, 8);
    if (lowHalf && highHalf) {
        m_assembler.vmov(low, source(*lowHalf));
        m_assembler.vmov(high, source(*highHalf));
        return true;
    }

    for (unsigned groupBytes : { 2, 4, 8 }) {
        for (SIMDLane lane : narrowLanes) {
            unsigned bytes = elementByteSize(lane);
            if (bytes >= groupBytes)
                break;
            if (!matches([&](unsigned i) { return i / groupBytes * groupBytes + groupBytes - bytes - i % groupBytes / bytes * bytes + i % bytes; }))
                continue;
            switch (groupBytes) {
            case 2:
                m_assembler.vrev16(lane, d, l);
                return true;
            case 4:
                m_assembler.vrev32(lane, d, l);
                return true;
            case 8:
                m_assembler.vrev64(lane, d, l);
                return true;
            }
        }
    }

    unsigned firstByte = indices[0];
    if (matches([&](unsigned i) { return (firstByte + i) % (isUnary ? 16 : 32); })) {
        if (firstByte < 16)
            m_assembler.vext(d, l, r, firstByte);
        else
            m_assembler.vext(d, r, l, firstByte - 16);
        return true;
    }

    for (SIMDLane lane : narrowLanes) {
        unsigned bytes = elementByteSize(lane);
        unsigned bits = bytes * CHAR_BIT;
        unsigned count = elementCount(lane);
        unsigned rightOffset = isUnary ? 0 : count;
        auto matchesElements = [&](auto&& elementAt) {
            return matches([&](unsigned i) { return elementAt(i / bytes) * bytes + i % bytes; });
        };
        for (unsigned odd : { 0, 1 }) {
            // Elements of the lower halves, or of the upper ones, in turns.
            if (matchesElements([&](unsigned i) { return i / 2 + odd * count / 2 + (i % 2) * rightOffset; })) {
                m_assembler.vmov(low, source(odd));
                m_assembler.vmov(high, source((isUnary ? 0 : 2) + odd));
                if (lane == SIMDLane::i32x4)
                    m_assembler.vtrn32(low, high);
                else
                    m_assembler.vzip(lane, low, high);
                return true;
            }
            // All even elements, or all odd ones.
            if (matchesElements([&](unsigned i) { return i < count / 2 ? 2 * i + odd : 2 * i - count + odd + rightOffset; })) {
                if (odd) {
                    m_assembler.vshrn(lane, low, l, bits);
                    m_assembler.vshrn(lane, high, r, bits);
                } else {
                    m_assembler.vmovn(lane, low, l);
                    m_assembler.vmovn(lane, high, r);
                }
                return true;
            }
            // Even elements, or odd ones, of both in turns.
            if (matchesElements([&](unsigned i) { return i / 2 * 2 + odd + (i % 2) * rightOffset; })) {
                if (odd) {
                    m_assembler.vmov(d, r);
                    m_assembler.vsri(promotedLane(lane), d, l, bits);
                } else {
                    m_assembler.vmov(d, l);
                    m_assembler.vsli(promotedLane(lane), d, r, bits);
                }
                return true;
            }
        }
    }

    // Any two elements of 32 bits for each half.
    std::array<unsigned, 4> words;
    for (unsigned i = 0; i < 4; ++i) {
        auto word = wholeElement(4 * i, 4);
        if (!word)
            return false;
        words[i] = *word;
    }
    auto makeHalf = [&](FPRegisterID half, unsigned first, unsigned second) {
        FPRegisterID firstSource = source(first / 2);
        FPRegisterID secondSource = source(second / 2);
        bool firstIsOdd = first % 2;
        bool secondIsOdd = second % 2;
        if (first == second)
            m_assembler.vdup(SIMDLane::i32x4, half, firstSource, firstIsOdd);
        else if (!firstIsOdd && second == first + 1)
            m_assembler.vmov(half, firstSource);
        else if (firstSource == secondSource)
            m_assembler.vrev64(SIMDLane::i32x4, half, firstSource);
        else if (firstIsOdd && !secondIsOdd)
            m_assembler.vext(half, firstSource, secondSource, 4);
        else if (firstIsOdd) {
            m_assembler.vmov(half, secondSource);
            m_assembler.vsri(SIMDLane::i64x2, half, firstSource, 32);
        } else {
            FPRegisterID inserted = secondSource;
            if (secondIsOdd) {
                inserted = vectorLowHalf(scratch);
                m_assembler.vdup(SIMDLane::i32x4, inserted, secondSource, 1);
            }
            m_assembler.vmov(half, firstSource);
            m_assembler.vsli(SIMDLane::i64x2, half, inserted, 32);
        }
    };
    makeHalf(low, words[0], words[1]);
    makeHalf(high, words[2], words[3]);
    return true;
}

// dest becomes 0 if the answer is 0, and something else if it is 1.
void MacroAssemblerARMv7::reduceVectorAnyTrue(FPRegisterID input, RegisterID dest, FPRegisterID scratch)
{
    FPRegisterID bits = vectorLowHalf(scratch);
    m_assembler.vorr(bits, vectorLowHalf(input), vectorHighHalf(input));
    m_assembler.vpmax_i(SIMDSignMode::Unsigned, SIMDLane::i32x4, bits, bits, bits);
    moveFloatTo32(bits, dest);
}

// The condition in which dest then compared with 0 means that the answer is 1.
MacroAssemblerARMv7::ResultCondition MacroAssemblerARMv7::reduceVectorAllTrue(SIMDInfo info, FPRegisterID input, RegisterID dest, FPRegisterID scratch)
{
    FPRegisterID elements = vectorLowHalf(scratch);
    FPRegisterID low = vectorLowHalf(input);
    FPRegisterID high = vectorHighHalf(input);
    switch (info.lane) {
    case SIMDLane::i8x16:
    case SIMDLane::i16x8:
        // Two rounds leave four or two elements that are 0 if one of those they stand for is.
        m_assembler.vpmin_i(SIMDSignMode::Unsigned, info.lane, elements, low, high);
        m_assembler.vpmin_i(SIMDSignMode::Unsigned, info.lane, elements, elements, elements);
        m_assembler.vceqz_i(info.lane, elements, elements);
        moveFloatTo32(elements, dest);
        return Zero;
    case SIMDLane::i32x4:
        m_assembler.vpmin_i(SIMDSignMode::Unsigned, SIMDLane::i32x4, elements, low, high);
        break;
    case SIMDLane::i64x2:
        m_assembler.vpmax_i(SIMDSignMode::Unsigned, SIMDLane::i32x4, elements, low, high);
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
    m_assembler.vpmin_i(SIMDSignMode::Unsigned, SIMDLane::i32x4, elements, elements, elements);
    moveFloatTo32(elements, dest);
    return NonZero;
}

void MacroAssemblerARMv7::vectorAnyTrue(FPRegisterID input, RegisterID dest, FPRegisterID scratch)
{
    reduceVectorAnyTrue(input, dest, scratch);
    m_assembler.cmp(dest, ARMThumbImmediate::makeEncodedImm(0));
    m_assembler.it(ARMv7Assembler::ConditionNE);
    m_assembler.mov(dest, ARMThumbImmediate::makeEncodedImm(1));
}

void MacroAssemblerARMv7::vectorAllTrue(SIMDInfo info, FPRegisterID input, RegisterID dest, FPRegisterID scratch)
{
    if (reduceVectorAllTrue(info, input, dest, scratch) == Zero) {
        m_assembler.clz(dest, dest); // 32 only for 0.
        m_assembler.lsr(dest, dest, 5);
        return;
    }
    m_assembler.cmp(dest, ARMThumbImmediate::makeEncodedImm(0));
    m_assembler.it(ARMv7Assembler::ConditionNE);
    m_assembler.mov(dest, ARMThumbImmediate::makeEncodedImm(1));
}

MacroAssemblerARMv7::Jump MacroAssemblerARMv7::branchVectorAnyTrue(ResultCondition cond, FPRegisterID input, FPRegisterID scratch)
{
    ASSERT(cond == Zero || cond == NonZero);
    RegisterID dest = getCachedDataTempRegisterIDAndInvalidate();
    reduceVectorAnyTrue(input, dest, scratch);
    return branchTest32(cond, dest, dest);
}

MacroAssemblerARMv7::Jump MacroAssemblerARMv7::branchVectorAllTrue(ResultCondition cond, SIMDInfo info, FPRegisterID input, FPRegisterID scratch)
{
    ASSERT(cond == Zero || cond == NonZero);
    RegisterID dest = getCachedDataTempRegisterIDAndInvalidate();
    ResultCondition isTrue = reduceVectorAllTrue(info, input, dest, scratch);
    return branchTest32(cond == NonZero ? isTrue : invert(isTrue), dest, dest);
}

void MacroAssemblerARMv7::vectorBitmask(SIMDInfo info, FPRegisterID input, RegisterID dest, FPRegisterID scratch)
{
    // Each step adds the bits of every second group to those of the group below, until the lowest byte holds them all.
    FPRegisterID bits = vectorLowHalf(scratch);
    auto fold = [&](SIMDLane lane, unsigned shift) { m_assembler.vsra(SIMDSignMode::Unsigned, lane, bits, bits, shift); };
    switch (info.lane) {
    case SIMDLane::i8x16: {
        FPQuadRegisterID all = vectorRegister(scratch);
        m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i8x16, all, vectorRegister(input), 7);
        m_assembler.vsra(SIMDSignMode::Unsigned, SIMDLane::i16x8, all, all, 7);
        m_assembler.vsra(SIMDSignMode::Unsigned, SIMDLane::i32x4, all, all, 14);
        m_assembler.vsra(SIMDSignMode::Unsigned, SIMDLane::i64x2, all, all, 28);
        m_assembler.vzip(SIMDLane::i8x16, bits, vectorHighHalf(scratch));
        m_assembler.vmovFromElement(SIMDSignMode::Unsigned, SIMDLane::i16x8, dest, bits, 0);
        return;
    }
    case SIMDLane::i16x8:
        m_assembler.vshrn(SIMDLane::i8x16, bits, vectorRegister(input), 8);
        m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i8x16, bits, bits, 7);
        fold(SIMDLane::i16x8, 7);
        fold(SIMDLane::i32x4, 14);
        fold(SIMDLane::i64x2, 28);
        m_assembler.vmovFromElement(SIMDSignMode::Unsigned, SIMDLane::i8x16, dest, bits, 0);
        return;
    case SIMDLane::i32x4:
        m_assembler.vshrn(SIMDLane::i16x8, bits, vectorRegister(input), 16);
        m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i16x8, bits, bits, 15);
        fold(SIMDLane::i32x4, 15);
        fold(SIMDLane::i64x2, 30);
        m_assembler.vmovFromElement(SIMDSignMode::Unsigned, SIMDLane::i8x16, dest, bits, 0);
        return;
    case SIMDLane::i64x2:
        m_assembler.vshrn(SIMDLane::i32x4, bits, vectorRegister(input), 32);
        m_assembler.vshr(SIMDSignMode::Unsigned, SIMDLane::i32x4, bits, bits, 31);
        fold(SIMDLane::i64x2, 31);
        moveFloatTo32(bits, dest);
        return;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
}

#endif // CPU(ARM_NEON)

} // namespace JSC

#endif // ENABLE(ASSEMBLER) && CPU(ARM_THUMB2)

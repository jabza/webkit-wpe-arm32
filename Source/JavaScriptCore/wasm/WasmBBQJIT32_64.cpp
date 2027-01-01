/*
 * Copyright (C) 2019-2023 Apple Inc. All rights reserved.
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
#include "WasmBBQJIT32_64.h"

#include "WasmBBQJIT.h"

#if ENABLE(WEBASSEMBLY_BBQJIT)
#if USE(JSVALUE32_64)

#include "B3Common.h"
#include "B3ValueRep.h"
#include "BinarySwitch.h"
#include "BytecodeStructs.h"
#include "CCallHelpers.h"
#include "CPU.h"
#include "CompilerTimingScope.h"
#include "GPRInfo.h"
#include "JSCast.h"
#include "JSWebAssemblyArray.h"
#include "JSWebAssemblyException.h"
#include "JSWebAssemblyStruct.h"
#include "MacroAssembler.h"
#include "RegisterSet.h"
#include "SIMDShuffle.h"
#include "WasmBBQDisassembler.h"
#include "WasmCallingConvention.h"
#include "WasmCompilationMode.h"
#include "WasmFormat.h"
#include "WasmFunctionParser.h"
#include "WasmIRGeneratorHelpers.h"
#include "WasmMemoryInformation.h"
#include "WasmModule.h"
#include "WasmModuleInformation.h"
#include "WasmOMGIRGenerator.h"
#include "WasmOperations.h"
#include "WasmOps.h"
#include "WasmThunks.h"
#include "WasmTypeDefinition.h"
#include <bit>
#include <wtf/Assertions.h>
#include <wtf/Compiler.h>
#include <wtf/MathExtras.h>
#include <wtf/StdLibExtras.h>

namespace JSC { namespace Wasm { namespace BBQJITImpl {

Location Location::fromArgumentLocation(ArgumentLocation argLocation, TypeKind type)
{
    switch (argLocation.location.kind()) {
    case ValueLocation::Kind::GPRRegister:
        if (typeNeedsGPR2(type))
            return Location::fromGPR2(argLocation.location.jsr().tagGPR(), argLocation.location.jsr().payloadGPR());
        return Location::fromGPR(argLocation.location.jsr().payloadGPR());
    case ValueLocation::Kind::FPRRegister:
        return Location::fromFPR(argLocation.location.fpr());
    case ValueLocation::Kind::StackArgument:
        return Location::fromStackArgument(argLocation.location.offsetFromSP());
    case ValueLocation::Kind::Stack:
        return Location::fromStack(argLocation.location.offsetFromFP());
    }
    RELEASE_ASSERT_NOT_REACHED();
}

Location Location::fromGPR2(GPRReg hi, GPRReg lo)
{
    ASSERT(hi != lo);

    // we canonicalize hi and lo to avoid a dreadful situation of having two
    // GPR2 locations (x, y) and (y, x) which we can't easliy generate a move between

    Location loc;
    loc.m_kind = Gpr2;
    if (hi > lo) {
        loc.m_gprhi = hi;
        loc.m_gprlo = lo;
    } else {
        loc.m_gprhi = lo;
        loc.m_gprlo = hi;
    }
    return loc;
}

bool Location::isRegister() const
{
    return isGPR() || isGPR2() || isFPR();
}

bool BBQJIT::typeNeedsGPR2(TypeKind type)
{
    return toValueKind(type) == TypeKind::I64;
}

uint32_t NODELETE BBQJIT::sizeOfType(TypeKind type)
{
    switch (type) {
    case TypeKind::I32:
    case TypeKind::F32:
        // NB: size in memory (on JSVALUE32_64 we represent even four-byte values as EncodedJSValue)
        return sizeof(EncodedJSValue);
    case TypeKind::I64:
    case TypeKind::F64:
        return 8;
    case TypeKind::V128:
        return 16;
    case TypeKind::I31ref:
    case TypeKind::Func:
    case TypeKind::Funcref:
    case TypeKind::Ref:
    case TypeKind::RefNull:
    case TypeKind::Rec:
    case TypeKind::Sub:
    case TypeKind::Subfinal:
    case TypeKind::Struct:
    case TypeKind::Structref:
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Array:
    case TypeKind::Arrayref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        return sizeof(EncodedJSValue);
    case TypeKind::Void:
        return 0;
    }
    return 0;
}

int32_t Value::asI64hi() const
{
    ASSERT(m_kind == Const);
    return m_i32_pair.hi;
}

int32_t Value::asI64lo() const
{
    ASSERT(m_kind == Const);
    return m_i32_pair.lo;
}

// This function is intentionally not using implicitSlots since arguments and results should not include implicit slot.
Location ControlData::allocateArgumentOrResult(BBQJIT& generator, TypeKind type, unsigned i, RegisterSet& remainingGPRs, RegisterSet& remainingFPRs)
{
    switch (type) {
    case TypeKind::V128:
    case TypeKind::F32:
    case TypeKind::F64: {
        if (remainingFPRs.isEmpty())
            return generator.canonicalSlot(Value::fromTemp(type, this->enclosedHeight() + i));
        auto reg = *remainingFPRs.begin();
        remainingFPRs.remove(reg);
        return Location::fromFPR(reg.fpr());
    }
    default:
        if (typeNeedsGPR2(type)) {
            auto next = remainingGPRs.begin();
            if (next != remainingGPRs.end()) {
                auto lo = (*next);
                if (++next != remainingGPRs.end()) {
                    auto hi = (*next);
                    remainingGPRs.remove(lo);
                    remainingGPRs.remove(hi);
                    return Location::fromGPR2(hi.gpr(), lo.gpr());
                }
            }
            return generator.canonicalSlot(Value::fromTemp(type, this->enclosedHeight() + i));
        }
        if (remainingGPRs.isEmpty())
            return generator.canonicalSlot(Value::fromTemp(type, this->enclosedHeight() + i));
        auto reg = *remainingGPRs.begin();
        remainingGPRs.remove(reg);
        return Location::fromGPR(reg.gpr());
    }
}

Value BBQJIT::instanceValue()
{
    return Value::pinned(TypeKind::I32, Location::fromGPR(GPRInfo::wasmContextInstancePointer));
}

// Tables
[[nodiscard]] PartialResult BBQJIT::addTableGet(unsigned tableIndex, Value index, Value& result)
{
    // FIXME: Emit this inline <https://bugs.webkit.org/show_bug.cgi?id=198506>.
    ASSERT(index.type() == TypeKind::I32);
    TypeKind returnType = m_info.tables[tableIndex].wasmType().kind;
    ASSERT(typeKindSizeInBytes(returnType) == 8);

    Vector<Value, 8> arguments = {
        instanceValue(),
        Value::fromI32(tableIndex),
        index
    };
    result = topValue(returnType);
    emitCCall(&operationGetWasmTableElement, arguments, result);
    Location resultLocation = loadIfNecessary(result);

    LOG_INSTRUCTION("TableGet", tableIndex, index, RESULT(result));

    m_jit.or32(resultLocation.asGPRhi(), resultLocation.asGPRlo(), wasmScratchGPR);
    recordJumpToThrowException(ExceptionType::OutOfBoundsTableAccess, m_jit.branchTest32(ResultCondition::Zero, wasmScratchGPR));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::getGlobal(uint32_t index, Value& result)
{
    const Wasm::GlobalInformation& global = m_info.globals[index];
    Type type = global.type;

    int32_t offset = JSWebAssemblyInstance::offsetOfGlobal(m_info, index);
    Value globalValue = Value::pinned(type.kind, Location::fromGlobal(offset));

    switch (global.bindingMode) {
    case Wasm::GlobalInformation::BindingMode::EmbeddedInInstance:
        result = topValue(type.kind);
        emitLoad(globalValue, loadIfNecessary(result));
        break;
    case Wasm::GlobalInformation::BindingMode::Portable:
        ASSERT(global.mutability == Wasm::Mutability::Mutable);
        m_jit.loadPtr(Address(GPRInfo::wasmContextInstancePointer, offset), wasmScratchGPR);
        result = topValue(type.kind);
        Location resultLocation = allocate(result);
        switch (type.kind) {
        case TypeKind::I32:
            m_jit.load32(Address(wasmScratchGPR), resultLocation.asGPR());
            break;
        case TypeKind::I31ref:
            m_jit.load32(Address(wasmScratchGPR), resultLocation.asGPRlo());
            m_jit.move(TrustedImm32(JSValue::Int32Tag), resultLocation.asGPRhi());
            break;
        case TypeKind::I64:
            m_jit.loadPair32(Address(wasmScratchGPR), resultLocation.asGPRlo(), resultLocation.asGPRhi());
            break;
        case TypeKind::F32:
            m_jit.loadFloat(Address(wasmScratchGPR), resultLocation.asFPR());
            break;
        case TypeKind::F64:
            m_jit.loadDouble(Address(wasmScratchGPR), resultLocation.asFPR());
            break;
        case TypeKind::V128:
            m_jit.loadVector(Address(wasmScratchGPR), resultLocation.asFPR());
            break;
        case TypeKind::Func:
        case TypeKind::Funcref:
        case TypeKind::Ref:
        case TypeKind::RefNull:
        case TypeKind::Rec:
        case TypeKind::Sub:
        case TypeKind::Subfinal:
        case TypeKind::Struct:
        case TypeKind::Structref:
        case TypeKind::Exnref:
        case TypeKind::Externref:
        case TypeKind::Array:
        case TypeKind::Arrayref:
        case TypeKind::Eqref:
        case TypeKind::Anyref:
        case TypeKind::Noexnref:
        case TypeKind::Noneref:
        case TypeKind::Nofuncref:
        case TypeKind::Noexternref:
            m_jit.loadPair32(Address(wasmScratchGPR), resultLocation.asGPRlo(), resultLocation.asGPRhi());
            break;
        case TypeKind::Void:
            break;
        }
        break;
    }

    LOG_INSTRUCTION("GetGlobal", index, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::setGlobal(uint32_t index, Value value)
{
    const Wasm::GlobalInformation& global = m_info.globals[index];
    Type type = global.type;

    int32_t offset = JSWebAssemblyInstance::offsetOfGlobal(m_info, index);
    Location valueLocation = locationOf(value);

    switch (global.bindingMode) {
    case Wasm::GlobalInformation::BindingMode::EmbeddedInInstance: {
        emitMove(value, Location::fromGlobal(offset));
        consume(value);
        if (isRefType(type))
            emitWriteBarrier(GPRInfo::wasmContextInstancePointer);
        break;
    }
    case Wasm::GlobalInformation::BindingMode::Portable: {
        ASSERT(global.mutability == Wasm::Mutability::Mutable);
        m_jit.loadPtr(Address(GPRInfo::wasmContextInstancePointer, offset), wasmScratchGPR);

        Location valueLocation;
        if (value.isConst() && value.isFloat()) {
            ScratchScope<0, 1> scratches(*this);
            valueLocation = Location::fromFPR(scratches.fpr(0));
            emitMoveConst(value, valueLocation);
        } else if (value.isConst()) {
            if (typeNeedsGPR2(value.type())) {
                ScratchScope<2, 0> scratches(*this);
                valueLocation = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            } else {
                ScratchScope<1, 0> scratches(*this);
                valueLocation = Location::fromGPR(scratches.gpr(0));
            }
            emitMoveConst(value, valueLocation);
        } else
            valueLocation = loadIfNecessary(value);
        ASSERT(valueLocation.isRegister());
        consume(value);

        switch (type.kind) {
        case TypeKind::I32:
            m_jit.store32(valueLocation.asGPR(), Address(wasmScratchGPR));
            break;
        case TypeKind::I64:
            m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), Address(wasmScratchGPR));
            break;
        case TypeKind::F32:
            m_jit.storeFloat(valueLocation.asFPR(), Address(wasmScratchGPR));
            break;
        case TypeKind::F64:
            m_jit.storeDouble(valueLocation.asFPR(), Address(wasmScratchGPR));
            break;
        case TypeKind::V128:
            m_jit.storeVector(valueLocation.asFPR(), Address(wasmScratchGPR));
            break;
        case TypeKind::I31ref:
        case TypeKind::Func:
        case TypeKind::Funcref:
        case TypeKind::Ref:
        case TypeKind::RefNull:
        case TypeKind::Rec:
        case TypeKind::Sub:
        case TypeKind::Subfinal:
        case TypeKind::Struct:
        case TypeKind::Structref:
        case TypeKind::Exnref:
        case TypeKind::Externref:
        case TypeKind::Array:
        case TypeKind::Arrayref:
        case TypeKind::Eqref:
        case TypeKind::Anyref:
        case TypeKind::Noexnref:
        case TypeKind::Noneref:
        case TypeKind::Nofuncref:
        case TypeKind::Noexternref:
            m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), Address(wasmScratchGPR));
            break;
        case TypeKind::Void:
            break;
        }
        if (isRefType(type)) {
            m_jit.loadPtr(Address(wasmScratchGPR, Wasm::Global::offsetOfOwner() - Wasm::Global::offsetOfValue()), wasmScratchGPR);
            emitWriteBarrier(wasmScratchGPR);
        }
        break;
    }
    }

    LOG_INSTRUCTION("SetGlobal", index, value, valueLocation);

    return { };
}

// Memory

[[nodiscard]] PartialResult BBQJIT::load(LoadOpType loadOp, Value pointer, Value& result, uint64_t uoffset, uint8_t memoryIndex)
{
    bool offsetAndSizeOverflows = m_info.memory(memoryIndex).isMemory64()
        ? sumOverflows<uint64_t>(uoffset, sizeOfLoadOp(loadOp))
        : sumOverflows<uint32_t>(uoffset, sizeOfLoadOp(loadOp));

    if (offsetAndSizeOverflows) [[unlikely]] {
        // FIXME: Same issue as in AirIRGenerator::load(): https://bugs.webkit.org/show_bug.cgi?id=166435
        emitThrowException(ExceptionType::OutOfBoundsMemoryAccess);
        consume(pointer);

        // Unreachable at runtime, so we just add a constant that makes the types work out.
        switch (loadOp) {
        case LoadOpType::I32Load8S:
        case LoadOpType::I32Load16S:
        case LoadOpType::I32Load:
        case LoadOpType::I32Load16U:
        case LoadOpType::I32Load8U:
            result = Value::fromI32(0);
            break;
        case LoadOpType::I64Load8S:
        case LoadOpType::I64Load8U:
        case LoadOpType::I64Load16S:
        case LoadOpType::I64Load32U:
        case LoadOpType::I64Load32S:
        case LoadOpType::I64Load:
        case LoadOpType::I64Load16U:
            result = Value::fromI64(0);
            break;
        case LoadOpType::F32Load:
            result = Value::fromF32(0);
            break;
        case LoadOpType::F64Load:
            result = Value::fromF64(0);
            break;
        }
    } else {
        result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, sizeOfLoadOp(loadOp), memoryIndex, [&](auto location) -> Value {
            consume(pointer);
            Value result = topValue(typeOfLoadOp(loadOp));
            Location resultLocation = allocate(result);

            switch (loadOp) {
            case LoadOpType::I32Load8S:
                m_jit.load8SignedExtendTo32(location, resultLocation.asGPR());
                break;
            case LoadOpType::I64Load8S:
                m_jit.load8SignedExtendTo32(location, resultLocation.asGPRlo());
                m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
                break;
            case LoadOpType::I32Load8U:
                m_jit.load8(location, resultLocation.asGPR());
                break;
            case LoadOpType::I64Load8U:
                m_jit.load8(location, resultLocation.asGPRlo());
                m_jit.xor32(resultLocation.asGPRhi(), resultLocation.asGPRhi());
                break;
            case LoadOpType::I32Load16S:
                m_jit.load16SignedExtendTo32(location, resultLocation.asGPR());
                break;
            case LoadOpType::I64Load16S:
                m_jit.load16SignedExtendTo32(location, resultLocation.asGPRlo());
                m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
                break;
            case LoadOpType::I32Load16U:
                m_jit.load16(location, resultLocation.asGPR());
                break;
            case LoadOpType::I64Load16U:
                m_jit.load16(location, resultLocation.asGPRlo());
                m_jit.xor32(resultLocation.asGPRhi(), resultLocation.asGPRhi());
                break;
            case LoadOpType::I32Load:
                m_jit.load32(location, resultLocation.asGPR());
                break;
            case LoadOpType::I64Load32U:
                m_jit.load32(location, resultLocation.asGPRlo());
                m_jit.xor32(resultLocation.asGPRhi(), resultLocation.asGPRhi());
                break;
            case LoadOpType::I64Load32S:
                m_jit.load32(location, resultLocation.asGPRlo());
                m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
                break;
            case LoadOpType::I64Load:
                m_jit.loadPair32(location, resultLocation.asGPRlo(), resultLocation.asGPRhi());
                break;
            case LoadOpType::F32Load:
                m_jit.load32(location, wasmScratchGPR);
                m_jit.move32ToFloat(wasmScratchGPR, resultLocation.asFPR());
                break;
            case LoadOpType::F64Load:
                m_jit.loadPair32(location, wasmScratchGPR, wasmScratchGPR2);
                m_jit.move64ToDouble(wasmScratchGPR2, wasmScratchGPR, resultLocation.asFPR());
                break;
            }

            return result;
        });
    }

    LOG_INSTRUCTION(LOAD_OP_NAMES[(unsigned)loadOp - (unsigned)I32Load], memoryIndex, pointer, uoffset, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::store(StoreOpType storeOp, Value pointer, Value value, uint64_t uoffset, uint8_t memoryIndex)
{
    Location valueLocation = locationOf(value);
    bool offsetAndSizeOverflows = m_info.memory(memoryIndex).isMemory64()
        ? sumOverflows<uint64_t>(uoffset, sizeOfStoreOp(storeOp))
        : sumOverflows<uint32_t>(uoffset, sizeOfStoreOp(storeOp));

    if (offsetAndSizeOverflows) [[unlikely]] {
        // FIXME: Same issue as in AirIRGenerator::load(): https://bugs.webkit.org/show_bug.cgi?id=166435
        emitThrowException(ExceptionType::OutOfBoundsMemoryAccess);
        consume(pointer);
        consume(value);
    } else {
        emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, sizeOfStoreOp(storeOp), memoryIndex, [&](auto location) -> void {
            Location valueLocation;
            if (value.isConst() && value.isFloat()) {
                ScratchScope<0, 1> scratches(*this);
                valueLocation = Location::fromFPR(scratches.fpr(0));
                emitMoveConst(value, valueLocation);
            } else if (!value.isConst()) {
                valueLocation = loadIfNecessary(value);
                ASSERT(valueLocation.isRegister());
            }

            consume(value);
            consume(pointer);

            switch (storeOp) {
            case StoreOpType::I64Store8:
                if (value.isConst())
                    m_jit.store8(TrustedImm32(static_cast<int32_t>(value.asI64())), location);
                else
                    m_jit.store8(valueLocation.asGPRlo(), location);
                return;
            case StoreOpType::I32Store8:
                if (value.isConst())
                    m_jit.store8(TrustedImm32(value.asI32()), location);
                else
                    m_jit.store8(valueLocation.asGPR(), location);
                return;
            case StoreOpType::I64Store16:
                if (value.isConst())
                    m_jit.store16(TrustedImm32(static_cast<int32_t>(value.asI64())), location);
                else
                    m_jit.store16(valueLocation.asGPRlo(), location);
                return;
            case StoreOpType::I32Store16:
                if (value.isConst())
                    m_jit.store16(TrustedImm32(value.asI32()), location);
                else
                    m_jit.store16(valueLocation.asGPR(), location);
                return;
            case StoreOpType::I64Store32:
                if (value.isConst())
                    m_jit.store32(TrustedImm32(static_cast<int32_t>(value.asI64())), location);
                else
                    m_jit.store32(valueLocation.asGPRlo(), location);
                return;
            case StoreOpType::I32Store:
                if (value.isConst())
                    m_jit.store32(TrustedImm32(value.asI32()), location);
                else
                    m_jit.store32(valueLocation.asGPR(), location);
                return;
            case StoreOpType::I64Store:
                if (value.isConst()) {
                    int64_t val = value.asI64();
                    m_jit.storePair32(TrustedImm32(static_cast<int32_t>(val)), TrustedImm32(static_cast<int32_t>(val >> 32)), location);
                } else
                    m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), location);
                return;
            case StoreOpType::F32Store: {
                ScratchScope<1, 0> scratches(*this);
                m_jit.moveFloatTo32(valueLocation.asFPR(), scratches.gpr(0));
                m_jit.store32(scratches.gpr(0), location);
                return;
            }
            case StoreOpType::F64Store: {
                ScratchScope<1, 0> scratches(*this);
                m_jit.moveDoubleTo64(valueLocation.asFPR(), wasmScratchGPR2, scratches.gpr(0));
                m_jit.storePair32(scratches.gpr(0), wasmScratchGPR2, location);
                return;
            }
            }
        });
    }

    LOG_INSTRUCTION(STORE_OP_NAMES[(unsigned)storeOp - (unsigned)I32Store], memoryIndex, pointer, uoffset, value, valueLocation);

    return { };
}

void BBQJIT::emitSanitizeAtomicResult(ExtAtomicOpType op, TypeKind resultType, Location source, Location dest)
{
    switch (resultType) {
    case TypeKind::I64: {
        switch (accessWidth(op)) {
        case Width8:
            m_jit.zeroExtend8To32(source.asGPR(), dest.asGPRlo());
            m_jit.xor32(dest.asGPRhi(), dest.asGPRhi());
            return;
        case Width16:
            m_jit.zeroExtend16To32(source.asGPR(), dest.asGPRlo());
            m_jit.xor32(dest.asGPRhi(), dest.asGPRhi());
            return;
        case Width32:
            m_jit.zeroExtend32ToWord(source.asGPR(), dest.asGPRlo());
            m_jit.xor32(dest.asGPRhi(), dest.asGPRhi());
            return;
        case Width64:
            emitMoveRegister(TypeKind::I64, source, dest);
            return;
        case Width128:
            RELEASE_ASSERT_NOT_REACHED();
            return;
        }
        return;
    }
    case TypeKind::I32:
        switch (accessWidth(op)) {
        case Width8:
            m_jit.zeroExtend8To32(source.asGPR(), dest.asGPR());
            return;
        case Width16:
            m_jit.zeroExtend16To32(source.asGPR(), dest.asGPR());
            return;
        case Width32:
            m_jit.move(source.asGPR(), dest.asGPR());
            return;
        case Width64:
            m_jit.move(source.asGPRlo(), dest.asGPR());
            return;
        case Width128:
            RELEASE_ASSERT_NOT_REACHED();
            return;
        }
        return;
    default:
        RELEASE_ASSERT_NOT_REACHED();
        return;
    }
}

void BBQJIT::emitSanitizeAtomicOperand(ExtAtomicOpType op, TypeKind operandType, Location source, Location dest)
{
    switch (operandType) {
    case TypeKind::I64:
        switch (accessWidth(op)) {
        case Width8:
            m_jit.zeroExtend8To32(source.asGPRlo(), dest.asGPR());
            return;
        case Width16:
            m_jit.zeroExtend16To32(source.asGPRlo(), dest.asGPR());
            return;
        case Width32:
            m_jit.move(source.asGPRlo(), dest.asGPR());
            return;
        case Width64:
            emitMoveRegister(TypeKind::I64, source, dest);
            return;
        case Width128:
            RELEASE_ASSERT_NOT_REACHED();
            return;
        }
        return;
    case TypeKind::I32:
        switch (accessWidth(op)) {
        case Width8:
            m_jit.zeroExtend8To32(source.asGPR(), dest.asGPR());
            return;
        case Width16:
            m_jit.zeroExtend16To32(source.asGPR(), dest.asGPR());
            return;
        case Width32:
            m_jit.move(source.asGPR(), dest.asGPR());
            return;
        case Width64:
            m_jit.move(source.asGPR(), dest.asGPRlo());
            m_jit.xor32(dest.asGPRhi(), dest.asGPRhi());
            return;
        case Width128:
            RELEASE_ASSERT_NOT_REACHED();
            return;
        }
        return;
    default:
        RELEASE_ASSERT_NOT_REACHED();
        return;
    }

}

Location BBQJIT::emitMaterializeAtomicOperand(Value value)
{
    Location valueLocation;

    if (value.isConst()) {
        switch (value.type()) {
        case TypeKind::I64: {
            ScratchScope<2, 0> scratches(*this);
            valueLocation = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            break;
        }
        case TypeKind::I32: {
            ScratchScope<1, 0> scratches(*this);
            valueLocation = Location::fromGPR(scratches.gpr(0));
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        emitMoveConst(value, valueLocation);
    } else
        valueLocation = loadIfNecessary(value);
    ASSERT(valueLocation.isRegister());

    consume(value);

    return valueLocation;
}

template<typename Functor>
void BBQJIT::emitAtomicOpGeneric(ExtAtomicOpType op, Address address, Location old, Location cur, const Functor& functor)
{
    Width accessWidth = this->accessWidth(op);

    // We need a CAS loop or a LL/SC loop. Using prepare/attempt jargon, we want:
    //
    // Block #reloop:
    //     Prepare
    //     Operation
    //     Attempt
    //   Successors: Then:#done, Else:#reloop
    // Block #done:
    //     Move oldValue, result

    // Prepare
    auto reloopLabel = m_jit.label();
    switch (accessWidth) {
    case Width8:
        m_jit.loadLink8(address, old.asGPR());
        break;
    case Width16:
        m_jit.loadLink16(address, old.asGPR());
        break;
    case Width32:
        m_jit.loadLink32(address, old.asGPR());
        break;
    case Width64:
        m_jit.loadLinkPair32(address, old.asGPRlo(), old.asGPRhi());
        break;
    case Width128:
        RELEASE_ASSERT_NOT_REACHED();
        break;
    }

    // Operation
    functor(old, cur);

    switch (accessWidth) {
    case Width8:
        m_jit.storeCond8(cur.asGPR(), address, wasmScratchGPR2);
        break;
    case Width16:
        m_jit.storeCond16(cur.asGPR(), address, wasmScratchGPR2);
        break;
    case Width32:
        m_jit.storeCond32(cur.asGPR(), address, wasmScratchGPR2);
        break;
    case Width64:
        m_jit.storeCondPair32(cur.asGPRlo(), cur.asGPRhi(), address, wasmScratchGPR2);
        break;
    case Width128:
        RELEASE_ASSERT_NOT_REACHED();
    }
    m_jit.branchTest32(ResultCondition::NonZero, wasmScratchGPR2).linkTo(reloopLabel, &m_jit);
}

[[nodiscard]] Value BBQJIT::emitAtomicLoadOp(ExtAtomicOpType loadOp, Type valueType, Location pointer, uint64_t uoffset)
{
    ASSERT(pointer.isGPR());

    // For Atomic access, we need SimpleAddress (uoffset = 0).
    if (uoffset)
        m_jit.addPtr(TrustedImmPtr(static_cast<int64_t>(uoffset)), pointer.asGPR());
    Address address = Address(pointer.asGPR());

    if (accessWidth(loadOp) != Width8)
        recordJumpToThrowException(ExceptionType::UnalignedMemoryAccess, m_jit.branchTest32(ResultCondition::NonZero, pointer.asGPR(), TrustedImm32(sizeOfAtomicOpMemoryAccess(loadOp) - 1)));

    Value result = topValue(valueType.kind);
    Location resultLocation;
    Location old, cur;

    switch (valueType.kind) {
    case TypeKind::I64:
        switch (canonicalWidth(accessWidth(loadOp))) {
        case Width32: {
            resultLocation = allocate(result);
            cur = Location::fromGPR(resultLocation.asGPRlo());
            ScratchScope<1, 0> scratches(*this);
            old = Location::fromGPR(scratches.gpr(0));
            break;
        }
        case Width64: {
            resultLocation = allocate(result);
            cur = resultLocation;
            ScratchScope<2, 0> scratches(*this);
            old = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    case TypeKind::I32:
        switch (canonicalWidth(accessWidth(loadOp))) {
        case Width32: {
            resultLocation = allocate(result);
            cur = resultLocation;
            ScratchScope<1, 0> scratches(*this);
            old = Location::fromGPR(scratches.gpr(0));
            break;
        }
        case Width64: {
            ScratchScope<4, 0> scratches(*this);
            cur = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            resultLocation = Location::fromGPR(scratches.gpr(0));
            ASSERT(resultLocation == allocateWithHint(result, resultLocation));
            old = Location::fromGPR2(scratches.gpr(3), scratches.gpr(2));
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }

    emitAtomicOpGeneric(loadOp, address, old, cur, [&](Location old, Location cur) {
        if (old.isGPR2()) {
            ASSERT(cur.asGPRlo() != old.asGPRhi());
            m_jit.move(old.asGPRlo(), cur.asGPRlo());
            m_jit.move(old.asGPRhi(), cur.asGPRhi());
        } else
            m_jit.move(old.asGPR(), cur.asGPR());
    });
    emitSanitizeAtomicResult(loadOp, valueType.kind, cur, resultLocation);

    return result;
}

void BBQJIT::emitAtomicStoreOp(ExtAtomicOpType storeOp, Type, Location pointer, Value value, uint64_t uoffset)
{
    ASSERT(pointer.isGPR());

    // For Atomic access, we need SimpleAddress (uoffset = 0).
    if (uoffset)
        m_jit.addPtr(TrustedImmPtr(static_cast<int64_t>(uoffset)), pointer.asGPR());
    Address address = Address(pointer.asGPR());

    if (accessWidth(storeOp) != Width8)
        recordJumpToThrowException(ExceptionType::UnalignedMemoryAccess, m_jit.branchTest32(ResultCondition::NonZero, pointer.asGPR(), TrustedImm32(sizeOfAtomicOpMemoryAccess(storeOp) - 1)));

    Location source, old, cur;
    switch (canonicalWidth(accessWidth(storeOp))) {
    case Width32: {
        Location valueLocation = emitMaterializeAtomicOperand(value);
        ScratchScope<1, 0> scratchSource(*this);
        source = Location::fromGPR(scratchSource.gpr(0));
        emitSanitizeAtomicOperand(storeOp, value.type(), valueLocation, source);
        ScratchScope<2, 0> scratchTmp(*this);
        old = Location::fromGPR(scratchTmp.gpr(0));
        cur = Location::fromGPR(scratchTmp.gpr(1));
        break;
    }
    case Width64: {
        Location valueLocation = emitMaterializeAtomicOperand(value);
        ScratchScope<2, 0> scratchSource(*this);
        source = Location::fromGPR2(scratchSource.gpr(1), scratchSource.gpr(0));
        emitSanitizeAtomicOperand(storeOp, value.type(), valueLocation, source);
        ScratchScope<4, 0> scratchTmp(*this);
        old = Location::fromGPR2(scratchTmp.gpr(1), scratchTmp.gpr(0));
        cur = Location::fromGPR2(scratchTmp.gpr(3), scratchTmp.gpr(2));
        break;
    }
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }

    emitAtomicOpGeneric(storeOp, address, old, cur, [&](Location, Location cur) {
        if (source.isGPR2()) {
            ASSERT(cur.asGPRlo() != source.asGPRhi());
            m_jit.move(source.asGPRlo(), cur.asGPRlo());
            m_jit.move(source.asGPRhi(), cur.asGPRhi());
        } else
            m_jit.move(source.asGPR(), cur.asGPR());
    });
}

Value BBQJIT::emitAtomicBinaryRMWOp(ExtAtomicOpType op, Type valueType, Location pointer, Value value, uint64_t uoffset)
{
    ASSERT(pointer.isGPR());

    // For Atomic access, we need SimpleAddress (uoffset = 0).
    if (uoffset)
        m_jit.addPtr(TrustedImmPtr(static_cast<int64_t>(uoffset)), pointer.asGPR());
    Address address = Address(pointer.asGPR());

    if (accessWidth(op) != Width8)
        recordJumpToThrowException(ExceptionType::UnalignedMemoryAccess, m_jit.branchTest32(ResultCondition::NonZero, pointer.asGPR(), TrustedImm32(sizeOfAtomicOpMemoryAccess(op) - 1)));

    Value result = topValue(valueType.kind);
    Location resultLocation;
    Location operand, old, cur;

    switch (valueType.kind) {
    case TypeKind::I64:
        switch (canonicalWidth(accessWidth(op))) {
        case Width32: {
            resultLocation = allocate(result);
            old = Location::fromGPR(resultLocation.asGPRlo());
            Location valueLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<1, 0> scratchOperand(*this, old);
            operand = Location::fromGPR(scratchOperand.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), valueLocation, operand);
            ScratchScope<1, 0> scratchTmp(*this, old);
            cur = Location::fromGPR(scratchTmp.gpr(0));
            break;
        }
        case Width64: {
            resultLocation = allocate(result);
            old = resultLocation;
            Location valueLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<2, 0> scratchOperand(*this, old);
            operand = Location::fromGPR2(scratchOperand.gpr(1), scratchOperand.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), valueLocation, operand);
            ScratchScope<2, 0> scratchTmp(*this, old);
            cur = Location::fromGPR2(scratchTmp.gpr(1), scratchTmp.gpr(0));
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    case TypeKind::I32:
        switch (canonicalWidth(accessWidth(op))) {
        case Width32: {
            resultLocation = allocate(result);
            old = resultLocation;
            Location valueLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<1, 0> scratchOperand(*this, old);
            operand = Location::fromGPR(scratchOperand.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), valueLocation, operand);
            ScratchScope<1, 0> scratchTmp(*this, old);
            cur = Location::fromGPR(scratchTmp.gpr(0));
            break;
        }
        case Width64: {
            ScratchScope<2, 0> scratchResult(*this);
            old = Location::fromGPR2(scratchResult.gpr(1), scratchResult.gpr(0));
            resultLocation = Location::fromGPR(scratchResult.gpr(0));
            ASSERT(resultLocation == allocateWithHint(result, resultLocation));
            Location valueLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<2, 0> scratchOperand(*this);
            operand = Location::fromGPR2(scratchOperand.gpr(1), scratchOperand.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), valueLocation, operand);
            ScratchScope<2, 0> scratchTmp(*this);
            cur = Location::fromGPR2(scratchTmp.gpr(1), scratchTmp.gpr(0));
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }

    emitAtomicOpGeneric(op, address, old, cur, [&](Location old, Location cur) {
        switch (op) {
        case ExtAtomicOpType::I32AtomicRmw16AddU:
        case ExtAtomicOpType::I32AtomicRmw8AddU:
        case ExtAtomicOpType::I32AtomicRmwAdd:
        case ExtAtomicOpType::I64AtomicRmw8AddU:
        case ExtAtomicOpType::I64AtomicRmw16AddU:
        case ExtAtomicOpType::I64AtomicRmw32AddU:
            m_jit.add32(old.asGPR(), operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwAdd:
            m_jit.add64(old.asGPRhi(), old.asGPRlo(),
                operand.asGPRhi(), operand.asGPRlo(),
                cur.asGPRhi(), cur.asGPRlo());
            break;
        case ExtAtomicOpType::I32AtomicRmw8SubU:
        case ExtAtomicOpType::I32AtomicRmw16SubU:
        case ExtAtomicOpType::I32AtomicRmwSub:
        case ExtAtomicOpType::I64AtomicRmw8SubU:
        case ExtAtomicOpType::I64AtomicRmw16SubU:
        case ExtAtomicOpType::I64AtomicRmw32SubU:
            m_jit.sub32(old.asGPR(), operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwSub:
            m_jit.sub64(old.asGPRhi(), old.asGPRlo(),
                operand.asGPRhi(), operand.asGPRlo(),
                cur.asGPRhi(), cur.asGPRlo());
            break;
        case ExtAtomicOpType::I32AtomicRmw8AndU:
        case ExtAtomicOpType::I32AtomicRmw16AndU:
        case ExtAtomicOpType::I32AtomicRmwAnd:
        case ExtAtomicOpType::I64AtomicRmw8AndU:
        case ExtAtomicOpType::I64AtomicRmw16AndU:
        case ExtAtomicOpType::I64AtomicRmw32AndU:
            m_jit.and32(old.asGPR(), operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwAnd:
            m_jit.and32(old.asGPRhi(), operand.asGPRhi(), cur.asGPRhi());
            m_jit.and32(old.asGPRlo(), operand.asGPRlo(), cur.asGPRlo());
            break;
        case ExtAtomicOpType::I32AtomicRmw8OrU:
        case ExtAtomicOpType::I32AtomicRmw16OrU:
        case ExtAtomicOpType::I32AtomicRmwOr:
        case ExtAtomicOpType::I64AtomicRmw8OrU:
        case ExtAtomicOpType::I64AtomicRmw16OrU:
        case ExtAtomicOpType::I64AtomicRmw32OrU:
            m_jit.or32(old.asGPR(), operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwOr:
            m_jit.or32(old.asGPRhi(), operand.asGPRhi(), cur.asGPRhi());
            m_jit.or32(old.asGPRlo(), operand.asGPRlo(), cur.asGPRlo());
            break;
        case ExtAtomicOpType::I32AtomicRmw8XorU:
        case ExtAtomicOpType::I32AtomicRmw16XorU:
        case ExtAtomicOpType::I32AtomicRmwXor:
        case ExtAtomicOpType::I64AtomicRmw8XorU:
        case ExtAtomicOpType::I64AtomicRmw16XorU:
        case ExtAtomicOpType::I64AtomicRmw32XorU:
            m_jit.xor32(old.asGPR(), operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwXor:
            m_jit.xor32(old.asGPRhi(), operand.asGPRhi(), cur.asGPRhi());
            m_jit.xor32(old.asGPRlo(), operand.asGPRlo(), cur.asGPRlo());
            break;
        case ExtAtomicOpType::I32AtomicRmw8XchgU:
        case ExtAtomicOpType::I32AtomicRmw16XchgU:
        case ExtAtomicOpType::I32AtomicRmwXchg:
        case ExtAtomicOpType::I64AtomicRmw8XchgU:
        case ExtAtomicOpType::I64AtomicRmw16XchgU:
        case ExtAtomicOpType::I64AtomicRmw32XchgU:
            m_jit.move(operand.asGPR(), cur.asGPR());
            break;
        case ExtAtomicOpType::I64AtomicRmwXchg:
            ASSERT(cur.asGPRlo() != operand.asGPRhi());
            m_jit.move(operand.asGPRlo(), cur.asGPRlo());
            m_jit.move(operand.asGPRhi(), cur.asGPRhi());
            break;
        default:
            RELEASE_ASSERT_NOT_REACHED();
            break;
        }
    });
    emitSanitizeAtomicResult(op, valueType.kind, old, resultLocation);

    return result;
}

[[nodiscard]] Value BBQJIT::emitAtomicCompareExchange(ExtAtomicOpType op, Type valueType, Location pointer, Value expected, Value value, uint64_t uoffset)
{
    ASSERT(pointer.isGPR());

    // For Atomic access, we need SimpleAddress (uoffset = 0).
    if (uoffset)
        m_jit.addPtr(TrustedImmPtr(static_cast<int64_t>(uoffset)), pointer.asGPR());
    Address address = Address(pointer.asGPR());

    if (accessWidth(op) != Width8)
        recordJumpToThrowException(ExceptionType::UnalignedMemoryAccess, m_jit.branchTest32(ResultCondition::NonZero, pointer.asGPR(), TrustedImm32(sizeOfAtomicOpMemoryAccess(op) - 1)));

    Value result = topValue(valueType.kind);
    Location resultLocation;
    Location a, b, old, cur;

    switch (valueType.kind) {
    case TypeKind::I64:
        switch (canonicalWidth(accessWidth(op))) {
        case Width32: {
            resultLocation = allocate(result);
            old = Location::fromGPR(resultLocation.asGPRlo());
            Location aLocation = emitMaterializeAtomicOperand(expected);
            ScratchScope<1, 0> scratchA(*this, old);
            a = Location::fromGPR(scratchA.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), aLocation, a);
            Location bLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<1, 0> scratchB(*this, old);
            b = Location::fromGPR(scratchB.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), bLocation, b);
            cur = old;
            break;
        }
        case Width64: {
            resultLocation = allocate(result);
            old = resultLocation;
            Location aLocation = emitMaterializeAtomicOperand(expected);
            ScratchScope<2, 0> scratchA(*this, old);
            a = Location::fromGPR2(scratchA.gpr(1), scratchA.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), aLocation, a);
            Location bLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<2, 0> scratchB(*this, old);
            b = Location::fromGPR2(scratchB.gpr(1), scratchB.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), bLocation, b);
            cur = old;
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    case TypeKind::I32:
        switch (canonicalWidth(accessWidth(op))) {
        case Width32: {
            resultLocation = allocate(result);
            old = resultLocation;
            Location aLocation = emitMaterializeAtomicOperand(expected);
            ScratchScope<1, 0> scratchA(*this, old);
            a = Location::fromGPR(scratchA.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), aLocation, a);
            Location bLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<1, 0> scratchB(*this, old);
            b = Location::fromGPR(scratchB.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), bLocation, b);
            cur = old;
            break;
        }
        case Width64: {
            ScratchScope<2, 0> scratchResult(*this);
            old = Location::fromGPR2(scratchResult.gpr(1), scratchResult.gpr(0));
            resultLocation = Location::fromGPR(scratchResult.gpr(0));
            ASSERT(resultLocation == allocateWithHint(result, resultLocation));
            Location aLocation = emitMaterializeAtomicOperand(expected);
            ScratchScope<2, 0> scratchA(*this);
            a = Location::fromGPR2(scratchA.gpr(1), scratchA.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), aLocation, a);
            Location bLocation = emitMaterializeAtomicOperand(value);
            ScratchScope<2, 0> scratchB(*this);
            b = Location::fromGPR2(scratchB.gpr(1), scratchB.gpr(0));
            emitSanitizeAtomicOperand(op, value.type(), bLocation, b);
            cur = old;
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }

    JumpList failure;

    emitAtomicOpGeneric(op, address, old, cur, [&](Location old, Location cur) {
        emitSanitizeAtomicResult(op, valueType.kind, old, resultLocation);
        if (old.isGPR2()) {
            failure.append(m_jit.branch32(RelationalCondition::NotEqual, old.asGPRlo(), a.asGPRlo()));
            failure.append(m_jit.branch32(RelationalCondition::NotEqual, old.asGPRhi(), a.asGPRhi()));
            m_jit.move(b.asGPRlo(), cur.asGPRlo());
            m_jit.move(b.asGPRhi(), cur.asGPRhi());
        } else {
            failure.append(m_jit.branch32(RelationalCondition::NotEqual, old.asGPR(), a.asGPR()));
            m_jit.move(b.asGPR(), cur.asGPR());
        }
    });
    emitSanitizeAtomicResult(op, valueType.kind, a, resultLocation);
    failure.link(&m_jit);

    return result;
}

void BBQJIT::truncInBounds(TruncationKind truncationKind, Location operandLocation, Location resultLocation, FPRReg scratch1FPR, FPRReg scratch2FPR)
{
    switch (truncationKind) {
    case TruncationKind::I32TruncF32S:
        m_jit.truncateFloatToInt32(operandLocation.asFPR(), resultLocation.asGPR());
        break;
    case TruncationKind::I32TruncF64S:
        m_jit.truncateDoubleToInt32(operandLocation.asFPR(), resultLocation.asGPR());
        break;
    case TruncationKind::I32TruncF32U:
        m_jit.truncateFloatToUint32(operandLocation.asFPR(), resultLocation.asGPR());
        break;
    case TruncationKind::I32TruncF64U:
        m_jit.truncateDoubleToUint32(operandLocation.asFPR(), resultLocation.asGPR());
        break;
    case TruncationKind::I64TruncF32S: {
        m_jit.truncateFloatToInt64(operandLocation.asFPR(), resultLocation.asGPRlo(), resultLocation.asGPRhi(), scratch1FPR, scratch2FPR);
        break;
    }
    case TruncationKind::I64TruncF64S: {
        m_jit.truncateDoubleToInt64(operandLocation.asFPR(), resultLocation.asGPRlo(), resultLocation.asGPRhi(), scratch1FPR, scratch2FPR);
        break;
    }
    case TruncationKind::I64TruncF32U: {
        m_jit.truncateFloatToUint64(operandLocation.asFPR(), resultLocation.asGPRlo(), resultLocation.asGPRhi(), scratch1FPR, scratch2FPR);
        break;
    }
    case TruncationKind::I64TruncF64U: {
        m_jit.truncateDoubleToUint64(operandLocation.asFPR(), resultLocation.asGPRlo(), resultLocation.asGPRhi(), scratch1FPR, scratch2FPR);
        break;
    }
    }
}

// GC
[[nodiscard]] PartialResult BBQJIT::addRefI31(ExpressionType value, ExpressionType& result)
{
    if (value.isConst()) {
        uint32_t lo32 = (value.asI32() << 1) >> 1;
        result = Value::fromI64(JSValue::encode(JSValue(JSValue::Int32Tag, lo32)));
        LOG_INSTRUCTION("RefI31", value, RESULT(result));
        return { };
    }

    Location initialValue = loadIfNecessary(value);
    consume(value);

    result = topValue(TypeKind::I64);
    Location resultLocation = allocateWithHint(result, initialValue);

    LOG_INSTRUCTION("RefI31", value, RESULT(result));

    m_jit.lshift32(initialValue.asGPR(), TrustedImm32(1), resultLocation.asGPRlo());
    m_jit.rshift32(TrustedImm32(1), resultLocation.asGPRlo());
    m_jit.move(TrustedImm32(JSValue::Int32Tag), resultLocation.asGPRhi());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI31GetS(TypedExpression typedValue, ExpressionType& result)
{
    auto value = typedValue.value();
    if (value.isConst()) {
        if (JSValue::decode(value.asI64()).isNumber())
            result = Value::fromI32((value.asI64() << 33) >> 33);
        else {
            emitThrowException(ExceptionType::NullI31Get);
            result = Value::fromI32(0);
        }

        LOG_INSTRUCTION("I31GetS", value, RESULT(result));

        return { };
    }


    Location initialValue = loadIfNecessary(value);
    if (typedValue.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullI31Get, initialValue);
    consume(value);

    result = topValue(TypeKind::I32);
    Location resultLocation = allocateWithHint(result, initialValue);

    LOG_INSTRUCTION("I31GetS", value, RESULT(result));

    m_jit.move(initialValue.asGPRlo(), resultLocation.asGPR());

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI31GetU(TypedExpression typedValue, ExpressionType& result)
{
    auto value = typedValue.value();
    if (value.isConst()) {
        if (JSValue::decode(value.asI64()).isNumber())
            result = Value::fromI32(value.asI64() & 0x7fffffffu);
        else {
            emitThrowException(ExceptionType::NullI31Get);
            result = Value::fromI32(0);
        }

        LOG_INSTRUCTION("I31GetU", value, RESULT(result));

        return { };
    }


    Location initialValue = loadIfNecessary(value);
    if (typedValue.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullI31Get, initialValue);
    consume(value);

    result = topValue(TypeKind::I32);
    Location resultLocation = allocateWithHint(result, initialValue);

    LOG_INSTRUCTION("I31GetU", value, RESULT(result));

    m_jit.and32(TrustedImm32(0x7fffffff), initialValue.asGPRlo(), resultLocation.asGPR());

    return { };
}

// This will replace the existing value with a new value. Note that if this is an F32 then the top bits may be garbage but that's ok for our current usage.
Value BBQJIT::marshallToI64(Value value)
{
    ASSERT(!value.isLocal());
    if (value.isConst()) {
        switch (value.type()) {
        case TypeKind::F64:
            return Value::fromI64(std::bit_cast<uint64_t>(value.asF64()));
        case TypeKind::F32:
        case TypeKind::I32:
            return Value::fromI64(std::bit_cast<uint32_t>(value.asI32()));
        default:
            return value;
        }
    }
    switch (value.type()) {
    case TypeKind::F64:
        flushValue(value);
        return Value::fromTemp(TypeKind::I64, value.asTemp());
    case TypeKind::F32:
    case TypeKind::I32: {
        flushValue(value);
        Location slot = canonicalSlot(value);
        m_jit.store32(TrustedImm32(0), slot.asAddress().withOffset(4));
        return Value::fromTemp(TypeKind::I64, value.asTemp());
    }
    default:
        return value;
    }
}

// C's calling convention has no v128, so it goes as two halves, which are left on the stack.
std::pair<Value, Value> BBQJIT::marshallVectorToI64s(Value value)
{
    ASSERT(value.type() == TypeKind::V128);
    ASSERT(!value.isLocal());
    flushValue(value);
    int32_t offset = canonicalSlot(value).asStackOffset();
    consume(value);
    return {
        Value::pinned(TypeKind::I64, Location::fromStack(offset)),
        Value::pinned(TypeKind::I64, Location::fromStack(offset + static_cast<int32_t>(sizeof(uint64_t))))
    };
}

[[nodiscard]] PartialResult BBQJIT::addArrayNew(TypeSignatureIndex typeIndex, ExpressionType size, ExpressionType initValue, ExpressionType& result)
{
    result = topValue(TypeKind::Arrayref);

    if (initValue.type() == TypeKind::V128) {
        auto [lane0, lane1] = marshallVectorToI64s(initValue);
        Vector<Value, 8> arguments = {
            instanceValue(),
            Value::fromI32(typeIndex.rawIndex()),
            size,
            lane0,
            lane1,
        };
        emitCCall(operationWasmArrayNewVector, arguments, result);
    } else {
        initValue = marshallToI64(initValue);

        Vector<Value, 8> arguments = {
            instanceValue(),
            Value::fromI32(typeIndex.rawIndex()),
            size,
            initValue,
        };
        emitCCall(operationWasmArrayNew, arguments, result);
    }

    Location resultLocation = loadIfNecessary(result);
    emitThrowOnNullReference(ExceptionType::BadArrayNew, resultLocation);

    LOG_INSTRUCTION("ArrayNew", typeIndex, size, initValue, RESULT(result));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addArrayNewFixed(TypeSignatureIndex typeIndex, ArgumentList& args, ExpressionType& result)
{
    // Allocate an uninitialized array whose length matches the argument count
    // FIXME: inline the allocation.
    // https://bugs.webkit.org/show_bug.cgi?id=244388
    Vector<Value, 8> arguments = {
        instanceValue(),
        Value::fromI32(typeIndex.rawIndex()),
        Value::fromI32(args.size()),
    };
    Value allocationResult = Value::fromTemp(TypeKind::Arrayref, currentControlData().enclosedHeight() + currentControlData().implicitSlots() + m_parser->expressionStack().size() + args.size());
    emitCCall(operationWasmArrayNewEmpty, arguments, allocationResult);

    Location allocationResultLocation = loadIfNecessary(allocationResult);
    emitThrowOnNullReference(ExceptionType::BadArrayNew, allocationResultLocation);

    for (uint32_t i = 0; i < args.size(); ++i) {
        // Emit the array set code -- note that this omits the bounds check, since
        // if operationWasmArrayNewEmpty() returned a non-null value, it's an array of the right size
        allocationResultLocation = loadIfNecessary(allocationResult);
        Value pinnedResult = Value::pinned(TypeKind::I64, allocationResultLocation);
        emitArraySetUnchecked(typeIndex, pinnedResult, Value::fromI32(i), args[i]);
        consume(pinnedResult);
    }

    result = topValue(TypeKind::Arrayref);
    Location resultLocation;

    // If args.isEmpty() then allocationResult.asTemp() == result.asTemp() so we will consume our result.
    if (args.size()) {
        consume(allocationResult);
        resultLocation = allocate(result);
        emitMove(allocationResult.type(), allocationResultLocation, resultLocation);
        if (isRefType(getArrayElementType(typeIndex).unpacked()))
            emitWriteBarrier(resultLocation.asGPRlo());
    } else {
        RELEASE_ASSERT(result.asTemp() == allocationResult.asTemp());
        resultLocation = allocationResultLocation;
    }

    LOG_INSTRUCTION("ArrayNewFixed", typeIndex, args.size(), RESULT(result));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addArrayNewDefault(TypeSignatureIndex typeIndex, ExpressionType size, ExpressionType& result)
{
    Vector<Value, 8> arguments = {
        instanceValue(),
        Value::fromI32(typeIndex.rawIndex()),
        size,
    };
    result = topValue(TypeKind::Arrayref);
    emitCCall(&operationWasmArrayNewEmpty, arguments, result);

    Location resultLocation = loadIfNecessary(result);
    emitThrowOnNullReference(ExceptionType::BadArrayNew, resultLocation);

    LOG_INSTRUCTION("ArrayNewDefault", typeIndex, size, RESULT(result));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addArrayGet(ExtGCOpType arrayGetKind, TypeSignatureIndex typeIndex, TypedExpression typedArray, ExpressionType index, ExpressionType& result)
{
    auto arrayref = typedArray.value();
    StorageType elementType = getArrayElementType(typeIndex);
    Type resultType = elementType.unpacked();

    if (arrayref.isConst()) {
        ASSERT(arrayref.asI64() == JSValue::encode(jsNull()));
        emitThrowException(ExceptionType::NullAccess);
        result = topValue(resultType.kind);
        return { };
    }

    Location arrayLocation = loadIfNecessary(arrayref);
    if (typedArray.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullAccess, arrayLocation);

    Location indexLocation;
    if (index.isConst()) {
        m_jit.load32(MacroAssembler::Address(arrayLocation.asGPRlo(), JSWebAssemblyArray::offsetOfSize()), wasmScratchGPR);
        recordJumpToThrowException(ExceptionType::OutOfBoundsArrayGet,
            m_jit.branch32(MacroAssembler::BelowOrEqual, wasmScratchGPR, TrustedImm32(index.asI32())));
    } else {
        indexLocation = loadIfNecessary(index);
        recordJumpToThrowException(ExceptionType::OutOfBoundsArrayGet,
            m_jit.branch32(MacroAssembler::AboveOrEqual, indexLocation.asGPR(), MacroAssembler::Address(arrayLocation.asGPRlo(), JSWebAssemblyArray::offsetOfSize())));
    }

    emitArrayGetPayload(elementType, arrayLocation.asGPRlo(), wasmScratchGPR);

    consume(arrayref);
    result = topValue(resultType.kind);
    Location resultLocation = allocate(result);

    if (index.isConst()) {
        auto fieldAddress = MacroAssembler::Address(wasmScratchGPR, elementType.elementSize() * index.asI32());

        if (elementType.is<PackedType>()) {
            switch (elementType.as<Wasm::PackedType>()) {
            case Wasm::PackedType::I8:
                m_jit.load8(fieldAddress, resultLocation.asGPR());
                break;
            case Wasm::PackedType::I16:
                m_jit.load16(fieldAddress, resultLocation.asGPR());
                break;
            }
        } else {
            ASSERT(elementType.is<Type>());
            switch (result.type()) {
            case TypeKind::I32: {
                m_jit.load32(fieldAddress, resultLocation.asGPR());
                break;
            }
            case TypeKind::I64:
                m_jit.loadPair32(fieldAddress, resultLocation.asGPRlo(), resultLocation.asGPRhi());
                break;
            case TypeKind::F32:
                m_jit.loadFloat(fieldAddress, resultLocation.asFPR());
                break;
            case TypeKind::F64:
                m_jit.loadDouble(fieldAddress, resultLocation.asFPR());
                break;
            case TypeKind::V128:
                m_jit.loadVector(fieldAddress, resultLocation.asFPR());
                break;
            default:
                RELEASE_ASSERT_NOT_REACHED();
                break;
            }
        }
    } else {
        auto scale = static_cast<MacroAssembler::Scale>(std::bit_width(std::min<size_t>(elementType.elementSize(), sizeof(uint64_t))) - 1);
        auto fieldBaseIndex = MacroAssembler::BaseIndex(wasmScratchGPR, indexLocation.asGPR(), scale);

        if (elementType.is<PackedType>()) {
            switch (elementType.as<Wasm::PackedType>()) {
            case Wasm::PackedType::I8:
                m_jit.load8(fieldBaseIndex, resultLocation.asGPR());
                break;
            case Wasm::PackedType::I16:
                m_jit.load16(fieldBaseIndex, resultLocation.asGPR());
                break;
            }
        } else {
            ASSERT(elementType.is<Type>());
            switch (result.type()) {
            case TypeKind::I32:
                m_jit.load32(fieldBaseIndex, resultLocation.asGPR());
                break;
            case TypeKind::I64:
                m_jit.loadPair32(fieldBaseIndex, resultLocation.asGPRlo(), resultLocation.asGPRhi());
                break;
            case TypeKind::F32:
                m_jit.loadFloat(fieldBaseIndex, resultLocation.asFPR());
                break;
            case TypeKind::F64:
                m_jit.loadDouble(fieldBaseIndex, resultLocation.asFPR());
                break;
            case TypeKind::V128:
                // BaseIndex has no scale of 16.
                m_jit.lshift32(indexLocation.asGPR(), TrustedImm32(4), wasmScratchGPR2);
                m_jit.add32(wasmScratchGPR2, wasmScratchGPR);
                m_jit.loadVector(Address(wasmScratchGPR), resultLocation.asFPR());
                break;
            default:
                RELEASE_ASSERT_NOT_REACHED();
                break;
            }
        }
    }

    consume(index);

    if (result.type() == TypeKind::I32) {
        switch (arrayGetKind) {
        case ExtGCOpType::ArrayGet:
            break;
        case ExtGCOpType::ArrayGetU:
            LOG_INSTRUCTION("ArrayGetU", typeIndex, arrayref, index, RESULT(result));
            return { };
        case ExtGCOpType::ArrayGetS: {
            ASSERT(resultType.kind == TypeKind::I32);
            uint8_t bitShift = (sizeof(uint32_t) - elementType.elementSize()) * 8;

            m_jit.lshift32(TrustedImm32(bitShift), resultLocation.asGPR());
            m_jit.rshift32(TrustedImm32(bitShift), resultLocation.asGPR());
            LOG_INSTRUCTION("ArrayGetS", typeIndex, arrayref, index, RESULT(result));
            return { };
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
            return { };
        }
    }

    LOG_INSTRUCTION("ArrayGet", typeIndex, arrayref, index, RESULT(result));

    return { };
}

void BBQJIT::emitArraySetUnchecked(TypeSignatureIndex typeIndex, Value arrayref, Value index, Value value)
{
    StorageType elementType = getArrayElementType(typeIndex);

    Location arrayLocation;
    if (arrayref.isPinned())
        arrayLocation = locationOf(arrayref);
    else
        arrayLocation = loadIfNecessary(arrayref);
    ScratchScope<1, 0> tmp(*this);
    auto payloadGPR = tmp.gpr(0);
    emitArrayGetPayload(elementType, arrayLocation.asGPRlo(), payloadGPR);
    if (index.isConst()) {
        ScratchScope<1, 0> scratches(*this);
        auto fieldAddress = MacroAssembler::Address(payloadGPR, elementType.elementSize() * index.asI32());

        Location valueLocation;
        if (value.isConst() && value.isFloat()) {
            ScratchScope<0, 1> scratches(*this);
            valueLocation = Location::fromFPR(scratches.fpr(0));
            // Materialize the constant to ensure constant blinding.
            emitMoveConst(value, valueLocation);
        } else if (value.isConst() && typeNeedsGPR2(value.type())) {
            ScratchScope<2, 0> scratches(*this);
            valueLocation = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            // Materialize the constant to ensure constant blinding.
            emitMoveConst(value, valueLocation);
        } else if (value.isConst()) {
            ScratchScope<1, 0> scratches(*this);
            valueLocation = Location::fromGPR(scratches.gpr(0));
            // Materialize the constant to ensure constant blinding.
            emitMoveConst(value, valueLocation);
        } else
            valueLocation = loadIfNecessary(value);
        ASSERT(valueLocation.isRegister());

        if (elementType.is<PackedType>()) {
            switch (elementType.as<Wasm::PackedType>()) {
            case Wasm::PackedType::I8:
                m_jit.store8(valueLocation.asGPR(), fieldAddress);
                break;
            case Wasm::PackedType::I16:
                m_jit.store16(valueLocation.asGPR(), fieldAddress);
                break;
            }
        } else {
            ASSERT(elementType.is<Type>());
            switch (value.type()) {
            case TypeKind::I32:
                m_jit.store32(valueLocation.asGPR(), fieldAddress);
                break;
            case TypeKind::I64:
                m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), fieldAddress);
                break;
            case TypeKind::F32:
                m_jit.storeFloat(valueLocation.asFPR(), fieldAddress);
                break;
            case TypeKind::F64:
                m_jit.storeDouble(valueLocation.asFPR(), fieldAddress);
                break;
            case TypeKind::V128:
                m_jit.storeVector(valueLocation.asFPR(), fieldAddress);
                break;
            default:
                RELEASE_ASSERT_NOT_REACHED();
                break;
            }
        }
    } else {
        Location indexLocation = loadIfNecessary(index);
        auto scale = static_cast<MacroAssembler::Scale>(std::bit_width(std::min<size_t>(elementType.elementSize(), sizeof(uint64_t))) - 1);
        auto fieldBaseIndex = MacroAssembler::BaseIndex(payloadGPR, indexLocation.asGPR(), scale);

        Location valueLocation;
        if (value.isConst() && value.isFloat()) {
            ScratchScope<0, 1> scratches(*this);
            valueLocation = Location::fromFPR(scratches.fpr(0));
            emitMoveConst(value, valueLocation);
        } else if (value.isConst() && typeNeedsGPR2(value.type())) {
            ScratchScope<2, 0> scratches(*this);
            valueLocation = Location::fromGPR2(scratches.gpr(1), scratches.gpr(0));
            emitMoveConst(value, valueLocation);
        } else if (value.isConst()) {
            ScratchScope<1, 0> scratches(*this);
            valueLocation = Location::fromGPR(scratches.gpr(0));
            emitMoveConst(value, valueLocation);
        } else
            valueLocation = loadIfNecessary(value);
        ASSERT(valueLocation.isRegister());

        if (elementType.is<PackedType>()) {
            switch (elementType.as<Wasm::PackedType>()) {
            case Wasm::PackedType::I8:
                m_jit.store8(valueLocation.asGPR(), fieldBaseIndex);
                break;
            case Wasm::PackedType::I16:
                m_jit.store16(valueLocation.asGPR(), fieldBaseIndex);
                break;
            }
        } else {
            ASSERT(elementType.is<Type>());
            switch (value.type()) {
            case TypeKind::I32:
                m_jit.store32(valueLocation.asGPR(), fieldBaseIndex);
                break;
            case TypeKind::I64:
                m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), fieldBaseIndex);
                break;
            case TypeKind::F32:
                m_jit.storeFloat(valueLocation.asFPR(), fieldBaseIndex);
                break;
            case TypeKind::F64:
                m_jit.storeDouble(valueLocation.asFPR(), fieldBaseIndex);
                break;
            case TypeKind::V128:
                // BaseIndex has no scale of 16.
                m_jit.lshift32(indexLocation.asGPR(), TrustedImm32(4), wasmScratchGPR);
                m_jit.add32(payloadGPR, wasmScratchGPR);
                m_jit.storeVector(valueLocation.asFPR(), Address(wasmScratchGPR));
                break;
            default:
                RELEASE_ASSERT_NOT_REACHED();
                break;
            }
        }
    }

    consume(index);
    consume(value);
}

[[nodiscard]] PartialResult BBQJIT::addArraySet(TypeSignatureIndex typeIndex, TypedExpression typedArray, ExpressionType index, ExpressionType value)
{
    auto arrayref = typedArray.value();
    if (arrayref.isConst()) {
        ASSERT(arrayref.asI64() == JSValue::encode(jsNull()));

        LOG_INSTRUCTION("ArraySet", typeIndex, arrayref, index, value);
        consume(value);
        emitThrowException(ExceptionType::NullAccess);
        return { };
    }

    Location arrayLocation = loadIfNecessary(arrayref);
    if (typedArray.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullAccess, arrayLocation);

    if (index.isConst()) {
        m_jit.load32(MacroAssembler::Address(arrayLocation.asGPRlo(), JSWebAssemblyArray::offsetOfSize()), wasmScratchGPR);
        recordJumpToThrowException(ExceptionType::OutOfBoundsArraySet,
            m_jit.branch32(MacroAssembler::BelowOrEqual, wasmScratchGPR, TrustedImm32(index.asI32())));
    } else {
        Location indexLocation = loadIfNecessary(index);
        recordJumpToThrowException(ExceptionType::OutOfBoundsArraySet,
            m_jit.branch32(MacroAssembler::AboveOrEqual, indexLocation.asGPR(), MacroAssembler::Address(arrayLocation.asGPRlo(), JSWebAssemblyArray::offsetOfSize())));
    }

    emitArraySetUnchecked(typeIndex, arrayref, index, value);

    if (isRefType(getArrayElementType(typeIndex).unpacked()))
        emitWriteBarrier(arrayLocation.asGPRlo());
    consume(arrayref);

    LOG_INSTRUCTION("ArraySet", typeIndex, arrayref, index, value);
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addArrayLen(TypedExpression typedArray, ExpressionType& result)
{
    auto arrayref = typedArray.value();
    if (arrayref.isConst()) {
        ASSERT(arrayref.asI64() == JSValue::encode(jsNull()));
        emitThrowException(ExceptionType::NullAccess);
        result = Value::fromI32(0);
        LOG_INSTRUCTION("ArrayLen", arrayref, RESULT(result), "Exception");
        return { };
    }

    Location arrayLocation = loadIfNecessary(arrayref);
    consume(arrayref);
    if (typedArray.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullAccess, arrayLocation);

    result = topValue(TypeKind::I32);
    Location resultLocation = allocateWithHint(result, arrayLocation);
    m_jit.load32(MacroAssembler::Address(arrayLocation.asGPRlo(), JSWebAssemblyArray::offsetOfSize()), resultLocation.asGPR());

    LOG_INSTRUCTION("ArrayLen", arrayref, RESULT(result));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addArrayFill(TypeSignatureIndex typeIndex, TypedExpression typedArray, ExpressionType offset, ExpressionType value, ExpressionType size)
{
    auto arrayref = typedArray.value();
    if (arrayref.isConst()) {
        ASSERT(arrayref.asI64() == JSValue::encode(jsNull()));

        LOG_INSTRUCTION("ArrayFill", typeIndex, arrayref, offset, value, size);

        consume(offset);
        consume(value);
        consume(size);
        emitThrowException(ExceptionType::NullArrayFill);
        return { };
    }

    if (typedArray.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullArrayFill, loadIfNecessary(arrayref));

    Value shouldThrow = topValue(TypeKind::I32);
    if (value.type() == TypeKind::V128) {
        auto [lane0, lane1] = marshallVectorToI64s(value);
        Vector<Value, 8> arguments = {
            instanceValue(),
            arrayref,
            offset,
            lane0,
            lane1,
            size
        };
        emitCCall(&operationWasmArrayFillVector, arguments, shouldThrow);
    } else {
        value = marshallToI64(value);
        Vector<Value, 8> arguments = {
            instanceValue(),
            arrayref,
            offset,
            value,
            size
        };
        emitCCall(&operationWasmArrayFill, arguments, shouldThrow);
    }
    Location shouldThrowLocation = loadIfNecessary(shouldThrow);

    LOG_INSTRUCTION("ArrayFill", typeIndex, arrayref, offset, value, size);

    recordJumpToThrowException(ExceptionType::OutOfBoundsArrayFill, m_jit.branchTest32(ResultCondition::Zero, shouldThrowLocation.asGPR()));

    consume(shouldThrow);

    return { };
}

bool BBQJIT::emitStructSet(GPRReg structGPR, const RTT& structType, uint32_t fieldIndex, Value value)
{
    unsigned fieldOffset = JSWebAssemblyStruct::offsetOfData() + structType.offsetOfFieldInPayload(fieldIndex);
    RELEASE_ASSERT((std::numeric_limits<int32_t>::max() & fieldOffset) == fieldOffset);

    StorageType storageType = structType.field(fieldIndex).type;
    TypeKind kind = toValueKind(storageType.unpacked().kind);
    if (value.isConst()) {
        switch (kind) {
        case TypeKind::I32:
            if (structType.field(fieldIndex).type.is<PackedType>()) {
                ScratchScope<1, 0> scratches(*this);
                // If it's a packed type, we materialize the constant to ensure constant blinding.
                emitMoveConst(Value::fromI32(value.asI32()), Location::fromGPR(scratches.gpr(0)));
                switch (storageType.as<PackedType>()) {
                case PackedType::I8:
                    m_jit.store8(scratches.gpr(0), MacroAssembler::Address(structGPR, fieldOffset));
                    break;
                case PackedType::I16:
                    m_jit.store16(scratches.gpr(0), MacroAssembler::Address(structGPR, fieldOffset));
                    break;
                }
                break;
            }
            m_jit.store32(MacroAssembler::Imm32(value.asI32()), MacroAssembler::Address(structGPR, fieldOffset));
            break;
        case TypeKind::F32:
            m_jit.store32(MacroAssembler::Imm32(value.asI32()), MacroAssembler::Address(structGPR, fieldOffset));
            break;
        case TypeKind::I64:
        case TypeKind::F64:
            m_jit.storePair32(TrustedImm32(value.asI64lo()), TrustedImm32(value.asI64hi()), MacroAssembler::Address(structGPR, fieldOffset));
            break;
        case TypeKind::V128:
            ASSERT(!value.asI64()); // There are no constant v128s, but this is how addStructNewDefault asks for its zeros.
            m_jit.moveZeroToVector(wasmScratchFPR);
            m_jit.storeVector(wasmScratchFPR, MacroAssembler::Address(structGPR, fieldOffset));
            break;
        default:
            RELEASE_ASSERT_NOT_REACHED();
            break;
        }

        ASSERT_IMPLIES(isRefType(storageType.unpacked()), !JSValue::decode(value.asI32()).isCell());
        return false;
    }

    Location valueLocation = loadIfNecessary(value);
    switch (kind) {
    case TypeKind::I32:
        if (structType.field(fieldIndex).type.is<PackedType>()) {
            switch (structType.field(fieldIndex).type.as<PackedType>()) {
            case PackedType::I8:
                m_jit.store8(valueLocation.asGPR(), MacroAssembler::Address(structGPR, fieldOffset));
                break;
            case PackedType::I16:
                m_jit.store16(valueLocation.asGPR(), MacroAssembler::Address(structGPR, fieldOffset));
                break;
            }
            break;
        }
        m_jit.store32(valueLocation.asGPR(), MacroAssembler::Address(structGPR, fieldOffset));
        break;
    case TypeKind::I64:
        m_jit.storePair32(valueLocation.asGPRlo(), valueLocation.asGPRhi(), MacroAssembler::Address(structGPR, fieldOffset));
        break;
    case TypeKind::F32:
        m_jit.storeFloat(valueLocation.asFPR(), MacroAssembler::Address(structGPR, fieldOffset));
        break;
    case TypeKind::F64:
        m_jit.storeDouble(valueLocation.asFPR(), MacroAssembler::Address(structGPR, fieldOffset));
        break;
    case TypeKind::V128:
        m_jit.storeVector(valueLocation.asFPR(), MacroAssembler::Address(structGPR, fieldOffset));
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
        break;
    }
    consume(value);
    return isRefType(storageType.unpacked());
}

[[nodiscard]] PartialResult BBQJIT::addStructNewDefault(TypeSignatureIndex typeIndex, ExpressionType& result)
{

    Vector<Value, 8> arguments = {
        instanceValue(),
        Value::fromI32(typeIndex.rawIndex()),
    };
    result = topValue(TypeKind::I64);
    emitCCall(operationWasmStructNewEmpty, arguments, result);

    const RTT& structType = m_info.rtt(typeIndex);
    Location structLocation = loadIfNecessary(result);
    emitThrowOnNullReference(ExceptionType::BadStructNew, structLocation);
    bool needsWriteBarrier = false;
    for (StructFieldCount i = 0; i < structType.fieldCount(); ++i) {
        if (Wasm::isRefType(structType.field(i).type))
            needsWriteBarrier |= emitStructSet(structLocation.asGPRlo(), structType, i, Value::fromRef(TypeKind::RefNull, JSValue::encode(jsNull())));
        else
            needsWriteBarrier |= emitStructSet(structLocation.asGPRlo(), structType, i, Value::fromI64(0));
    }

    // No write barrier needed here as all fields are set to constants.
    ASSERT_UNUSED(needsWriteBarrier, !needsWriteBarrier);

    LOG_INSTRUCTION("StructNewDefault", typeIndex, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addStructNew(TypeSignatureIndex typeIndex, ArgumentList& args, Value& result)
{
    Vector<Value, 8> arguments = {
        instanceValue(),
        Value::fromI32(typeIndex.rawIndex()),
    };
    // Note: using topValue here would be wrong because args[0] would be clobbered by the result.
    Value allocationResult = Value::fromTemp(TypeKind::Structref, currentControlData().enclosedHeight() + currentControlData().implicitSlots() + m_parser->expressionStack().size() + args.size());
    emitCCall(operationWasmStructNewEmpty, arguments, allocationResult);

    const RTT& structType = m_info.rtt(typeIndex);
    Location structLocation = loadIfNecessary(allocationResult);
    emitThrowOnNullReference(ExceptionType::BadStructNew, structLocation);
    bool needsWriteBarrier = false;
    for (uint32_t i = 0; i < args.size(); ++i)
        needsWriteBarrier |= emitStructSet(structLocation.asGPRlo(), structType, i, args[i]);

    if (needsWriteBarrier)
        emitWriteBarrier(structLocation.asGPRlo());

    result = topValue(TypeKind::Structref);
    Location resultLocation;
    // If args.isEmpty() then allocationResult.asTemp() == result.asTemp() so we will consume our result.
    if (args.size()) {
        consume(allocationResult);
        resultLocation = allocate(result);
        emitMove(allocationResult.type(), structLocation, resultLocation);
    } else {
        RELEASE_ASSERT(result.asTemp() == allocationResult.asTemp());
        resultLocation = structLocation;
    }

    LOG_INSTRUCTION("StructNew", typeIndex, args, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addStructGet(ExtGCOpType structGetKind, TypedExpression typedStruct, const RTT& structType, uint32_t fieldIndex, Value& result)
{
    auto structValue = typedStruct.value();
    TypeKind resultKind = structType.field(fieldIndex).type.unpacked().kind;
    if (structValue.isConst()) {
        // This is the only constant struct currently possible.
        ASSERT(JSValue::decode(structValue.asRef()).isNull());
        emitThrowException(ExceptionType::NullAccess);
        result = topValue(resultKind);
        LOG_INSTRUCTION("StructGet", structValue, fieldIndex, "Exception");
        return { };
    }

    Location structLocation = loadIfNecessary(structValue);
    if (typedStruct.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullAccess, structLocation);

    unsigned fieldOffset = JSWebAssemblyStruct::offsetOfData() + structType.offsetOfFieldInPayload(fieldIndex);
    RELEASE_ASSERT((std::numeric_limits<int32_t>::max() & fieldOffset) == fieldOffset);

    consume(structValue);
    result = topValue(resultKind);
    Location resultLocation = allocate(result);

    switch (result.type()) {
    case TypeKind::I32:
        if (structType.field(fieldIndex).type.is<PackedType>()) {
            switch (structType.field(fieldIndex).type.as<PackedType>()) {
            case PackedType::I8:
                m_jit.load8(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asGPR());
                break;
            case PackedType::I16:
                m_jit.load16(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asGPR());
                break;
            }
            switch (structGetKind) {
            case ExtGCOpType::StructGetU:
                LOG_INSTRUCTION("StructGetU", structValue, fieldIndex, RESULT(result));
                return { };
            case ExtGCOpType::StructGetS: {
                uint8_t bitShift = (sizeof(uint32_t) - structType.field(fieldIndex).type.elementSize()) * 8;
                m_jit.lshift32(TrustedImm32(bitShift), resultLocation.asGPR());
                m_jit.rshift32(TrustedImm32(bitShift), resultLocation.asGPR());
                LOG_INSTRUCTION("StructGetS", structValue, fieldIndex, RESULT(result));
                return { };
            }
            default:
                RELEASE_ASSERT_NOT_REACHED();
                return { };
            }
        }
        m_jit.load32(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asGPR());
        break;
    case TypeKind::I64:
        m_jit.loadPair32(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asGPRlo(), resultLocation.asGPRhi());
        break;
    case TypeKind::F32:
        m_jit.loadFloat(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asFPR());
        break;
    case TypeKind::F64:
        m_jit.loadDouble(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asFPR());
        break;
    case TypeKind::V128:
        m_jit.loadVector(MacroAssembler::Address(structLocation.asGPRlo(), fieldOffset), resultLocation.asFPR());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
        break;
    }

    LOG_INSTRUCTION("StructGet", structValue, fieldIndex, RESULT(result));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addStructSet(TypedExpression typedStruct, const RTT& structRTT, uint32_t fieldIndex, Value value)
{
    auto structValue = typedStruct.value();
    if (structValue.isConst()) {
        // This is the only constant struct currently possible.
        ASSERT(JSValue::decode(structValue.asRef()).isNull());

        LOG_INSTRUCTION("StructSet", structValue, fieldIndex, value, "Exception");
        consume(value);
        emitThrowException(ExceptionType::NullAccess);
        return { };
    }

    Location structLocation = loadIfNecessary(structValue);
    if (typedStruct.type().isNullable())
        emitThrowOnNullReference(ExceptionType::NullAccess, structLocation);

    bool needsWriteBarrier = emitStructSet(structLocation.asGPRlo(), structRTT, fieldIndex, value);
    if (needsWriteBarrier)
        emitWriteBarrier(structLocation.asGPRlo());

    LOG_INSTRUCTION("StructSet", structValue, fieldIndex, value);

    consume(structValue);

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addRefCast(TypedExpression reference, bool allowNull, int32_t heapType, ExpressionType& result)
{
    Vector<Value, 8> arguments = {
        instanceValue(),
        Value(reference),
        Value::fromI32(allowNull),
        Value::fromI32(heapType),
    };
    result = topValue(TypeKind::Ref);
    emitCCall(operationWasmRefCast, arguments, result);
    Location resultLocation = loadIfNecessary(result);

    recordJumpToThrowException(ExceptionType::CastFailure,
        m_jit.branch32(MacroAssembler::Equal, resultLocation.asGPRhi(), TrustedImm32(JSValue::EmptyValueTag)));

    LOG_INSTRUCTION("RefCast", reference, allowNull, heapType, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addRefTest(TypedExpression reference, bool allowNull, int32_t heapType, bool shouldNegate, ExpressionType& result)
{
    Vector<Value, 8> arguments = {
        instanceValue(),
        Value(reference),
        Value::fromI32(allowNull),
        Value::fromI32(heapType),
        Value::fromI32(shouldNegate),
    };
    result = topValue(TypeKind::I32);
    emitCCall(operationWasmRefTest, arguments, result);

    LOG_INSTRUCTION("RefTest", reference, allowNull, heapType, shouldNegate, RESULT(result));

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI64Add(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64Add", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() + rhs.asI64())),
        BLOCK(
            m_jit.add64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            m_jit.add64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Sub(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64Sub", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() - rhs.asI64())),
        BLOCK(
            m_jit.sub64(
                lhsLocation.asGPRhi(), lhsLocation.asGPRlo(),
                rhsLocation.asGPRhi(), rhsLocation.asGPRlo(),
                resultLocation.asGPRhi(), resultLocation.asGPRlo()
            );
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            m_jit.sub64(
                lhsLocation.asGPRhi(), lhsLocation.asGPRlo(),
                rhsLocation.asGPRhi(), rhsLocation.asGPRlo(),
                resultLocation.asGPRhi(), resultLocation.asGPRlo()
            );
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Mul(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64Mul", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() * rhs.asI64())),
        BLOCK(
            m_jit.mul64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            m_jit.mul64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        )
    );
}

// Wide Arithmetic
// Options::useWasmWideArithmetic() is always false on 32-bit.

[[nodiscard]] PartialResult BBQJIT::addI64Add128(Value, Value, Value, Value, Value&, Value&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI64Sub128(Value, Value, Value, Value, Value&, Value&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI64MulWideU(Value, Value, Value&, Value&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addI64MulWideS(Value, Value, Value&, Value&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

void BBQJIT::emitThrowOnNullReference(ExceptionType type, Location ref)
{
    recordJumpToThrowException(type, m_jit.branch32(MacroAssembler::Equal, ref.asGPRhi(), TrustedImm32(JSValue::NullTag)));
}

[[nodiscard]] PartialResult BBQJIT::addI64And(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64And", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() & rhs.asI64())),
        BLOCK(
            m_jit.and64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        ),
        BLOCK(
            emitMoveRegister(TypeKind::I64, ImmHelpers::regLocation(lhsLocation, rhsLocation), resultLocation);
            m_jit.and32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() >> 32)), resultLocation.asGPRhi());
            m_jit.and32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() & 0xffffffff)), resultLocation.asGPRlo());
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Xor(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64Xor", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() ^ rhs.asI64())),
        BLOCK(
            m_jit.xor64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        ),
        BLOCK(
            emitMoveRegister(TypeKind::I64, ImmHelpers::regLocation(lhsLocation, rhsLocation), resultLocation);
            m_jit.xor32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() >> 32)), resultLocation.asGPRhi());
            m_jit.xor32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() & 0xffffffff)), resultLocation.asGPRlo());
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Or(Value lhs, Value rhs, Value& result)
{
    EMIT_BINARY(
        "I64Or", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() | rhs.asI64())),
        BLOCK(
            m_jit.or64(lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        ),
        BLOCK(
            emitMoveRegister(TypeKind::I64, ImmHelpers::regLocation(lhsLocation, rhsLocation), resultLocation);
            m_jit.or32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() >> 32)), resultLocation.asGPRhi());
            m_jit.or32(TrustedImm32(static_cast<int32_t>(ImmHelpers::imm(lhs, rhs).asI64() & 0xffffffff)), resultLocation.asGPRlo());
        )
    );
}

// The shifts need two registers more. With two operands in registers, and a result that shares none of them, all registers are
// taken; but then no constant is in the scratch registers.
template<typename Functor>
void BBQJIT::withScratchesForShiftI64(Location lhsLocation, Location rhsLocation, Location resultLocation, const Functor& functor)
{
    auto isInScratches = [](Location location) { return location.asGPRlo() == wasmScratchGPR || location.asGPRlo() == wasmScratchGPR2; };
    if (isInScratches(lhsLocation) || isInScratches(rhsLocation)) {
        ScratchScope<2, 0> scratches(*this, lhsLocation, rhsLocation, resultLocation);
        functor(scratches.gpr(0), scratches.gpr(1));
        return;
    }
    functor(wasmScratchGPR, wasmScratchGPR2);
}

[[nodiscard]] PartialResult BBQJIT::addI64Shl(Value lhs, Value rhs, Value& result)
{
    auto emitI64Shl = [&](Location lhsLocation, Location rhsLocation, Location resultLocation) {
        withScratchesForShiftI64(lhsLocation, rhsLocation, resultLocation, [&](GPRReg shift, GPRReg tmp) {
            auto resultLo = resultLocation.asGPRlo();
            auto resultHi = resultLocation.asGPRhi();

            m_jit.and32(TrustedImm32(63), rhsLocation.asGPRlo(), shift);

            if (resultHi == lhsLocation.asGPRlo()) {
                // The high half is written first, and the low half still needed then.
                emitMoveRegister(TypeKind::I64, lhsLocation, resultLocation);
                lhsLocation = resultLocation;
            }
            auto lhsLo = lhsLocation.asGPRlo();
            auto lhsHi = lhsLocation.asGPRhi();

            m_jit.sub32(shift, TrustedImm32(32), tmp);
            m_jit.lshiftUnchecked(lhsHi, shift, resultHi);
            m_jit.lshiftUnchecked(lhsLo, tmp, tmp);
            m_jit.or32(resultHi, tmp, resultHi);

            m_jit.sub32(TrustedImm32(32), shift, tmp);
            m_jit.urshiftUnchecked(lhsLo, tmp, tmp);
            m_jit.or32(resultHi, tmp, resultHi);
            m_jit.lshiftUnchecked(lhsLo, shift, resultLo);
        });
    };

    EMIT_BINARY(
        "I64Shl", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() << (rhs.asI64() & 63))),
        BLOCK(
            emitI64Shl(lhsLocation, rhsLocation, resultLocation);
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            emitI64Shl(lhsLocation, rhsLocation, resultLocation);
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64ShrS(Value lhs, Value rhs, Value& result)
{
    auto emitI64ShrS = [&](Location lhsLocation, Location rhsLocation, Location resultLocation) {
        withScratchesForShiftI64(lhsLocation, rhsLocation, resultLocation, [&](GPRReg shift, GPRReg tmp) {
            auto resultLo = resultLocation.asGPRlo();
            auto resultHi = resultLocation.asGPRhi();

            m_jit.and32(TrustedImm32(63), rhsLocation.asGPRlo(), shift);

            if (resultLo == lhsLocation.asGPRhi()) {
                // The low half is written first, and the high half still needed then.
                emitMoveRegister(TypeKind::I64, lhsLocation, resultLocation);
                lhsLocation = resultLocation;
            }
            auto lhsLo = lhsLocation.asGPRlo();
            auto lhsHi = lhsLocation.asGPRhi();

            m_jit.urshiftUnchecked(lhsLo, shift, resultLo);

            m_jit.sub32(TrustedImm32(32), shift, tmp);
            m_jit.lshiftUnchecked(lhsHi, tmp, tmp);
            m_jit.or32(tmp, resultLo);

            m_jit.sub32(shift, TrustedImm32(32), tmp);
            m_jit.rshiftUnchecked(lhsHi, tmp, tmp);
            m_jit.or32(resultLo, tmp, tmp);
            m_jit.moveConditionally32(RelationalCondition::AboveOrEqual, shift, TrustedImm32(32), tmp, resultLo, resultLo);

            m_jit.rshiftUnchecked(lhsHi, shift, resultHi);
        });
    };

    EMIT_BINARY(
        "I64ShrS", TypeKind::I64,
        BLOCK(Value::fromI64(lhs.asI64() >> (rhs.asI64() & 63))),
        BLOCK(
            emitI64ShrS(lhsLocation, rhsLocation, resultLocation);
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            emitI64ShrS(lhsLocation, rhsLocation, resultLocation);
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64ShrU(Value lhs, Value rhs, Value& result)
{
    auto emitI64ShrU = [&](Location lhsLocation, Location rhsLocation, Location resultLocation) {
        withScratchesForShiftI64(lhsLocation, rhsLocation, resultLocation, [&](GPRReg shift, GPRReg tmp) {
            auto resultLo = resultLocation.asGPRlo();
            auto resultHi = resultLocation.asGPRhi();

            m_jit.and32(TrustedImm32(63), rhsLocation.asGPRlo(), shift);

            if (resultLo == lhsLocation.asGPRhi()) {
                // The low half is written first, and the high half still needed then.
                emitMoveRegister(TypeKind::I64, lhsLocation, resultLocation);
                lhsLocation = resultLocation;
            }
            auto lhsLo = lhsLocation.asGPRlo();
            auto lhsHi = lhsLocation.asGPRhi();

            m_jit.urshiftUnchecked(lhsLo, shift, resultLo);

            m_jit.sub32(TrustedImm32(32), shift, tmp);
            m_jit.lshiftUnchecked(lhsHi, tmp, tmp);
            m_jit.or32(tmp, resultLo);

            m_jit.sub32(shift, TrustedImm32(32), tmp);
            m_jit.urshiftUnchecked(lhsHi, tmp, tmp);
            m_jit.or32(tmp, resultLo);

            m_jit.urshiftUnchecked(lhsHi, shift, resultHi);
        });
    };

    EMIT_BINARY(
        "I64ShrU", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<int64_t>(static_cast<uint64_t>(lhs.asI64()) >> (rhs.asI64() & 63)))),
        BLOCK(
            emitI64ShrU(lhsLocation, rhsLocation, resultLocation);
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            emitI64ShrU(lhsLocation, rhsLocation, resultLocation);
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Rotl(Value lhs, Value rhs, Value& result)
{
    PREPARE_FOR_SHIFT;
    EMIT_BINARY(
        "I64Rotl", TypeKind::I64,
        BLOCK(Value::fromI64(B3::rotateLeft(lhs.asI64(), rhs.asI64()))),
        BLOCK(
            rotI64Helper(RotI64HelperOp::Left, lhsLocation, rhsLocation, resultLocation);
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            rotI64Helper(RotI64HelperOp::Left, lhsLocation, rhsLocation, resultLocation);
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Rotr(Value lhs, Value rhs, Value& result)
{
    PREPARE_FOR_SHIFT;
    EMIT_BINARY(
        "I64Rotr", TypeKind::I64,
        BLOCK(Value::fromI64(B3::rotateRight(lhs.asI64(), rhs.asI64()))),
        BLOCK(
            rotI64Helper(RotI64HelperOp::Right, lhsLocation, rhsLocation, resultLocation);
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            rotI64Helper(RotI64HelperOp::Right, lhsLocation, rhsLocation, resultLocation);
        )
    );
}

void BBQJIT::rotI64Helper(RotI64HelperOp op, Location lhsLocation, Location rhsLocation, Location resultLocation)
{
    withScratchesForShiftI64(lhsLocation, rhsLocation, resultLocation, [&](GPRReg shift, GPRReg tmp) {
        auto resultLo = resultLocation.asGPRlo();
        auto resultHi = resultLocation.asGPRhi();

        // A rotation to the right is one to the left by what is missing to 64. The result can share the registers of rhs, which can
        // be a local's: take the count out of them first, and don't write to them.
        if (op == RotI64HelperOp::Right) {
            m_jit.move(rhsLocation.asGPRlo(), shift);
            m_jit.neg32(shift);
            m_jit.and32(TrustedImm32(63), shift, shift);
        } else
            m_jit.and32(TrustedImm32(63), rhsLocation.asGPRlo(), shift);
        emitMoveRegister(TypeKind::I64, lhsLocation, resultLocation);

        auto below32 = m_jit.branch32(RelationalCondition::LessThan, shift, TrustedImm32(32));
        m_jit.swap(resultHi, resultLo);
        below32.link(&m_jit);

        // Rotate each half by itself. What came out at the top of one then belongs at the bottom of the other.
        m_jit.and32(TrustedImm32(31), shift, shift);
        m_jit.move(TrustedImm32(1), tmp);
        m_jit.lshiftUnchecked(tmp, shift, tmp);
        m_jit.sub32(TrustedImm32(1), tmp);
        m_jit.neg32(shift);
        m_jit.rotateRight32(resultHi, shift, resultHi);
        m_jit.rotateRight32(resultLo, shift, resultLo);
        m_jit.xor32(resultHi, resultLo, shift);
        m_jit.and32(tmp, shift);
        m_jit.xor32(shift, resultHi);
        m_jit.xor32(shift, resultLo);
    });
}

[[nodiscard]] PartialResult BBQJIT::addI64Clz(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Clz", TypeKind::I64,
        BLOCK(Value::fromI64(WTF::clz(operand.asI64()))),
        BLOCK(
            m_jit.countLeadingZeros64(operandLocation.asGPRhi(), operandLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        )
    );
}

[[nodiscard]] PartialResult BBQJIT::addI64Ctz(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Ctz", TypeKind::I64,
        BLOCK(Value::fromI64(WTF::ctz(operand.asI64()))),
        BLOCK(
            m_jit.countTrailingZeros64(operandLocation.asGPRhi(), operandLocation.asGPRlo(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        )
    );
}

PartialResult BBQJIT::emitCompareI64(const char* opcode, Value& lhs, Value& rhs, Value& result, RelationalCondition condition, bool (*comparator)(int64_t lhs, int64_t rhs))
{
    EMIT_BINARY(
        opcode, TypeKind::I32,
        BLOCK(Value::fromI32(static_cast<int32_t>(comparator(lhs.asI64(), rhs.asI64())))),
        BLOCK(
            m_jit.compare64(condition, lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPR());
        ),
        BLOCK(
            ImmHelpers::immLocation(lhsLocation, rhsLocation) = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
            emitMoveConst(ImmHelpers::imm(lhs, rhs), Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2));
            m_jit.compare64(condition, lhsLocation.asGPRhi(), lhsLocation.asGPRlo(), rhsLocation.asGPRhi(), rhsLocation.asGPRlo(), resultLocation.asGPR());
        )
    )
}

PartialResult BBQJIT::addI32WrapI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "I32WrapI64", TypeKind::I32,
        BLOCK(Value::fromI32(static_cast<int32_t>(operand.asI64()))),
        BLOCK(
            m_jit.move(operandLocation.asGPRlo(), resultLocation.asGPR());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64Extend8S(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Extend8S", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<int64_t>(static_cast<int8_t>(operand.asI64())))),
        BLOCK(
            GPRReg operandReg = operandLocation.isGPR() ? operandLocation.asGPR() : operandLocation.asGPRlo();
            m_jit.signExtend8To32(operandReg, resultLocation.asGPRlo());
            m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64Extend16S(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Extend16S", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<int64_t>(static_cast<int16_t>(operand.asI64())))),
        BLOCK(
            GPRReg operandReg = operandLocation.isGPR() ? operandLocation.asGPR() : operandLocation.asGPRlo();
            m_jit.signExtend16To32(operandReg, resultLocation.asGPRlo());
            m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64Extend32S(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Extend32S", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<int64_t>(static_cast<int32_t>(operand.asI64())))),
        BLOCK(
            GPRReg operandReg = operandLocation.isGPR() ? operandLocation.asGPR() : operandLocation.asGPRlo();
            m_jit.move(operandReg, resultLocation.asGPRlo());
            m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64ExtendSI32(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64ExtendSI32", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<int64_t>(operand.asI32()))),
        BLOCK(
            GPRReg operandReg = operandLocation.isGPR() ? operandLocation.asGPR() : operandLocation.asGPRlo();
            m_jit.move(operandReg, resultLocation.asGPRlo());
            m_jit.rshift32(resultLocation.asGPRlo(), TrustedImm32(31), resultLocation.asGPRhi());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64ExtendUI32(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64ExtendUI32", TypeKind::I64,
        BLOCK(Value::fromI64(static_cast<uint64_t>(static_cast<uint32_t>(operand.asI32())))),
        BLOCK(
            GPRReg operandReg = operandLocation.isGPR() ? operandLocation.asGPR() : operandLocation.asGPRlo();
            m_jit.move(operandReg, resultLocation.asGPRlo());
            m_jit.xor32(resultLocation.asGPRhi(), resultLocation.asGPRhi());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64Eqz(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64Eqz", TypeKind::I32,
        BLOCK(Value::fromI32(!operand.asI64())),
        BLOCK(
            m_jit.or32(operandLocation.asGPRhi(), operandLocation.asGPRlo(), resultLocation.asGPR());
            m_jit.test32(ResultCondition::Zero, resultLocation.asGPR(), resultLocation.asGPR(), resultLocation.asGPR());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addI64ReinterpretF64(Value operand, Value& result)
{
    EMIT_UNARY(
        "I64ReinterpretF64", TypeKind::I64,
        BLOCK(Value::fromI64(std::bit_cast<int64_t>(operand.asF64()))),
        BLOCK(
            m_jit.moveDoubleTo64(operandLocation.asFPR(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64ReinterpretI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64ReinterpretI64", TypeKind::F64,
        BLOCK(Value::fromF64(std::bit_cast<double>(operand.asI64()))),
        BLOCK(
            m_jit.moveIntsToDouble(operandLocation.asGPRlo(), operandLocation.asGPRhi(), resultLocation.asFPR());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32ConvertUI32(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32ConvertUI32", TypeKind::F32,
        BLOCK(Value::fromF32(static_cast<uint32_t>(operand.asI32()))),
        BLOCK(
            m_jit.convertUInt32ToFloat(operandLocation.asGPR(), resultLocation.asFPR());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32ConvertSI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32ConvertSI64", TypeKind::F32,
        BLOCK(Value::fromF32(operand.asI64())),
        BLOCK(
            auto arg = Value::pinned(TypeKind::I64, operandLocation);
            consume(result);
            emitCCall(Math::f32_convert_s_i64, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32ConvertUI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32ConvertUI64", TypeKind::F32,
        BLOCK(Value::fromF32(static_cast<uint64_t>(operand.asI64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::I64, operandLocation);
            consume(result);
            emitCCall(Math::f32_convert_u_i64, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64ConvertUI32(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64ConvertUI32", TypeKind::F64,
        BLOCK(Value::fromF64(static_cast<uint32_t>(operand.asI32()))),
        BLOCK(
            m_jit.convertUInt32ToDouble(operandLocation.asGPR(), resultLocation.asFPR());
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64ConvertSI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64ConvertSI64", TypeKind::F64,
        BLOCK(Value::fromF64(operand.asI64())),
        BLOCK(
            auto arg = Value::pinned(TypeKind::I64, operandLocation);
            consume(result);
            emitCCall(Math::f64_convert_s_i64, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64ConvertUI64(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64ConvertUI64", TypeKind::F64,
        BLOCK(Value::fromF64(static_cast<uint64_t>(operand.asI64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::I64, operandLocation);
            consume(result);
            emitCCall(Math::f64_convert_u_i64, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32Floor(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32Floor", TypeKind::F32,
        BLOCK(Value::fromF32(Math::floorFloat(operand.asF32()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F32, operandLocation);
            consume(result);
            emitCCall(Math::floorFloat, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64Floor(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64Floor", TypeKind::F64,
        BLOCK(Value::fromF64(Math::floorDouble(operand.asF64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F64, operandLocation);
            consume(result);
            emitCCall(Math::floorDouble, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32Ceil(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32Ceil", TypeKind::F32,
        BLOCK(Value::fromF32(Math::ceilFloat(operand.asF32()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F32, operandLocation);
            consume(result);
            emitCCall(Math::ceilFloat, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64Ceil(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64Ceil", TypeKind::F64,
        BLOCK(Value::fromF64(Math::ceilDouble(operand.asF64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F64, operandLocation);
            consume(result);
            emitCCall(Math::ceilDouble, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32Nearest(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32Nearest", TypeKind::F32,
        BLOCK(Value::fromF32(roundevenf(operand.asF32()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F32, operandLocation);
            consume(result);
            emitCCall(Math::f32_nearest, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64Nearest(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64Nearest", TypeKind::F64,
        BLOCK(Value::fromF64(roundeven(operand.asF64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F64, operandLocation);
            consume(result);
            emitCCall(Math::f64_nearest, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF32Trunc(Value operand, Value& result)
{
    EMIT_UNARY(
        "F32Trunc", TypeKind::F32,
        BLOCK(Value::fromF32(Math::truncFloat(operand.asF32()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F32, operandLocation);
            consume(result);
            emitCCall(Math::truncFloat, Vector<Value, 8> { arg }, result);
        )
    )
}

[[nodiscard]] PartialResult BBQJIT::addF64Trunc(Value operand, Value& result)
{
    EMIT_UNARY(
        "F64Trunc", TypeKind::F64,
        BLOCK(Value::fromF64(Math::truncDouble(operand.asF64()))),
        BLOCK(
            auto arg = Value::pinned(TypeKind::F64, operandLocation);
            consume(result);
            emitCCall(Math::truncDouble, Vector<Value, 8> { arg }, result);
        )
    )
}

// References

[[nodiscard]] PartialResult BBQJIT::addRefIsNull(Value operand, Value& result)
{
    EMIT_UNARY(
        "RefIsNull", TypeKind::I32,
        BLOCK(Value::fromI32(operand.asRef() == JSValue::encode(jsNull()))),
        BLOCK(
            m_jit.compare32(RelationalCondition::Equal, operandLocation.asGPRhi(), TrustedImm32(JSValue::NullTag), resultLocation.asGPR());
        )
    );
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addRefAsNonNull(Value value, Value& result)
{
    Location valueLocation;
    if (value.isConst()) {
        valueLocation = Location::fromGPR2(wasmScratchGPR, wasmScratchGPR2);
        emitMoveConst(value, valueLocation);
    } else
        valueLocation = loadIfNecessary(value);
    ASSERT(valueLocation.isGPR2());
    consume(value);

    result = topValue(TypeKind::Ref);
    Location resultLocation = allocate(result);
    recordJumpToThrowException(ExceptionType::NullRefAsNonNull, m_jit.branch32(RelationalCondition::Equal, valueLocation.asGPRhi(), TrustedImm32(JSValue::NullTag)));
    emitMove(TypeKind::Ref, valueLocation, resultLocation);

    return { };
}

void BBQJIT::emitCatchPrologue()
{
    m_jit.subPtr(GPRInfo::callFrameRegister, TrustedImm32(m_frameSize), MacroAssembler::stackPointerRegister);

    static_assert(noOverlap(GPRInfo::nonPreservedNonArgumentGPR0, GPRInfo::returnValueGPR, GPRInfo::returnValueGPR2));
}

void BBQJIT::emitCatchAllImpl(ControlData& dataCatch)
{
    m_catchEntrypoints.append(m_jit.label());
    emitCatchPrologue();
    bind(this->exception(dataCatch), Location::fromGPR2(GPRInfo::returnValueGPR2, GPRInfo::returnValueGPR));
    Stack emptyStack { };
    dataCatch.startBlock(*this, emptyStack);
}

void BBQJIT::emitCatchImpl(ControlData& dataCatch, const RTT& exceptionSignature, ResultList& results)
{
    m_catchEntrypoints.append(m_jit.label());
    emitCatchPrologue();
    bind(this->exception(dataCatch), Location::fromGPR2(GPRInfo::returnValueGPR2, GPRInfo::returnValueGPR));
    Stack emptyStack { };
    dataCatch.startBlock(*this, emptyStack);

    if (exceptionSignature.argumentCount()) {
        ScratchScope<1, 0> scratches(*this);
        GPRReg bufferGPR = scratches.gpr(0);
        m_jit.loadPtr(Address(GPRInfo::returnValueGPR, JSWebAssemblyException::offsetOfPayload() + JSWebAssemblyException::Payload::offsetOfStorage()), bufferGPR);
        unsigned offset = 0;
        for (unsigned i = 0; i < exceptionSignature.argumentCount(); ++i) {
            Type type = exceptionSignature.argumentType(i);
            Value result = Value::fromTemp(type.kind, dataCatch.enclosedHeight() + dataCatch.implicitSlots() + i);
            Location slot = canonicalSlot(result);
            switch (type.kind) {
            case TypeKind::I32:
                m_jit.load32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchGPR);
                m_jit.store32(wasmScratchGPR, slot.asAddress());
                break;
            case TypeKind::I31ref:
            case TypeKind::I64:
            case TypeKind::Ref:
            case TypeKind::RefNull:
            case TypeKind::Arrayref:
            case TypeKind::Structref:
            case TypeKind::Funcref:
            case TypeKind::Exnref:
            case TypeKind::Externref:
            case TypeKind::Eqref:
            case TypeKind::Anyref:
            case TypeKind::Noexnref:
            case TypeKind::Noneref:
            case TypeKind::Nofuncref:
            case TypeKind::Noexternref:
            case TypeKind::Rec:
            case TypeKind::Sub:
            case TypeKind::Subfinal:
            case TypeKind::Array:
            case TypeKind::Struct:
            case TypeKind::Func: {
                m_jit.loadPair32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchGPR, wasmScratchGPR2);
                m_jit.storePair32(wasmScratchGPR, wasmScratchGPR2, slot.asAddress());
                break;
            }
            case TypeKind::F32:
                m_jit.loadFloat(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                m_jit.storeFloat(wasmScratchFPR, slot.asAddress());
                break;
            case TypeKind::F64:
                m_jit.loadDouble(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                m_jit.storeDouble(wasmScratchFPR, slot.asAddress());
                break;
            case TypeKind::V128:
                m_jit.loadVector(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                m_jit.storeVector(wasmScratchFPR, slot.asAddress());
                break;
            case TypeKind::Void:
                RELEASE_ASSERT_NOT_REACHED();
                break;
            }
            bind(result, slot);
            results.append(result);
            offset += type.kind == TypeKind::V128 ? 2 : 1;
        }
    }
}

void BBQJIT::emitCatchTableImpl(ControlData& entryData, ControlType::TryTableTarget& target)
{
    HandlerType handlerType;
    switch (target.type) {
    case CatchKind::Catch:
        handlerType = HandlerType::TryTableCatch;
        break;
    case CatchKind::CatchRef:
        handlerType = HandlerType::TryTableCatchRef;
        break;
    case CatchKind::CatchAll:
        handlerType = HandlerType::TryTableCatchAll;
        break;
    case CatchKind::CatchAllRef:
        handlerType = HandlerType::TryTableCatchAllRef;
        break;
    }

    JIT_COMMENT(m_jit, "catch handler");
    m_catchEntrypoints.append(m_jit.label());
    m_exceptionHandlers.append({ handlerType, entryData.tryStart(), m_callSiteIndex, 0, m_tryCatchDepth, target.tag });
    emitCatchPrologue();

    auto& targetControl = m_parser->resolveControlRef(target.target).controlData;
    if (target.type == CatchKind::CatchRef || target.type == CatchKind::CatchAllRef) {
        if (targetControl.targetLocations().last().isGPR())
            m_jit.move(GPRInfo::returnValueGPR, targetControl.targetLocations().last().asGPR());
        else if (targetControl.targetLocations().last().isGPR2()) {
            m_jit.move(GPRInfo::returnValueGPR, targetControl.targetLocations().last().asGPRlo());
            m_jit.move(GPRInfo::returnValueGPR2, targetControl.targetLocations().last().asGPRhi());
        } else
            m_jit.storePtr(GPRInfo::returnValueGPR, targetControl.targetLocations().last().asAddress());
    }

    if (target.type == CatchKind::Catch || target.type == CatchKind::CatchRef) {
        auto signature = target.exceptionSignature;
        if (signature->argumentCount()) {
            ScratchScope<1, 0> scratches(*this);
            GPRReg bufferGPR = scratches.gpr(0);
            m_jit.loadPtr(Address(GPRInfo::returnValueGPR, JSWebAssemblyException::offsetOfPayload() + JSWebAssemblyException::Payload::offsetOfStorage()), bufferGPR);
            unsigned offset = 0;
            for (unsigned i = 0; i < signature->argumentCount(); ++i) {
                Type type = signature->argumentType(i);
                Location slot = targetControl.targetLocations()[i];
                switch (type.kind) {
                case TypeKind::I32:
                    if (slot.isGPR())
                        m_jit.load32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asGPR());
                    else
                        m_jit.transfer32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asAddress());
                    break;
                case TypeKind::I31ref:
                case TypeKind::I64:
                case TypeKind::Ref:
                case TypeKind::RefNull:
                case TypeKind::Arrayref:
                case TypeKind::Structref:
                case TypeKind::Funcref:
                case TypeKind::Exnref:
                case TypeKind::Externref:
                case TypeKind::Eqref:
                case TypeKind::Anyref:
                case TypeKind::Noexnref:
                case TypeKind::Noneref:
                case TypeKind::Nofuncref:
                case TypeKind::Noexternref:
                case TypeKind::Rec:
                case TypeKind::Sub:
                case TypeKind::Subfinal:
                case TypeKind::Array:
                case TypeKind::Struct:
                case TypeKind::Func:
                    if (slot.isGPR2())
                        m_jit.loadPair32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asGPRlo(), slot.asGPRhi());
                    else {
                        m_jit.loadPair32(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchGPR, wasmScratchGPR2);
                        m_jit.storePair32(wasmScratchGPR, wasmScratchGPR2, slot.asAddress());
                    }
                    break;
                case TypeKind::F32:
                    if (slot.isFPR())
                        m_jit.loadFloat(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asFPR());
                    else {
                        m_jit.loadFloat(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                        m_jit.storeFloat(wasmScratchFPR, slot.asAddress());
                    }
                    break;
                case TypeKind::F64:
                    if (slot.isFPR())
                        m_jit.loadDouble(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asFPR());
                    else {
                        m_jit.loadDouble(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                        m_jit.storeDouble(wasmScratchFPR, slot.asAddress());
                    }
                    break;
                case TypeKind::V128:
                    if (slot.isFPR())
                        m_jit.loadVector(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), slot.asFPR());
                    else {
                        m_jit.loadVector(Address(bufferGPR, JSWebAssemblyException::Payload::Storage::offsetOfData() + offset * sizeof(uint64_t)), wasmScratchFPR);
                        m_jit.storeVector(wasmScratchFPR, slot.asAddress());
                    }
                    break;
                case TypeKind::Void:
                    RELEASE_ASSERT_NOT_REACHED();
                    break;
                }
                offset += type.kind == TypeKind::V128 ? 2 : 1;
            }
        }
    }

    // jump to target
    targetControl.addBranch(m_jit.jump());
}

[[nodiscard]] PartialResult BBQJIT::addThrowRef(Value exception, std::span<TypedExpression>)
{
    LOG_INSTRUCTION("ThrowRef", exception);

    emitMove(exception, Location::fromGPR2(GPRInfo::argumentGPR2, GPRInfo::argumentGPR3));
    consume(exception);

    ++m_callSiteIndex;
    if (m_profiledCallee.hasExceptionHandlers()) {
        m_jit.store32(CCallHelpers::TrustedImm32(m_callSiteIndex), CCallHelpers::tagFor(CallFrameSlot::argumentCountIncludingThis));
        flushRegisters();
    }

    // Check for a null exception
    auto noexnref = m_jit.branch32(CCallHelpers::Equal, GPRInfo::argumentGPR3, TrustedImm32(JSValue::NullTag));

    m_jit.move(GPRInfo::wasmContextInstancePointer, GPRInfo::argumentGPR0);
    emitThrowRefImpl(m_jit);

    noexnref.linkTo(m_jit.label(), &m_jit);

    emitThrowException(ExceptionType::NullExnrefReference);

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addRethrow(unsigned, ControlType& data)
{
    LOG_INSTRUCTION("Rethrow", exception(data));

    ++m_callSiteIndex;
    if (m_profiledCallee.hasExceptionHandlers()) {
        m_jit.store32(CCallHelpers::TrustedImm32(m_callSiteIndex), CCallHelpers::tagFor(CallFrameSlot::argumentCountIncludingThis));
        flushRegisters();
    }
    emitMove(this->exception(data), Location::fromGPR2(GPRInfo::argumentGPR3, GPRInfo::argumentGPR2));
    m_jit.move(GPRInfo::wasmContextInstancePointer, GPRInfo::argumentGPR0);
    emitThrowRefImpl(m_jit);
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addBranchNull(ControlData& data, ExpressionType reference, std::span<TypedExpression> returnValues, bool shouldNegate, ExpressionType& result)
{
    if (reference.isConst() && (reference.asRef() == JSValue::encode(jsNull())) == shouldNegate) {
        // If branch is known to be not-taken, exit early.
        if (!shouldNegate)
            result = reference;
        return { };
    }

    // The way we use referenceLocation is a little tricky, here's the breakdown:
    //
    //  - For a br_on_null, we discard the reference when the branch is taken. In
    //    this case, we consume the reference as if it was popped (since it was),
    //    but use its referenceLocation after the branch. This is safe, because
    //    in the case we don't take the branch, the only operations between
    //    materializing the ref and writing the result are (1) flushing at the
    //    block boundary, which can't overwrite non-scratch registers, and (2)
    //    emitting the branch, which uses the ref but doesn't clobber it. So the
    //    ref will be live in the same register if we didn't take the branch.
    //
    //  - For a br_on_non_null, we discard the reference when we don't take the
    //    branch. Because the ref is on the expression stack in this case when we
    //    emit the branch, we don't want to eagerly consume() it - it's not used
    //    until it's passed as a parameter to the branch target. So, we don't
    //    consume the value, and rely on block parameter passing logic to ensure
    //    it's left in the right place.
    //
    // Between these cases, we ensure that the reference value is live in
    // referenceLocation by the time we reach its use.

    Location referenceLocation;
    if (!reference.isConst())
        referenceLocation = loadIfNecessary(reference);
    if (!shouldNegate)
        consume(reference);

    LOG_INSTRUCTION(shouldNegate ? "BrOnNonNull" : "BrOnNull", reference);

    if (reference.isConst()) {
        // If we didn't exit early, the branch must be always-taken.
        currentControlData().flushAndSingleExit(*this, data, returnValues, false, false);
        data.addBranch(m_jit.jump());
    } else {
        ASSERT(referenceLocation.isGPR2());
        currentControlData().flushAtBlockBoundary(*this, 0, returnValues, false);
        Jump ifNotTaken = m_jit.branch32(shouldNegate ? CCallHelpers::Equal : CCallHelpers::NotEqual, referenceLocation.asGPRhi(), TrustedImm32(JSValue::NullTag));
        currentControlData().addExit(*this, data.targetLocations(), returnValues);
        data.addBranch(m_jit.jump());
        ifNotTaken.link(&m_jit);
        currentControlData().finalizeBlock(*this, data.targetLocations().size(), returnValues, true);
    }

    if (!shouldNegate) {
        result = topValue(reference.type());
        Location resultLocation = allocate(result);
        if (reference.isConst())
            emitMoveConst(reference, resultLocation);
        else
            emitMove(reference.type(), referenceLocation, resultLocation);
    }

    return { };
}

[[nodiscard]] PartialResult BBQJIT::addBranchCast(ControlData& data, ExpressionType reference, std::span<TypedExpression> returnValues, bool allowNull, int32_t heapType, bool shouldNegate)
{
    Value condition;
    if (reference.isConst()) {
        JSValue refValue = JSValue::decode(reference.asRef());
        ASSERT(refValue.isNull() || refValue.isNumber());
        if (refValue.isNull())
            condition = Value::fromI32(static_cast<uint32_t>(shouldNegate ? !allowNull : allowNull));
        else {
            bool matches = isSubtype(Type { TypeKind::Ref, static_cast<TypeIndex>(TypeKind::I31ref) }, Type { TypeKind::Ref, static_cast<TypeIndex>(heapType) });
            condition = Value::fromI32(shouldNegate ? !matches : matches);
        }
    } else {
        // Use an indirection for the reference to avoid it getting consumed here.
        Value tempReference = Value::pinned(TypeKind::Ref, Location::fromGPR2(wasmScratchGPR2, wasmScratchGPR));
        emitMove(reference, locationOf(tempReference));

        Vector<Value, 8> arguments = {
            instanceValue(),
            tempReference,
            Value::fromI32(allowNull),
            Value::fromI32(heapType),
            Value::fromI32(shouldNegate),
        };
        condition = topValue(TypeKind::I32);
        emitCCall(operationWasmRefTest, arguments, condition);
    }

    WASM_FAIL_IF_HELPER_FAILS(addBranch(data, condition, returnValues));

    LOG_INSTRUCTION("BrOnCast/CastFail", reference);

    return { };
}

int NODELETE BBQJIT::alignedFrameSize(int frameSize) const
{
    // On armv7 account for misalignment due to of saved {FP, PC}
    constexpr int misalignment = 4 + 4;
    return WTF::roundUpToMultipleOf<stackAlignmentBytes()>(frameSize + misalignment) - misalignment;
}

void BBQJIT::restoreWebAssemblyGlobalState()
{
    restoreWebAssemblyContextInstance();
}

void BBQJIT::restoreWebAssemblyGlobalStateAfterWasmCall()
{
    restoreWebAssemblyGlobalState();
}

// SIMD

#if ENABLE(WEBASSEMBLY_SIMD)

// The allocator hands out d0 to d7 for vectors as for numbers, and MacroAssemblerARMv7 keeps the vector with the name d<n> in
// q<8 + n>. wasmScratchFPR, which is d14, stands for q7 that way.

void NODELETE BBQJIT::notifyFunctionUsesSIMD()
{
    ASSERT(m_info.usesSIMD(m_functionIndex));
    m_usesSIMD = true;
}

// Only opcodes whose code calls nothing and is reached from the one before and nowhere else. After any other the registers may have
// changed without the allocator's knowing.
bool BBQJIT::keepsKnownVectors(OpType op)
{
    switch (op) {
    case OpType::ExtSIMD:
    case OpType::Drop:
    case OpType::Select:
    case OpType::GetLocal:
    case OpType::SetLocal:
    case OpType::TeeLocal:
    case OpType::I32Const:
    case OpType::I64Const:
    case OpType::F32Const:
    case OpType::F64Const:
    case OpType::I32Load:
    case OpType::I64Load:
    case OpType::F32Load:
    case OpType::F64Load:
    case OpType::I32Load8S:
    case OpType::I32Load8U:
    case OpType::I32Load16S:
    case OpType::I32Load16U:
    case OpType::I32Store:
    case OpType::I64Store:
    case OpType::F32Store:
    case OpType::F64Store:
    case OpType::I32Store8:
    case OpType::I32Store16:
    case OpType::I32Add:
    case OpType::I32Sub:
    case OpType::I32Mul:
    case OpType::I32And:
    case OpType::I32Or:
    case OpType::I32Xor:
    case OpType::I32Shl:
    case OpType::I32ShrS:
    case OpType::I32ShrU:
    case OpType::I32Rotl:
    case OpType::I32Rotr:
    case OpType::I64Add:
    case OpType::I64Sub:
    case OpType::I64And:
    case OpType::I64Or:
    case OpType::I64Xor:
    case OpType::F32Add:
    case OpType::F32Sub:
    case OpType::F32Mul:
    case OpType::F64Add:
    case OpType::F64Sub:
    case OpType::F64Mul:
        return true;
    default:
        return false;
    }
}

void BBQJIT::forgetKnownVectorsOfLocal(uint32_t localIndex)
{
    for (KnownVector& vector : m_knownVectors) {
        if (vector.local == localIndex)
            vector.local = std::nullopt;
    }
}

void BBQJIT::setKnownVector(FPRReg reg, KnownVector vector)
{
    vector.age = ++m_knownVectorAge;
    m_knownVectors[reg] = vector;
    m_fprAllocator.setUnchanged(reg);
}

// A register for a new value: rather one that nothing useful is left in, then the one whose use is longest ago.
Location BBQJIT::registerForVector(Location hint)
{
    RegisterSet free = m_fprAllocator.freeRegisters();
    FPRReg oldest = InvalidFPRReg;
    for (Reg reg : free) {
        FPRReg fpr = reg.fpr();
        if (!holdsLocal(fpr)) {
            if (hint.isFPR() && free.contains(hint.asFPR(), Width128) && !holdsLocal(hint.asFPR()))
                return hint;
            return Location::fromFPR(fpr);
        }
        if (oldest == InvalidFPRReg || m_knownVectors[fpr].age < m_knownVectors[oldest].age)
            oldest = fpr;
    }
    if (hint.isFPR() || oldest == InvalidFPRReg)
        return hint;
    return Location::fromFPR(oldest);
}

void BBQJIT::emitGetVectorLocal(uint32_t localIndex, Value& result)
{
    result = topValue(TypeKind::V128);

    std::optional<FPRReg> source;
    for (unsigned i = 0; i < m_knownVectors.size(); ++i) {
        FPRReg reg = static_cast<FPRReg>(i);
        if (!holdsLocal(reg) || m_knownVectors[i].local != localIndex)
            continue;
        source = reg;
        if (m_fprAllocator.freeRegisters().contains(reg, Width128))
            break;
    }

    if (!source) {
        Location resultLocation = allocate(result);
        emitLoad(Value::fromLocal(TypeKind::V128, localIndex), resultLocation);
        setKnownVector(resultLocation.asFPR(), { localIndex, false });
        LOG_INSTRUCTION("GetLocal", localIndex, RESULT(result));
        return;
    }

    KnownVector known = m_knownVectors[*source];
    if (m_fprAllocator.freeRegisters().contains(*source, Width128)) {
        m_fprAllocator.bind(*source, RegisterBinding::fromValue(result), nextLRUKey());
        bind(result, Location::fromFPR(*source));
    } else {
        // The other value with this register can be evicted to make room, but what it leaves there is the same.
        Location resultLocation = allocate(result);
        m_jit.moveVector(*source, resultLocation.asFPR());
    }
    setKnownVector(locationOf(result).asFPR(), known);
    LOG_INSTRUCTION("GetLocal", localIndex, RESULT(result));
}

void BBQJIT::emitSetVectorLocal(uint32_t localIndex, Value value)
{
    Location valueLocation = loadIfNecessary(value);
    bool upperHalvesAreZero = hasZeroUpperHalves(valueLocation);
    emitStore(value, locationOf(Value::fromLocal(TypeKind::V128, localIndex)));
    consume(value);

    forgetKnownVectorsOfLocal(localIndex);
    setKnownVector(valueLocation.asFPR(), { localIndex, upperHalvesAreZero });
    LOG_INSTRUCTION("SetLocal", localIndex, value);
}

void BBQJIT::emitTeeVectorLocal(uint32_t localIndex, Value value, Value& result)
{
    emitSetVectorLocal(localIndex, value);
    // That leaves the vector in a free register which is known to hold the local.
    emitGetVectorLocal(localIndex, result);
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoad(ExpressionType pointer, uint32_t uoffset, ExpressionType& result, uint8_t memoryIndex)
{
    result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, bytesForWidth(Width::Width128), memoryIndex, [&](auto location) -> Value {
        consume(pointer);
        Value result = topValue(TypeKind::V128);
        Location resultLocation = allocate(result);
        m_jit.loadVectorUnaligned(location, resultLocation.asFPR());
        LOG_INSTRUCTION("V128Load", pointer, uoffset, RESULT(result));
        return result;
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDStore(ExpressionType value, ExpressionType pointer, uint32_t uoffset, uint8_t memoryIndex)
{
    emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, bytesForWidth(Width::Width128), memoryIndex, [&](auto location) -> void {
        Location valueLocation = loadIfNecessary(value);
        consume(pointer);
        consume(value);
        m_jit.storeVectorUnaligned(valueLocation.asFPR(), location);
        LOG_INSTRUCTION("V128Store", pointer, uoffset, value, valueLocation);
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDSplat(SIMDLane lane, ExpressionType value, ExpressionType& result)
{
    if (value.isConst()) {
        v128_t constant;
        switch (lane) {
        case SIMDLane::i8x16:
            constant = v128_t { static_cast<uint8_t>(value.asI32()) * 0x0101010101010101ull, static_cast<uint8_t>(value.asI32()) * 0x0101010101010101ull };
            break;
        case SIMDLane::i16x8:
            constant = v128_t { static_cast<uint16_t>(value.asI32()) * 0x0001000100010001ull, static_cast<uint16_t>(value.asI32()) * 0x0001000100010001ull };
            break;
        case SIMDLane::i32x4:
        case SIMDLane::f32x4: {
            uint32_t bits = lane == SIMDLane::i32x4 ? static_cast<uint32_t>(value.asI32()) : std::bit_cast<uint32_t>(value.asF32());
            constant = v128_t { bits * 0x0000000100000001ull, bits * 0x0000000100000001ull };
            break;
        }
        case SIMDLane::i64x2:
        case SIMDLane::f64x2: {
            uint64_t bits = lane == SIMDLane::i64x2 ? static_cast<uint64_t>(value.asI64()) : std::bit_cast<uint64_t>(value.asF64());
            constant = v128_t { bits, bits };
            break;
        }
        default:
            RELEASE_ASSERT_NOT_REACHED();
        }
        consume(value);
        result = addSIMDConstant(constant);
        return { };
    }

    Location valueLocation = loadIfNecessary(value);
    consume(value);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);
    LOG_INSTRUCTION("VectorSplat", lane, value, valueLocation, RESULT(result));

    if (valueLocation.isGPR2())
        m_jit.vectorSplatInt64(valueLocation.asGPRhi(), valueLocation.asGPRlo(), resultLocation.asFPR());
    else if (valueLocation.isGPR())
        m_jit.vectorSplat(lane, valueLocation.asGPR(), resultLocation.asFPR());
    else
        m_jit.vectorSplat(lane, valueLocation.asFPR(), resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDShuffle(v128_t imm, ExpressionType a, ExpressionType b, ExpressionType& result)
{
    Location aLocation = loadIfNecessary(a);
    Location bLocation = loadIfNecessary(b);
    consume(a);
    consume(b);

    // The result must not be in a register of the operands.
    ScratchScope<0, 0> operands(*this, aLocation, bLocation);
    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("VectorShuffle", a, aLocation, b, bLocation, RESULT(result));

    if (m_jit.tryVectorShuffle(imm, aLocation.asFPR(), bLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR))
        return { };

    bool usesA = false;
    bool usesB = false;
    for (uint8_t& index : imm.u8x16) {
        if (aLocation == bLocation)
            index &= 15;
        (index < 16 ? usesA : usesB) = true;
    }
    ASSERT(usesA || usesB);

    if (!usesA || !usesB) {
        for (uint8_t& index : imm.u8x16)
            index &= 15;
        materializeVectorConstant(imm, Location::fromFPR(wasmScratchFPR));
        m_jit.vectorTableLookup((usesA ? aLocation : bLocation).asFPR(), 1, wasmScratchFPR, resultLocation.asFPR());
        return { };
    }

    // VTBL takes up to four registers of 64 bits as its table, if they have numbers in a row.
    if (aLocation.asFPR() + 1 == bLocation.asFPR() || bLocation.asFPR() + 1 == aLocation.asFPR()) {
        bool isSwapped = bLocation.asFPR() < aLocation.asFPR();
        if (isSwapped) {
            for (uint8_t& index : imm.u8x16)
                index ^= 16;
        }
        materializeVectorConstant(imm, Location::fromFPR(wasmScratchFPR));
        m_jit.vectorTableLookup((isSwapped ? bLocation : aLocation).asFPR(), 2, wasmScratchFPR, resultLocation.asFPR());
        return { };
    }

    // One table after the other. An index outside gives 0 in the first, and leaves what is there in the second. With all bits
    // turned around each index is outside in one of the two.
    for (uint8_t& index : imm.u8x16) {
        if (index >= 16)
            index = ~(index - 16);
    }
    materializeVectorConstant(imm, Location::fromFPR(wasmScratchFPR));
    m_jit.vectorTableLookup(aLocation.asFPR(), 1, wasmScratchFPR, resultLocation.asFPR());
    m_jit.vectorNot(wasmScratchFPR, wasmScratchFPR);
    m_jit.vectorTableLookupAndKeep(bLocation.asFPR(), wasmScratchFPR, resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDShift(SIMDLaneOperation op, SIMDInfo info, ExpressionType src, ExpressionType shift, ExpressionType& result)
{
    int32_t mask = elementByteSize(info.lane) * CHAR_BIT - 1;
    Location srcLocation = loadIfNecessary(src);
    Location shiftLocation;
    if (!shift.isConst())
        shiftLocation = loadIfNecessary(shift);
    consume(src);
    consume(shift);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("Vector", op, src, srcLocation, shift, shiftLocation, RESULT(result));

    if (shift.isConst()) {
        TrustedImm32 shiftImm(shift.asI32() & mask);
        if (!shiftImm.m_value)
            m_jit.moveVector(srcLocation.asFPR(), resultLocation.asFPR());
        else if (op == SIMDLaneOperation::Shl)
            m_jit.vectorShl8(info, srcLocation.asFPR(), shiftImm, resultLocation.asFPR());
        else if (info.signMode == SIMDSignMode::Signed)
            m_jit.vectorSshr8(info, srcLocation.asFPR(), shiftImm, resultLocation.asFPR());
        else
            m_jit.vectorUshr8(info, srcLocation.asFPR(), shiftImm, resultLocation.asFPR());
        if (info.lane == SIMDLane::i64x2 && op == SIMDLaneOperation::Shr && info.signMode == SIMDSignMode::Unsigned && shiftImm.m_value >= 32)
            setHasZeroUpperHalves(resultLocation);
        return { };
    }

    m_jit.and32(TrustedImm32(mask), shiftLocation.asGPR(), wasmScratchGPR);
    if (op == SIMDLaneOperation::Shr)
        m_jit.neg32(wasmScratchGPR); // NEON shifts to the right by shifting to the left by a negative number.
    m_jit.vectorSplatInt8(wasmScratchGPR, wasmScratchFPR);
    if (info.signMode == SIMDSignMode::Signed)
        m_jit.vectorSshl(info, srcLocation.asFPR(), wasmScratchFPR, resultLocation.asFPR());
    else
        m_jit.vectorUshl(info, srcLocation.asFPR(), wasmScratchFPR, resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDExtmul(SIMDLaneOperation op, SIMDInfo info, ExpressionType left, ExpressionType right, ExpressionType& result)
{
    ASSERT(info.signMode != SIMDSignMode::None);

    Location leftLocation = loadIfNecessary(left);
    Location rightLocation = loadIfNecessary(right);
    consume(left);
    consume(right);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("Vector", op, left, leftLocation, right, rightLocation, RESULT(result));

    if (op == SIMDLaneOperation::ExtmulLow)
        m_jit.vectorMulLow(info, leftLocation.asFPR(), rightLocation.asFPR(), resultLocation.asFPR());
    else
        m_jit.vectorMulHigh(info, leftLocation.asFPR(), rightLocation.asFPR(), resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadSplat(SIMDLaneOperation op, ExpressionType pointer, uint32_t uoffset, ExpressionType& result, uint8_t memoryIndex)
{
    Width width;
    switch (op) {
    case SIMDLaneOperation::LoadSplat8:
        width = Width::Width8;
        break;
    case SIMDLaneOperation::LoadSplat16:
        width = Width::Width16;
        break;
    case SIMDLaneOperation::LoadSplat32:
        width = Width::Width32;
        break;
    case SIMDLaneOperation::LoadSplat64:
        width = Width::Width64;
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
    result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, bytesForWidth(width), memoryIndex, [&](auto location) -> Value {
        consume(pointer);
        Value result = topValue(TypeKind::V128);
        Location resultLocation = allocate(result);

        LOG_INSTRUCTION("Vector", op, pointer, uoffset, RESULT(result));

        switch (width) {
        case Width::Width8:
            m_jit.vectorLoad8Splat(location, resultLocation.asFPR());
            break;
        case Width::Width16:
            m_jit.vectorLoad16Splat(location, resultLocation.asFPR());
            break;
        case Width::Width32:
            m_jit.vectorLoad32Splat(location, resultLocation.asFPR());
            break;
        default:
            m_jit.vectorLoad64Splat(location, resultLocation.asFPR());
            break;
        }
        return result;
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadLane(SIMDLaneOperation op, ExpressionType pointer, ExpressionType vector, uint32_t uoffset, uint8_t laneIndex, ExpressionType& result, uint8_t memoryIndex)
{
    SIMDLane lane;
    switch (op) {
    case SIMDLaneOperation::LoadLane8:
        lane = SIMDLane::i8x16;
        break;
    case SIMDLaneOperation::LoadLane16:
        lane = SIMDLane::i16x8;
        break;
    case SIMDLaneOperation::LoadLane32:
        lane = SIMDLane::i32x4;
        break;
    case SIMDLaneOperation::LoadLane64:
        lane = SIMDLane::i64x2;
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
    result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, elementByteSize(lane), memoryIndex, [&](auto location) -> Value {
        Location vectorLocation = loadIfNecessary(vector);
        consume(pointer);
        consume(vector);
        Value result = topValue(TypeKind::V128);
        Location resultLocation = allocateWithHint(result, vectorLocation);

        LOG_INSTRUCTION("Vector", op, pointer, uoffset, vector, vectorLocation, RESULT(result));

        m_jit.moveVector(vectorLocation.asFPR(), resultLocation.asFPR());
        m_jit.vectorLoadLane(lane, location, TrustedImm32(laneIndex), resultLocation.asFPR());
        return result;
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDStoreLane(SIMDLaneOperation op, ExpressionType pointer, ExpressionType vector, uint32_t uoffset, uint8_t laneIndex, uint8_t memoryIndex)
{
    SIMDLane lane;
    switch (op) {
    case SIMDLaneOperation::StoreLane8:
        lane = SIMDLane::i8x16;
        break;
    case SIMDLaneOperation::StoreLane16:
        lane = SIMDLane::i16x8;
        break;
    case SIMDLaneOperation::StoreLane32:
        lane = SIMDLane::i32x4;
        break;
    case SIMDLaneOperation::StoreLane64:
        lane = SIMDLane::i64x2;
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
    emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, elementByteSize(lane), memoryIndex, [&](auto location) -> void {
        Location vectorLocation = loadIfNecessary(vector);
        consume(pointer);
        consume(vector);

        LOG_INSTRUCTION("Vector", op, vector, vectorLocation, pointer, uoffset);

        m_jit.vectorStoreLane(lane, vectorLocation.asFPR(), location, TrustedImm32(laneIndex));
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadExtend(SIMDLaneOperation op, ExpressionType pointer, uint32_t uoffset, ExpressionType& result, uint8_t memoryIndex)
{
    SIMDLane lane;
    SIMDSignMode signMode;
    switch (op) {
    case SIMDLaneOperation::LoadExtend8U:
        lane = SIMDLane::i16x8;
        signMode = SIMDSignMode::Unsigned;
        break;
    case SIMDLaneOperation::LoadExtend8S:
        lane = SIMDLane::i16x8;
        signMode = SIMDSignMode::Signed;
        break;
    case SIMDLaneOperation::LoadExtend16U:
        lane = SIMDLane::i32x4;
        signMode = SIMDSignMode::Unsigned;
        break;
    case SIMDLaneOperation::LoadExtend16S:
        lane = SIMDLane::i32x4;
        signMode = SIMDSignMode::Signed;
        break;
    case SIMDLaneOperation::LoadExtend32U:
        lane = SIMDLane::i64x2;
        signMode = SIMDSignMode::Unsigned;
        break;
    case SIMDLaneOperation::LoadExtend32S:
        lane = SIMDLane::i64x2;
        signMode = SIMDSignMode::Signed;
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED();
    }
    result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, sizeof(double), memoryIndex, [&](auto location) -> Value {
        consume(pointer);
        Value result = topValue(TypeKind::V128);
        Location resultLocation = allocate(result);

        LOG_INSTRUCTION("Vector", op, pointer, uoffset, RESULT(result));

        m_jit.vectorLoad64Extend(SIMDInfo { lane, signMode }, location, resultLocation.asFPR());
        if (op == SIMDLaneOperation::LoadExtend32U)
            setHasZeroUpperHalves(resultLocation);
        return result;
    });
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadPad(SIMDLaneOperation op, ExpressionType pointer, uint32_t uoffset, ExpressionType& result, uint8_t memoryIndex)
{
    result = emitCheckAndPrepareAndMaterializePointerApply(pointer, uoffset, op == SIMDLaneOperation::LoadPad32 ? sizeof(float) : sizeof(double), memoryIndex, [&](auto location) -> Value {
        consume(pointer);
        Value result = topValue(TypeKind::V128);
        Location resultLocation = allocate(result);

        LOG_INSTRUCTION("Vector", op, pointer, uoffset, RESULT(result));

        if (op == SIMDLaneOperation::LoadPad32) {
            m_jit.vectorLoad32Zero(location, resultLocation.asFPR());
            setHasZeroUpperHalves(resultLocation);
        } else {
            ASSERT(op == SIMDLaneOperation::LoadPad64);
            m_jit.vectorLoad64Zero(location, resultLocation.asFPR());
        }
        return result;
    });
    return { };
}

void BBQJIT::materializeVectorConstant(v128_t value, Location result)
{
    if (!m_jit.tryMove128ToVector(value, result.asFPR()))
        m_jit.loadVector(TrustedImmPtr(m_callee.addVectorConstant(value)), result.asFPR());
}

[[nodiscard]] ExpressionType BBQJIT::addSIMDConstant(v128_t value)
{
    Value result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);
    materializeVectorConstant(value, resultLocation);
    if (!value.u32x4[1] && !value.u32x4[3])
        setHasZeroUpperHalves(resultLocation);
    LOG_INSTRUCTION("V128Const", value, RESULT(result));
    return result;
}

[[nodiscard]] PartialResult BBQJIT::addSIMDExtractLane(SIMDInfo info, uint8_t lane, Value value, Value& result)
{
    Location valueLocation = loadIfNecessary(value);
    consume(value);

    result = topValue(simdScalarType(info.lane).kind);
    Location resultLocation = allocate(result);
    LOG_INSTRUCTION("VectorExtractLane", info.lane, lane, value, valueLocation, RESULT(result));

    if (scalarTypeIsFloatingPoint(info.lane))
        m_jit.vectorExtractLane(info.lane, TrustedImm32(lane), valueLocation.asFPR(), resultLocation.asFPR());
    else if (info.lane == SIMDLane::i64x2)
        m_jit.vectorExtractLaneInt64(TrustedImm32(lane), valueLocation.asFPR(), resultLocation.asGPRhi(), resultLocation.asGPRlo());
    else
        m_jit.vectorExtractLane(info.lane, info.signMode, TrustedImm32(lane), valueLocation.asFPR(), resultLocation.asGPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDReplaceLane(SIMDInfo info, uint8_t lane, ExpressionType vector, ExpressionType scalar, ExpressionType& result)
{
    Location vectorLocation = loadIfNecessary(vector);
    Location scalarLocation;
    if (scalar.isConst()) {
        if (scalar.isFloat())
            scalarLocation = Location::fromFPR(wasmScratchFPR);
        else if (info.lane == SIMDLane::i64x2)
            scalarLocation = Location::fromGPR2(wasmScratchGPR2, wasmScratchGPR);
        else
            scalarLocation = Location::fromGPR(wasmScratchGPR);
        emitMoveConst(scalar, scalarLocation);
    } else
        scalarLocation = loadIfNecessary(scalar);
    consume(vector);
    consume(scalar);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocateWithHint(result, vectorLocation);

    LOG_INSTRUCTION("VectorReplaceLane", info.lane, lane, vector, vectorLocation, scalar, scalarLocation, RESULT(result));

    m_jit.moveVector(vectorLocation.asFPR(), resultLocation.asFPR());
    if (scalarLocation.isFPR())
        m_jit.vectorReplaceLane(info.lane, TrustedImm32(lane), scalarLocation.asFPR(), resultLocation.asFPR());
    else if (scalarLocation.isGPR2())
        m_jit.vectorReplaceLaneInt64(TrustedImm32(lane), scalarLocation.asGPRhi(), scalarLocation.asGPRlo(), resultLocation.asFPR());
    else
        m_jit.vectorReplaceLane(info.lane, TrustedImm32(lane), scalarLocation.asGPR(), resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDI_V(SIMDLaneOperation op, SIMDInfo info, ExpressionType value, ExpressionType& result)
{
    Location valueLocation = loadIfNecessary(value);
    consume(value);

    result = topValue(TypeKind::I32);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("Vector", op, value, valueLocation, RESULT(result));

    switch (op) {
    case SIMDLaneOperation::Bitmask:
        m_jit.vectorBitmask(info, valueLocation.asFPR(), resultLocation.asGPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::AnyTrue:
        m_jit.vectorAnyTrue(valueLocation.asFPR(), resultLocation.asGPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::AllTrue:
        m_jit.vectorAllTrue(info, valueLocation.asFPR(), resultLocation.asGPR(), wasmScratchFPR);
        return { };
    default:
        RELEASE_ASSERT_NOT_REACHED();
        return { };
    }
}

BBQJIT::Jump BBQJIT::emitBranchIfVectorTestFails(SIMDLaneOperation op, SIMDInfo info, Location location)
{
    if (op == SIMDLaneOperation::AnyTrue)
        return m_jit.branchVectorAnyTrue(ResultCondition::Zero, location.asFPR(), wasmScratchFPR);
    ASSERT(op == SIMDLaneOperation::AllTrue);
    return m_jit.branchVectorAllTrue(ResultCondition::Zero, info, location.asFPR(), wasmScratchFPR);
}

// These two are addFusedBranchCompare() and addFusedIfCompare() for one operand that is never a constant.
[[nodiscard]] PartialResult BBQJIT::addFusedBranchVectorTest(SIMDLaneOperation op, SIMDInfo info, ControlType& target, ExpressionType operand, std::span<TypedExpression> results)
{
    Location operandLocation = loadIfNecessary(operand);
    consume(operand);

    LOG_INSTRUCTION("BranchVectorTest", op, operand, operandLocation);

    forgetKnownVectors();
    currentControlData().flushAtBlockBoundary(*this, 0, results, false);
    Jump ifNotTaken = emitBranchIfVectorTestFails(op, info, operandLocation);
    currentControlData().addExit(*this, target.targetLocations(), results);
    target.addBranch(m_jit.jump());
    ifNotTaken.link(&m_jit);
    currentControlData().finalizeBlock(*this, target.targetLocations().size(), results, true);
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addFusedIfVectorTest(SIMDLaneOperation op, SIMDInfo info, ExpressionType operand, BlockSignature&& signature, std::span<TypedExpression> args, ControlType& result)
{
    auto enclosingStack = m_parser->expressionStack();
    Location operandLocation = loadIfNecessary(operand);
    RegisterSet liveScratchFPRs;
    liveScratchFPRs.add(operandLocation.asFPR(), Width128);
    consume(operand);
    forgetKnownVectors();

    auto height = currentControlData().enclosedHeight() + currentControlData().implicitSlots() + (enclosingStack.size() - args.size());
    result = ControlData(*this, BlockType::If, WTF::move(signature), height, RegisterSet { }, liveScratchFPRs);
    currentControlData().flushAndSingleExit(*this, result, enclosingStack, true, false);

    LOG_INSTRUCTION("IfVectorTest", op, result.signature(), operand, operandLocation);
    LOG_INDENT();

    result.startBlock(*this, args);
    result.setIfBranch(emitBranchIfVectorTestFails(op, info, operandLocation));
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDV_V(SIMDLaneOperation op, SIMDInfo info, ExpressionType value, ExpressionType& result)
{
    Location valueLocation = loadIfNecessary(value);
    consume(value);

    switch (op) {
    case SIMDLaneOperation::Ceil:
    case SIMDLaneOperation::Floor:
    case SIMDLaneOperation::Trunc:
    case SIMDLaneOperation::Nearest: {
        // These read their operand after they begin to write the result.
        ScratchScope<0, 1> scratches(*this, valueLocation);
        result = topValue(TypeKind::V128);
        Location resultLocation = allocate(result);
        LOG_INSTRUCTION("Vector", op, value, valueLocation, RESULT(result));

        if (op == SIMDLaneOperation::Ceil)
            m_jit.vectorCeil(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR, scratches.fpr(0));
        else if (op == SIMDLaneOperation::Floor)
            m_jit.vectorFloor(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR, scratches.fpr(0));
        else if (op == SIMDLaneOperation::Trunc)
            m_jit.vectorTrunc(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR, scratches.fpr(0));
        else
            m_jit.vectorNearest(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR, scratches.fpr(0));
        return { };
    }
    default:
        break;
    }

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);
    LOG_INSTRUCTION("Vector", op, value, valueLocation, RESULT(result));

    switch (op) {
    case SIMDLaneOperation::Demote:
        m_jit.vectorDemote(valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Promote:
        m_jit.vectorPromote(valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Abs:
        m_jit.vectorAbs(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Popcnt:
        ASSERT(info.lane == SIMDLane::i8x16);
        m_jit.vectorPopcnt(valueLocation.asFPR(), resultLocation.asFPR());
        return { };
    case SIMDLaneOperation::Sqrt:
        m_jit.vectorSqrt(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::ExtaddPairwise:
        m_jit.vectorExtaddPairwise(info, valueLocation.asFPR(), resultLocation.asFPR());
        return { };
    case SIMDLaneOperation::Convert:
        m_jit.vectorConvert(info, valueLocation.asFPR(), resultLocation.asFPR());
        return { };
    case SIMDLaneOperation::ConvertLow:
        m_jit.vectorConvertLow(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::ExtendHigh:
        m_jit.vectorExtendHigh(info, valueLocation.asFPR(), resultLocation.asFPR());
        if (info.lane == SIMDLane::i64x2 && info.signMode == SIMDSignMode::Unsigned)
            setHasZeroUpperHalves(resultLocation);
        return { };
    case SIMDLaneOperation::ExtendLow:
        m_jit.vectorExtendLow(info, valueLocation.asFPR(), resultLocation.asFPR());
        if (info.lane == SIMDLane::i64x2 && info.signMode == SIMDSignMode::Unsigned)
            setHasZeroUpperHalves(resultLocation);
        return { };
    case SIMDLaneOperation::TruncSat:
        m_jit.vectorTruncSat(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Not:
        m_jit.vectorNot(valueLocation.asFPR(), resultLocation.asFPR());
        return { };
    case SIMDLaneOperation::Neg:
        m_jit.vectorNeg(info, valueLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
        return { };
    default: // Options turn relaxed SIMD off on 32-bit.
        RELEASE_ASSERT_NOT_REACHED();
        return { };
    }
}

[[nodiscard]] PartialResult BBQJIT::addSIMDBitwiseSelect(ExpressionType left, ExpressionType right, ExpressionType selector, ExpressionType& result)
{
    Location leftLocation = loadIfNecessary(left);
    Location rightLocation = loadIfNecessary(right);
    Location selectorLocation = loadIfNecessary(selector);
    consume(left);
    consume(right);
    consume(selector);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("VectorBitwiseSelect", left, leftLocation, right, rightLocation, selector, selectorLocation, RESULT(result));

    m_jit.vectorBitwiseSelect(leftLocation.asFPR(), rightLocation.asFPR(), selectorLocation.asFPR(), resultLocation.asFPR());
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDRelOp(SIMDLaneOperation op, SIMDInfo info, ExpressionType left, ExpressionType right, B3::Air::Arg relOp, ExpressionType& result)
{
    Location leftLocation = loadIfNecessary(left);
    Location rightLocation = loadIfNecessary(right);
    consume(left);
    consume(right);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("Vector", op, left, leftLocation, right, rightLocation, RESULT(result));

    if (scalarTypeIsFloatingPoint(info.lane))
        m_jit.compareFloatingPointVector(relOp.asDoubleCondition(), info, leftLocation.asFPR(), rightLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
    else
        m_jit.compareIntegerVector(relOp.asRelationalCondition(), info, leftLocation.asFPR(), rightLocation.asFPR(), resultLocation.asFPR(), wasmScratchFPR);
    return { };
}

void BBQJIT::emitVectorMul(SIMDInfo info, Location left, Location right, Location result)
{
    if (info.lane == SIMDLane::i64x2) {
        ScratchScope<0, 1> scratches(*this, left, right, result);
        m_jit.vectorMulInt64(left.asFPR(), right.asFPR(), result.asFPR(), wasmScratchFPR, scratches.fpr(0));
    } else
        m_jit.vectorMul(info, left.asFPR(), right.asFPR(), result.asFPR());
}

[[nodiscard]] PartialResult BBQJIT::addSIMDV_VV(SIMDLaneOperation op, SIMDInfo info, ExpressionType left, ExpressionType right, ExpressionType& result)
{
    Location leftLocation = loadIfNecessary(left);
    Location rightLocation = loadIfNecessary(right);
    consume(left);
    consume(right);
    bool leftHasZeroUpperHalves = hasZeroUpperHalves(leftLocation);
    bool rightHasZeroUpperHalves = hasZeroUpperHalves(rightLocation);

    result = topValue(TypeKind::V128);
    Location resultLocation = allocate(result);

    LOG_INSTRUCTION("Vector", op, left, leftLocation, right, rightLocation, RESULT(result));

    FPRReg leftFPR = leftLocation.asFPR();
    FPRReg rightFPR = rightLocation.asFPR();
    FPRReg resultFPR = resultLocation.asFPR();
    switch (op) {
    case SIMDLaneOperation::And:
        m_jit.vectorAnd(leftFPR, rightFPR, resultFPR);
        if (leftHasZeroUpperHalves || rightHasZeroUpperHalves)
            setHasZeroUpperHalves(resultLocation);
        return { };
    case SIMDLaneOperation::Andnot:
        m_jit.vectorAndnot(leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::Or:
        m_jit.vectorOr(leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::Xor:
        m_jit.vectorXor(leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::AvgRound:
        m_jit.vectorAvgRound(info, leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::DotProduct:
        m_jit.vectorDotProduct(leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Add:
        m_jit.vectorAdd(info, leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::Sub:
        m_jit.vectorSub(info, leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::Mul:
        if (info.lane == SIMDLane::i64x2 && leftHasZeroUpperHalves && rightHasZeroUpperHalves)
            m_jit.vectorMulInt64OfUInt32(leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        else
            emitVectorMul(info, leftLocation, rightLocation, resultLocation);
        return { };
    case SIMDLaneOperation::MulSat:
        m_jit.vectorMulSat(leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::Div:
        m_jit.vectorDiv(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Pmax:
        m_jit.vectorPmax(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Pmin:
        m_jit.vectorPmin(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Max:
        m_jit.vectorMax(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Min:
        m_jit.vectorMin(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Swizzle:
        m_jit.vectorSwizzle(leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::Narrow:
        m_jit.vectorNarrow(info, leftFPR, rightFPR, resultFPR, wasmScratchFPR);
        return { };
    case SIMDLaneOperation::AddSat:
        m_jit.vectorAddSat(info, leftFPR, rightFPR, resultFPR);
        return { };
    case SIMDLaneOperation::SubSat:
        m_jit.vectorSubSat(info, leftFPR, rightFPR, resultFPR);
        return { };
    default: // Options turn relaxed SIMD off on 32-bit.
        RELEASE_ASSERT_NOT_REACHED();
        return { };
    }
}

#else // ENABLE(WEBASSEMBLY_SIMD)

void NODELETE BBQJIT::notifyFunctionUsesSIMD()
{
    m_usesSIMD = false;
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoad(ExpressionType, uint32_t, ExpressionType&, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDStore(ExpressionType, ExpressionType, uint32_t, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDSplat(SIMDLane, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDShuffle(v128_t, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDShift(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDExtmul(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadSplat(SIMDLaneOperation, ExpressionType, uint32_t, ExpressionType&, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadLane(SIMDLaneOperation, ExpressionType, ExpressionType, uint32_t, uint8_t, ExpressionType&, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDStoreLane(SIMDLaneOperation, ExpressionType, ExpressionType, uint32_t, uint8_t, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadExtend(SIMDLaneOperation, ExpressionType, uint32_t, ExpressionType&, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDLoadPad(SIMDLaneOperation, ExpressionType, uint32_t, ExpressionType&, uint8_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

void BBQJIT::materializeVectorConstant(v128_t, Location)
{
    UNREACHABLE_FOR_PLATFORM();
}

ExpressionType BBQJIT::addSIMDConstant(v128_t)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDExtractLane(SIMDInfo, uint8_t, Value, Value&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDReplaceLane(SIMDInfo, uint8_t, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDI_V(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDV_V(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDBitwiseSelect(ExpressionType, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDRelOp(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType, B3::Air::Arg, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

[[nodiscard]] PartialResult BBQJIT::addSIMDV_VV(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

#endif // ENABLE(WEBASSEMBLY_SIMD)

[[nodiscard]] PartialResult BBQJIT::addSIMDRelaxedFMA(SIMDLaneOperation, SIMDInfo, ExpressionType, ExpressionType, ExpressionType, ExpressionType&)
{
    UNREACHABLE_FOR_PLATFORM();
    return { };
}

void BBQJIT::emitStoreConst(Value constant, Location loc)
{
    LOG_INSTRUCTION("Store", constant, RESULT(loc));

    ASSERT(constant.isConst());
    ASSERT(loc.isMemory());

    switch (constant.type()) {
    case TypeKind::I32:
    case TypeKind::F32:
        m_jit.store32(Imm32(constant.asI32()), loc.asAddress());
        break;
    case TypeKind::Ref:
    case TypeKind::Funcref:
    case TypeKind::Arrayref:
    case TypeKind::Structref:
    case TypeKind::RefNull:
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        m_jit.storePair32(TrustedImm32(constant.asI64lo()), TrustedImm32(constant.asI64hi()), loc.asAddress());
        break;
    case TypeKind::I64:
    case TypeKind::F64:
        m_jit.storePair32(TrustedImm32(constant.asI64lo()), TrustedImm32(constant.asI64hi()), loc.asAddress());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented constant typekind.");
        break;
    }
}

void BBQJIT::emitMoveConst(Value constant, Location loc)
{
    ASSERT(constant.isConst());

    if (loc.isMemory())
        return emitStoreConst(constant, loc);

    ASSERT(loc.isRegister());
    ASSERT(loc.isFPR() == constant.isFloat());

    if (!isScratch(loc))
        LOG_INSTRUCTION("Move", constant, RESULT(loc));

    switch (constant.type()) {
    case TypeKind::I32:
        m_jit.move(Imm32(constant.asI32()), loc.asGPR());
        break;
    case TypeKind::I64:
        m_jit.move(Imm32(constant.asI64hi()), loc.asGPRhi());
        m_jit.move(Imm32(constant.asI64lo()), loc.asGPRlo());
        break;
    case TypeKind::Ref:
    case TypeKind::Funcref:
    case TypeKind::Arrayref:
    case TypeKind::Structref:
    case TypeKind::RefNull:
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        m_jit.move(Imm32(constant.asI64hi()), loc.asGPRhi());
        m_jit.move(Imm32(constant.asI64lo()), loc.asGPRlo());
        break;
    case TypeKind::F32:
        m_jit.move32ToFloat(Imm32(constant.asI32()), loc.asFPR());
        break;
    case TypeKind::F64:
        m_jit.move64ToDouble(Imm64(constant.asI64()), loc.asFPR());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented constant typekind.");
        break;
    }
}

void BBQJIT::emitStore(TypeKind type, Location src, Location dst)
{
    ASSERT(dst.isMemory());
    ASSERT(src.isRegister());

    switch (type) {
    case TypeKind::I32:
        m_jit.store32(src.asGPR(), dst.asAddress());
        break;
    case TypeKind::I31ref:
        m_jit.store32(src.asGPRlo(), dst.asAddress());
        m_jit.store32(TrustedImm32(JSValue::Int32Tag), dst.asAddress().withOffset(4));
        break;
    case TypeKind::I64:
        m_jit.storePair32(src.asGPRlo(), src.asGPRhi(), dst.asAddress());
        break;
    case TypeKind::F32:
        m_jit.storeFloat(src.asFPR(), dst.asAddress());
        break;
    case TypeKind::F64:
        m_jit.storeDouble(src.asFPR(), dst.asAddress());
        break;
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Ref:
    case TypeKind::RefNull:
    case TypeKind::Funcref:
    case TypeKind::Arrayref:
    case TypeKind::Structref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        m_jit.storePair32(src.asGPRlo(), src.asGPRhi(), dst.asAddress());
        break;
    case TypeKind::V128:
        m_jit.storeVector(src.asFPR(), dst.asAddress());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented type kind store.");
    }
}

void BBQJIT::emitMoveMemory(TypeKind type, Location src, Location dst)
{
    ASSERT(dst.isMemory());
    ASSERT(src.isMemory());

    if (src == dst)
        return;

    switch (type) {
    case TypeKind::I32:
        m_jit.transfer32(src.asAddress(), dst.asAddress());
        break;
    case TypeKind::I31ref:
        m_jit.transfer32(src.asAddress(), dst.asAddress());
        m_jit.store32(TrustedImm32(JSValue::Int32Tag), dst.asAddress().withOffset(4));
        break;
    case TypeKind::F32:
        m_jit.transfer32(src.asAddress(), dst.asAddress());
        break;
    case TypeKind::I64:
        m_jit.transfer32(src.asAddress().withOffset(0), dst.asAddress().withOffset(0));
        m_jit.transfer32(src.asAddress().withOffset(4), dst.asAddress().withOffset(4));
        break;
    case TypeKind::F64:
        m_jit.transferDouble(src.asAddress(), dst.asAddress());
        break;
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Ref:
    case TypeKind::RefNull:
    case TypeKind::Funcref:
    case TypeKind::Structref:
    case TypeKind::Arrayref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        m_jit.transfer32(src.asAddress().withOffset(0), dst.asAddress().withOffset(0));
        m_jit.transfer32(src.asAddress().withOffset(4), dst.asAddress().withOffset(4));
        break;
    case TypeKind::V128:
        // All of it is read before any of it is written: the two may overlap by half.
        m_jit.moveVector(src.asAddress(), dst.asAddress(), wasmScratchFPR);
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented type kind move.");
    }
}

void BBQJIT::emitMoveRegister(TypeKind type, Location src, Location dst)
{
    ASSERT(dst.isRegister());
    ASSERT(src.isRegister());

    if (src == dst)
        return;

    switch (type) {
    case TypeKind::I32:
        m_jit.move(src.asGPR(), dst.asGPR());
        break;
    case TypeKind::I31ref:
    case TypeKind::I64:
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Ref:
    case TypeKind::RefNull:
    case TypeKind::Funcref:
    case TypeKind::Arrayref:
    case TypeKind::Structref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        if (dst.asGPRlo() == src.asGPRhi()) {
            if (dst.asGPRhi() == src.asGPRlo()) {
                m_jit.swap(dst.asGPRhi(), dst.asGPRlo());
                break;
            }
            m_jit.move(src.asGPRhi(), dst.asGPRhi());
            m_jit.move(src.asGPRlo(), dst.asGPRlo());
            break;
        }
        m_jit.move(src.asGPRlo(), dst.asGPRlo());
        m_jit.move(src.asGPRhi(), dst.asGPRhi());
        break;
    case TypeKind::F32:
    case TypeKind::F64:
        m_jit.moveDouble(src.asFPR(), dst.asFPR());
        break;
    case TypeKind::V128:
        m_jit.moveVector(src.asFPR(), dst.asFPR());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented type kind move.");
    }
}

void BBQJIT::emitLoad(TypeKind type, Location src, Location dst)
{
    ASSERT(dst.isRegister());
    ASSERT(src.isMemory());

    switch (type) {
    case TypeKind::I32:
        m_jit.load32(src.asAddress(), dst.asGPR());
        break;
    case TypeKind::I31ref:
    case TypeKind::I64:
        m_jit.loadPair32Aligned(src.asAddress(), dst.asGPRlo(), dst.asGPRhi());
        break;
    case TypeKind::F32:
        m_jit.loadFloat(src.asAddress(), dst.asFPR());
        break;
    case TypeKind::F64:
        m_jit.loadDouble(src.asAddress(), dst.asFPR());
        break;
    case TypeKind::Ref:
    case TypeKind::RefNull:
    case TypeKind::Exnref:
    case TypeKind::Externref:
    case TypeKind::Funcref:
    case TypeKind::Arrayref:
    case TypeKind::Structref:
    case TypeKind::Eqref:
    case TypeKind::Anyref:
    case TypeKind::Noexnref:
    case TypeKind::Noneref:
    case TypeKind::Nofuncref:
    case TypeKind::Noexternref:
        m_jit.loadPair32Aligned(src.asAddress(), dst.asGPRlo(), dst.asGPRhi());
        break;
    case TypeKind::V128:
        m_jit.loadVector(src.asAddress(), dst.asFPR());
        break;
    default:
        RELEASE_ASSERT_NOT_REACHED_WITH_MESSAGE("Unimplemented type kind load.");
    }
}

[[nodiscard]] PartialResult BBQJIT::addCallRef(unsigned callProfileIndex, const RTT& signature, ArgumentList& args, ResultList& results, CallType callType)
{
    emitIncrementCallProfileCount(callProfileIndex);
    Value callee = args.takeLast();
    ASSERT(signature.argumentCount() == args.size());

    CallInformation callInfo = wasmCallingConvention().callInformationFor(signature, CallRole::Caller);
    Checked<int32_t> calleeStackSize = WTF::roundUpToMultipleOf<stackAlignmentBytes()>(callInfo.headerAndArgumentStackSizeInBytes);
    m_maxCalleeStackSizeForValidation = std::max<uint32_t>(calleeStackSize, m_maxCalleeStackSizeForValidation);
    ASSERT(static_cast<uint32_t>(alignedFrameSize(m_maxCalleeStackSizeForValidation + m_frameSizeForValidation)) <= m_frameSize);

    GPRReg importableFunction = GPRInfo::nonPreservedNonArgumentGPR1;
    {
        clobber(importableFunction);
        ScratchScope<0, 0> importableFunctionScope(*this, importableFunction);
        static_assert(GPRInfo::nonPreservedNonArgumentGPR0 == wasmScratchGPR);
        {
            ScratchScope<2, 0> otherScratch(*this);

            Location calleeLocation;
            if (callee.isConst()) {
                ASSERT(callee.asI64() == JSValue::encode(jsNull()));
                // This is going to throw anyway. It's suboptimial but probably won't happen in practice anyway.
                emitMoveConst(callee, calleeLocation = Location::fromGPR2(otherScratch.gpr(1), otherScratch.gpr(0)));
            } else
                calleeLocation = loadIfNecessary(callee);
            consume(callee);
            emitThrowOnNullReference(ExceptionType::NullReference, calleeLocation);

            GPRReg calleePtr = calleeLocation.asGPRlo();
            m_jit.addPtr(TrustedImm32(WebAssemblyFunctionBase::offsetOfImportableFunction()), calleePtr, importableFunction);
        }
    }

    if (callType == CallType::Call)
        emitIndirectCall("CallRef", callProfileIndex, callee, importableFunction, signature, args, results);
    else
        emitIndirectTailCall("ReturnCallRef", callee, importableFunction, signature, args);
    return { };
}

} } } // namespace JSC::Wasm::BBQJITImpl

#endif // USE(JSVALUE32_64)
#endif // ENABLE(WEBASSEMBLY_BBQJIT)

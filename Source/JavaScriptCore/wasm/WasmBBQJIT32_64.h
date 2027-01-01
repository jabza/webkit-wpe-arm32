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

#pragma once

#if ENABLE(WEBASSEMBLY_BBQJIT)
#if USE(JSVALUE32_64)

#include "WasmBBQJIT.h"
#include "WasmCallingConvention.h"
#include "WasmCompilationContext.h"
#include "WasmExceptionType.h"
#include "WasmFunctionParser.h"
#include "WasmLimits.h"
#include "js/JSWebAssemblyInstance.h"
#include <wtf/CheckedArithmetic.h>
#include <wtf/Scope.h>

namespace JSC { namespace Wasm { namespace BBQJITImpl {

template<typename Functor>
auto BBQJIT::emitCheckAndPrepareAndMaterializePointerApply(Value pointer, uint64_t uoffset, uint32_t sizeOfOperation, uint8_t memoryIndex, Functor&& functor) -> decltype(auto)
{
    // Options turn off memory64 and the signaling memory on 32-bit.
    RELEASE_ASSERT(!m_info.memory(memoryIndex).isMemory64());
    ASSERT(m_mode == MemoryMode::BoundsChecking);
    ASSERT(uoffset <= std::numeric_limits<uint32_t>::max());

    uint64_t boundary = static_cast<uint64_t>(sizeOfOperation) + uoffset - 1;

    // There are no pinned memory registers on 32-bit, so every memory is loaded from the instance.
    ScratchScope<2, 0> memoryScratches(*this);
    GPRReg baseRegister = memoryScratches.gpr(0);
    GPRReg boundsCheckingSizeRegister = memoryScratches.gpr(1);
    loadWebAssemblyMemory(memoryIndex, baseRegister, boundsCheckingSizeRegister);

    if (boundary > std::numeric_limits<uint32_t>::max()) {
        recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.jump());
        return functor(CCallHelpers::Address(baseRegister, 0));
    }

    if (pointer.isConst()) {
        uint64_t constantPointer = static_cast<uint32_t>(pointer.asI32());
        if (constantPointer + boundary > std::numeric_limits<uint32_t>::max()) {
            recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.jump());
            return functor(CCallHelpers::Address(baseRegister, 0));
        }

        m_jit.move(TrustedImm32(static_cast<uint32_t>(constantPointer + boundary)), wasmScratchGPR);
        recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.branchPtr(RelationalCondition::AboveOrEqual, wasmScratchGPR, boundsCheckingSizeRegister));

        uint64_t finalOffset = constantPointer + uoffset;
        if (isValidAddressOffset(finalOffset))
            return functor(CCallHelpers::Address(baseRegister, static_cast<int32_t>(finalOffset)));
        m_jit.add32(TrustedImm32(static_cast<uint32_t>(finalOffset)), baseRegister, wasmScratchGPR);
        return functor(Address(wasmScratchGPR));
    }

    Location pointerLocation = loadIfNecessary(pointer);
    ASSERT(pointerLocation.isGPR());
    GPRReg pointerReg = pointerLocation.asGPR();

    // Regardless of the memory's kind, we must check that no memory access exceeds the current memory size.
    if (boundary) {
        // The sum can pass 4 GiB, which 32 bits don't hold: a carry is out of bounds too.
        recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.branchAdd32(ResultCondition::Carry, pointerReg, TrustedImm32(static_cast<uint32_t>(boundary)), wasmScratchGPR));
        recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.branchPtr(RelationalCondition::AboveOrEqual, wasmScratchGPR, boundsCheckingSizeRegister));
    } else
        recordJumpToThrowException(ExceptionType::OutOfBoundsMemoryAccess, m_jit.branchPtr(RelationalCondition::AboveOrEqual, pointerReg, boundsCheckingSizeRegister));

    m_jit.add32(pointerReg, baseRegister, wasmScratchGPR);
    if (isValidAddressOffset(uoffset))
        return functor(Address(wasmScratchGPR, static_cast<int32_t>(uoffset)));

    m_jit.add32(TrustedImm32(static_cast<uint32_t>(uoffset)), wasmScratchGPR);
    return functor(Address(wasmScratchGPR));
}

#define PREPARE_FOR_MOD_OR_DIV

template<typename IntType, bool IsMod>
void BBQJIT::emitModOrDiv(Value& lhs, Location lhsLocation, Value& rhs, Location rhsLocation, Value& result, Location)
{
    static_assert(sizeof(IntType) == 4 || sizeof(IntType) == 8);

    constexpr bool isSigned = std::is_signed<IntType>();
    constexpr bool is32 = sizeof(IntType) == 4;

    TypeKind argType, returnType;
    if constexpr (is32)
        argType = returnType = TypeKind::I32;
    else
        argType = returnType = TypeKind::I64;

    IntType (*modOrDiv)(IntType, IntType);
    if constexpr (IsMod) {
        if constexpr (is32) {
            if constexpr (isSigned)
                modOrDiv = Math::i32_rem_s;
            else
                modOrDiv = Math::i32_rem_u;
        } else {
            if constexpr (isSigned)
                modOrDiv = Math::i64_rem_s;
            else
                modOrDiv = Math::i64_rem_u;
        }
    } else {
        if constexpr (is32) {
            if constexpr (isSigned)
                modOrDiv = Math::i32_div_s;
            else
                modOrDiv = Math::i32_div_u;
        } else {
            if constexpr (isSigned)
                modOrDiv = Math::i64_div_s;
            else
                modOrDiv = Math::i64_div_u;
        }
    }

    if (lhs.isConst() || rhs.isConst()) {
        auto& constantLocation = ImmHelpers::immLocation(lhsLocation, rhsLocation);
        if constexpr (is32)
            constantLocation = Location::fromGPR(wasmScratchGPR);
        else
            constantLocation = Location::fromGPR2(wasmScratchGPR2, wasmScratchGPR);
        emitMoveConst(ImmHelpers::imm(lhs, rhs), constantLocation);
    }

    bool needsZeroCheck = [&] {
        if constexpr (is32)
            return !(rhs.isConst() && rhs.asI32());
        else
            return !(rhs.isConst() && rhs.asI64());
    }();

    if (needsZeroCheck) {
        if constexpr (is32)
            recordJumpToThrowException(ExceptionType::DivisionByZero, m_jit.branchTest32(ResultCondition::Zero, rhsLocation.asGPR()));
        else {
            auto loNotZero = m_jit.branchTest32(ResultCondition::NonZero, rhsLocation.asGPRlo());
            recordJumpToThrowException(ExceptionType::DivisionByZero, m_jit.branchTest32(ResultCondition::Zero, rhsLocation.asGPRhi()));
            loNotZero.link(&m_jit);
        }
    }

    if constexpr (!IsMod) {
        if constexpr (isSigned) {
            bool needsOverflowCheck = [&] {
                if constexpr (is32) {
                    if (rhs.isConst() && rhs.asI32() != -1)
                        return false;
                    if (lhs.isConst() && lhs.asI32() != std::numeric_limits<int32_t>::min())
                        return false;
                } else {
                    if (rhs.isConst() && rhs.asI64() != -1)
                        return false;
                    if (lhs.isConst() && lhs.asI64() != std::numeric_limits<int64_t>::min())
                        return false;
                }

                return true;
            }();

            if (needsOverflowCheck) {
                if constexpr (is32) {
                    auto rhsIsOk = m_jit.branch32(RelationalCondition::NotEqual, rhsLocation.asGPR(), TrustedImm32(-1));
                    recordJumpToThrowException(ExceptionType::IntegerOverflow, m_jit.branch32(RelationalCondition::Equal, lhsLocation.asGPR(), TrustedImm32(std::numeric_limits<int32_t>::min())));
                    rhsIsOk.link(&m_jit);
                } else {
                    auto rhsLoIsOk = m_jit.branch32(RelationalCondition::NotEqual, rhsLocation.asGPRlo(), TrustedImm32(-1));
                    auto rhsHiIsOk = m_jit.branch32(RelationalCondition::NotEqual, rhsLocation.asGPRhi(), TrustedImm32(-1));

                    auto lhsLoIsOk = m_jit.branchTest32(ResultCondition::NonZero, lhsLocation.asGPRlo());
                    recordJumpToThrowException(ExceptionType::IntegerOverflow, m_jit.branch32(RelationalCondition::Equal, lhsLocation.asGPRhi(), TrustedImm32(std::numeric_limits<int32_t>::min())));

                    rhsLoIsOk.link(&m_jit);
                    rhsHiIsOk.link(&m_jit);
                    lhsLoIsOk.link(&m_jit);
                }
            }
        }
    }

    // A constant goes as itself, not as the scratch registers it's in: the arguments may need those to get past each other.
    auto lhsArg = lhs.isConst() ? lhs : Value::pinned(argType, lhsLocation);
    auto rhsArg = rhs.isConst() ? rhs : Value::pinned(argType, rhsLocation);
    consume(result);
    emitCCall(modOrDiv, std::array { lhsArg, rhsArg }, result);
}

#define PREPARE_FOR_SHIFT

#if ENABLE(WEBASSEMBLY_SIMD)
// The same for vectors. Their places on the stack are only aligned to 8 bytes, so one can lie across two others or across its own target,
// and cover two doubles. Then all vectors go as two doubles each, those in registers too, and no move waits for two others.
template<size_t N, typename OverflowHandler>
void BBQJIT::splitVectorsIfTheyOverlapByHalf(Vector<Value, N, OverflowHandler>& srcVector, Vector<Location, N, OverflowHandler>& dstVector)
{
    size_t size = srcVector.size();
    auto isVector = [&](size_t i) {
        return !srcVector[i].isConst() && srcVector[i].type() == TypeKind::V128;
    };
    auto overlapByHalf = [&] {
        for (size_t i = 0; i < size; ++i) {
            Location src = locationOf(srcVector[i]);
            if (!src.isStack())
                continue;
            for (size_t j = 0; j < size; ++j) {
                if (!dstVector[j].isStack() || (!isVector(i) && !isVector(j)))
                    continue;
                if (src == dstVector[j] && isVector(i) && isVector(j))
                    continue;
                if (Location::rangesOverlap(src, srcVector[i].size(), dstVector[j], srcVector[j].size()))
                    return true;
            }
        }
        return false;
    };
    if (!overlapByHalf())
        return;

    auto half = [](Location location, bool high) {
        if (location.isFPR())
            return Location::fromFPR(high ? MacroAssembler::vectorHighHalf(location.asFPR()) : MacroAssembler::vectorLowHalf(location.asFPR()));
        return Location::fromStack(location.asStackOffset() + (high ? static_cast<int32_t>(sizeof(double)) : 0));
    };
    for (size_t i = 0; i < size; ++i) {
        if (!isVector(i))
            continue;
        Location src = locationOf(srcVector[i]);
        Location dst = dstVector[i];
        srcVector[i] = Value::pinned(TypeKind::F64, half(src, false));
        dstVector[i] = half(dst, false);
        srcVector.append(Value::pinned(TypeKind::F64, half(src, true)));
        dstVector.append(half(dst, true));
    }
}
#endif

template<size_t N, typename OverflowHandler>
void BBQJIT::emitShuffleMove(Vector<Value, N, OverflowHandler>& srcVector, Vector<Location, N, OverflowHandler>& dstVector, Vector<ShuffleStatus, N, OverflowHandler>& statusVector, unsigned index)
{
    Location srcLocation = locationOf(srcVector[index]);
    Location dst = dstVector[index];
    if (srcLocation == dst)
        return; // Easily eliminate redundant moves here.

    uint32_t dstSize = srcVector[index].size();
    statusVector[index] = ShuffleStatus::BeingMoved;
    for (unsigned i = 0; i < srcVector.size(); i ++) {
        // This check should handle constants too - constants always have location None, and no
        // dst should ever be a constant. But we assume that's asserted in the caller.
        auto aliasesDst = [&] (Location loc, uint32_t size) -> bool {
            if (loc.isGPR()) {
                if (dst.isGPR2())
                    return loc.asGPR() == dst.asGPRhi() || loc.asGPR() == dst.asGPRlo();
            } else if (loc.isGPR2()) {
                if (dst.isGPR())
                    return loc.asGPRhi() == dst.asGPR() || loc.asGPRlo() == dst.asGPR();
                if (dst.isGPR2()) {
                    return loc.asGPRhi() == dst.asGPRhi() || loc.asGPRhi() == dst.asGPRlo()
                        || loc.asGPRlo() == dst.asGPRhi() || loc.asGPRlo() == dst.asGPRlo();
                }
            }
            return Location::rangesOverlap(loc, size, dst, dstSize);
        };
        if (aliasesDst(locationOf(srcVector[i]), srcVector[i].size())) {
            switch (statusVector[i]) {
            case ShuffleStatus::ToMove:
                emitShuffleMove(srcVector, dstVector, statusVector, i);
                break;
            case ShuffleStatus::BeingMoved: {
                Location temp;
                if (srcVector[i].isFloat())
                    temp = Location::fromFPR(wasmScratchFPR);
                else if (typeNeedsGPR2(srcVector[i].type()))
                    temp = Location::fromGPR2(wasmScratchGPR2, wasmScratchGPR);
                else
                    temp = Location::fromGPR(wasmScratchGPR);
                emitMove(srcVector[i], temp);
                srcVector[i] = Value::pinned(srcVector[i].type(), temp);
                break;
            }
            case ShuffleStatus::Moved:
                break;
            }
        }
    }
    Value src = srcVector[index];
    auto isParkedAsideOfVector = [&](Value value) {
        return !value.isConst() && (value.type() == TypeKind::V128 || src.type() == TypeKind::V128) && locationOf(value) == Location::fromFPR(wasmScratchFPR);
    };
    if (!src.isConst() && (src.type() == TypeKind::F64 || src.type() == TypeKind::V128) && locationOf(src).isMemory() && dst.isMemory() && std::ranges::any_of(srcVector, isParkedAsideOfVector)) {
        // From memory to memory a vector goes by way of wasmScratchFPR and a double by way of fpTempRegister, which is the upper half of
        // wasmScratchFPR as a vector. Here a value waits in there.
        for (uint32_t offset = 0; offset < src.size(); offset += sizeof(int32_t))
            m_jit.transfer32(locationOf(src).asAddress().withOffset(offset), dst.asAddress().withOffset(offset));
    } else
        emitMove(src, dst);
    statusVector[index] = ShuffleStatus::Moved;
}

template<typename Func>
void BBQJIT::emitCCall(Func function, std::span<const Value> arguments)
{
    // Currently, we assume the Wasm calling convention is the same as the C calling convention
    Vector<Type, 16> resultTypes;
    auto argumentTypes = WTF::map<16>(arguments, [](auto& value) {
        return Type { value.type(), 0u };
    });
    Ref<const RTT> functionRTT = TypeInformation::rttForFunction(resultTypes, argumentTypes);
    CallInformation callInfo = cCallingConventionArmThumb2().callInformationFor(functionRTT.get(), CallRole::Caller);
    Checked<int32_t> calleeStackSize = WTF::roundUpToMultipleOf<stackAlignmentBytes()>(callInfo.headerAndArgumentStackSizeInBytes);
    m_maxCalleeStackSizeForValidation = std::max<uint32_t>(calleeStackSize, m_maxCalleeStackSizeForValidation);
    ASSERT(static_cast<uint32_t>(alignedFrameSize(m_maxCalleeStackSizeForValidation + m_frameSizeForValidation)) <= m_frameSize);

    // Prepare wasm operation calls.
    m_jit.prepareWasmCallOperation(GPRInfo::wasmContextInstancePointer);

    // Preserve caller-saved registers and other info
    prepareForExceptions();
    saveValuesAcrossCallAndPassArguments(arguments, callInfo, functionRTT.get());

    // Materialize address of native function and call register
    void* taggedFunctionPtr = tagCFunctionPtr<void*, OperationPtrTag>(function);
    m_jit.move(TrustedImmPtr(std::bit_cast<uintptr_t>(taggedFunctionPtr)), wasmScratchGPR);
    m_jit.call(wasmScratchGPR, OperationPtrTag);
}

template<typename Func>
void BBQJIT::emitCCall(Func function, std::span<const Value> arguments, Value& result)
{
    ASSERT(result.isTemp());

    // Currently, we assume the Wasm calling convention is the same as the C calling convention
    Vector<Type, 16> resultTypes = { Type { result.type(), 0u } };
    auto argumentTypes = WTF::map<16>(arguments, [](auto& value) {
        return Type { value.type(), 0u };
    });

    Ref<const RTT> functionRTT = TypeInformation::rttForFunction(resultTypes, argumentTypes);
    CallInformation callInfo = cCallingConventionArmThumb2().callInformationFor(functionRTT.get(), CallRole::Caller);
    Checked<int32_t> calleeStackSize = WTF::roundUpToMultipleOf<stackAlignmentBytes()>(callInfo.headerAndArgumentStackSizeInBytes);
    m_maxCalleeStackSizeForValidation = std::max<uint32_t>(calleeStackSize, m_maxCalleeStackSizeForValidation);
    ASSERT(static_cast<uint32_t>(alignedFrameSize(m_maxCalleeStackSizeForValidation + m_frameSizeForValidation)) <= m_frameSize);

    // Prepare wasm operation calls.
    m_jit.prepareWasmCallOperation(GPRInfo::wasmContextInstancePointer);

    // Preserve caller-saved registers and other info
    prepareForExceptions();
    saveValuesAcrossCallAndPassArguments(arguments, callInfo, functionRTT.get());

    // Materialize address of native function and call register
    void* taggedFunctionPtr = tagCFunctionPtr<void*, OperationPtrTag>(function);
    m_jit.move(TrustedImmPtr(std::bit_cast<uintptr_t>(taggedFunctionPtr)), wasmScratchGPR);
    m_jit.call(wasmScratchGPR, OperationPtrTag);

    Location resultLocation;
    switch (result.type()) {
    case TypeKind::I32:
        resultLocation = Location::fromGPR(GPRInfo::returnValueGPR);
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
        resultLocation = Location::fromGPR2(GPRInfo::returnValueGPR2, GPRInfo::returnValueGPR);
        ASSERT(validGPRs().contains(GPRInfo::returnValueGPR, IgnoreVectors));
        break;
    }
    case TypeKind::F32:
    case TypeKind::F64: {
        resultLocation = Location::fromFPR(FPRInfo::returnValueFPR);
        ASSERT(validFPRs().contains(FPRInfo::returnValueFPR, Width::Width128));
        break;
    }
    case TypeKind::V128: {
        resultLocation = Location::fromFPR(FPRInfo::returnValueFPR);
        ASSERT(validFPRs().contains(FPRInfo::returnValueFPR, Width::Width128));
        break;
    }
    case TypeKind::Void:
        RELEASE_ASSERT_NOT_REACHED();
        break;
    }

    RegisterBinding currentBinding;
    if (resultLocation.isGPR())
        currentBinding = bindingFor(resultLocation.asGPR());
    else if (resultLocation.isFPR())
        currentBinding = bindingFor(resultLocation.asFPR());
    else if (resultLocation.isGPR2())
        currentBinding = bindingFor(resultLocation.asGPRhi());
    RELEASE_ASSERT(!currentBinding.isScratch());

    bind(result, resultLocation);
}

} } } // namespace JSC::Wasm::BBQJITImpl

#endif // USE(JSVALUE32_64)
#endif // ENABLE(WEBASSEMBLY_BBQJIT)

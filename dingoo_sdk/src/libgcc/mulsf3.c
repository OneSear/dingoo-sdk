//===-- lib/mulsf3.c - Single-precision multiplication ------------*- C -*-===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is dual licensed under the MIT and the University of Illinois Open
// Source Licenses. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//
//
// This file implements single-precision soft-float multiplication
// with the IEEE-754 default rounding (to nearest, ties to even).
//
//===----------------------------------------------------------------------===//

#define SINGLE_PRECISION
#include "fp_mul_impl.inc"

ARM_EABI_FNALIAS(fmul, mulsf3)

// Called by __mulsf3() in mips32_float.S for the uncommon cases.
COMPILER_RT_ABI fp_t __mulsf3_ieee(fp_t a, fp_t b) {
    return __mulXf3__(a, b);
}

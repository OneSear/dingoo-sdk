//===-- lib/extendsfdf2.c - single -> double conversion -----------*- C -*-===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is dual licensed under the MIT and the University of Illinois Open
// Source Licenses. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//
//

#define SRC_SINGLE
#define DST_DOUBLE
#include "fp_extend_impl.inc"

ARM_EABI_FNALIAS(f2d, extendsfdf2)

// Called by __extendsfdf2() in mips32_float_double.S for the uncommon cases.
COMPILER_RT_ABI double __extendsfdf2_ieee(float a) {
    return __extendXfYf2__(a);
}

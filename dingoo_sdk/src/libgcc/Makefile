# Floating point routines that follow IEEE 754, and divisions of 64-bit integers. They take the place of the slower ones in
# the libgcc.a of the compiler, so that applications have nothing to change. mips32_*.S does the work. It leaves the rare
# cases (denormals, infinities, NaN, overflows) to compiler-rt 3.9, from the LLVM project (see LICENSE.TXT).
# bswap.c, clrsb.c, floatundi.c and sync.c add the functions that this libgcc.a lacks: those that a newer compiler calls in
# an application, and the __sync functions that this one calls.

# Define the applications properties here:

LIB_NAME = gcc

# Define the compiler settings here:

CC        = mipsel-linux-gcc
AR        = mipsel-linux-ar

W_OPTS    = -Wall -Wextra -fomit-frame-pointer -msoft-float -fno-exceptions
CC_OPTS   = -G0 -O2 -std=gnu99 -mips32 -mno-abicalls -fno-pic $(W_OPTS) -D_YUGA_LITTLE_ENDIAN=1 -D_YUGA_BIG_ENDIAN=0 -c

LIB_PATH  = $(DINGOO_SDK)/lib

OBJS = adddf3.o addsf3.o divdf3.o divsf3.o extendsfdf2.o muldf3.o mulsf3.o negdf2.o negsf2.o truncdfsf2.o \
	mips32_divdi3.o mips32_double.o mips32_double_compare.o mips32_double_div.o mips32_double_int.o \
	mips32_float.o mips32_float_compare.o mips32_float_div.o mips32_float_double.o mips32_float_int.o \
	bswap.o clrsb.o floatundi.o sync.o

# Objects of the original library that define the same functions.
OLD_OBJS = $(foreach OP, addsub mul div compare eq ne gt ge lt le unord negate, _$(OP)_sf.o _$(OP)_df.o) \
	_si_to_sf.o _si_to_df.o _usi_to_sf.o _usi_to_df.o _sf_to_si.o _df_to_si.o _fixunssfsi.o _fixunsdfsi.o \
	_sf_to_df.o _df_to_sf.o _udivdi3.o _umoddi3.o _divdi3.o _moddi3.o

# Compile rules.

.PHONY : all

all : $(LIB_PATH)/lib$(LIB_NAME).a

$(LIB_PATH)/lib$(LIB_NAME).a: $(OBJS)
	rm -f $@
	cp $(MIPSTOOLS)/lib/gcc/mipsel-linux/*/lib$(LIB_NAME).a $@
	chmod u+w $@
	$(AR) d $@ $(OLD_OBJS)
	$(AR) rs $@ $(OBJS)

%.o : %.c
	$(CC) $(CC_OPTS) -o $@ $<

%.o : %.S
	$(CC) $(CC_OPTS) -o $@ $<

# An application only takes the __sync functions that it calls.
sync.o : CC_OPTS += -ffunction-sections



# Clean rules

.PHONY : clean

clean :
	rm -f $(OBJS)
	rm -f $(LIB_PATH)/lib$(LIB_NAME).a



# Header rules

.PHONY: headers

headers:

# Floating point routines that follow IEEE 754. They take the place of the slower ones in the libgcc.a of the compiler, so
# that applications have nothing to change. They come from compiler-rt 3.9, from the LLVM project (see LICENSE.TXT), except
# additions, subtractions and multiplications: mips32_*.S makes them, and leaves the rare cases to compiler-rt.

# Define the applications properties here:

LIB_NAME = gcc

# Define the compiler settings here:

CC        = mipsel-linux-gcc
AR        = mipsel-linux-ar

W_OPTS    = -Wall -Wextra -fomit-frame-pointer -msoft-float -fno-exceptions
CC_OPTS   = -G0 -O2 -std=gnu99 -mips32 -mno-abicalls -fno-pic $(W_OPTS) -D_YUGA_LITTLE_ENDIAN=1 -D_YUGA_BIG_ENDIAN=0 -c

LIB_PATH  = $(DINGOO_SDK)/lib

OBJS = adddf3.o addsf3.o comparedf2.o comparesf2.o divdf3.o divsf3.o extendsfdf2.o fixdfsi.o fixsfsi.o \
	floatsidf.o floatsisf.o mips32_double.o mips32_float.o muldf3.o mulsf3.o negdf2.o negsf2.o truncdfsf2.o

# Objects of the original library that define the same functions.
OLD_OBJS = $(foreach OP, addsub mul div compare eq ne gt ge lt le unord negate, _$(OP)_sf.o _$(OP)_df.o) \
	_si_to_sf.o _si_to_df.o _sf_to_si.o _df_to_si.o _sf_to_df.o _df_to_sf.o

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



# Clean rules

.PHONY : clean

clean :
	rm -f $(OBJS)
	rm -f $(LIB_PATH)/lib$(LIB_NAME).a



# Header rules

.PHONY: headers

headers:

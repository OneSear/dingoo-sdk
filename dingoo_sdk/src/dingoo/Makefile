# What links the applications to the firmware: dingoo.S has the functions of the firmware, start.c has the ones that the
# firmware calls, and dingoo.xn is the script for the linker. dingoo-large.xn is made from it.



# Define the compiler settings here:

CC        = mipsel-linux-gcc
LD        = mipsel-linux-ld

CC_OPTS   = -G0 -O2 -mips32 -mno-abicalls -fno-pic -Wall -Wextra -fomit-frame-pointer -msoft-float -fno-builtin -c

LIB_PATH  = $(DINGOO_SDK)/lib

OBJ       = dingoo.o start.o



# Compile rules.

.PHONY : all

all : $(LIB_PATH)/dingoo.o $(LIB_PATH)/dingoo.xn $(LIB_PATH)/dingoo-large.xn $(LIB_PATH)/small-data.specs

$(LIB_PATH)/dingoo.o : $(OBJ)
	$(LD) -r -o $@ $(OBJ)

$(LIB_PATH)/dingoo.xn : dingoo.xn
	cp -f dingoo.xn $@

# For the applications which need more than 6 MB for their code and their variables: they have 9.25 MB with this script.
# Nothing else uses the memory from 0x806C0000 to 0x80A00000. See doc/dingoo_coding.htm.
$(LIB_PATH)/dingoo-large.xn : dingoo.xn
	sed "s/dingoo 0x80A00000/dingoo 0x806C0000/" dingoo.xn > $@

# For the applications which use the register gp: the compiler of the toolchain doesn't give the option -G to its first
# stage without it. See doc/small-data.txt.
$(LIB_PATH)/small-data.specs : small-data.specs
	cp -f small-data.specs $@

%.o : %.S
	$(CC) $(CC_OPTS) -o $@ $<

%.o : %.c
	$(CC) $(CC_OPTS) -o $@ $<



# Clean rules

.PHONY : clean

clean :
	rm -f $(OBJ) $(LIB_PATH)/dingoo.o $(LIB_PATH)/dingoo.xn $(LIB_PATH)/dingoo-large.xn $(LIB_PATH)/small-data.specs



# Header rules

.PHONY: headers

headers:

# What links the applications to the firmware: dingoo.S has the functions of the firmware, start.c has the ones that the
# firmware calls, and dingoo.xn is the script for the linker.



# Define the compiler settings here:

CC        = mipsel-linux-gcc
LD        = mipsel-linux-ld

CC_OPTS   = -G0 -O2 -mips32 -mno-abicalls -fno-pic -Wall -Wextra -fomit-frame-pointer -msoft-float -fno-builtin -c

LIB_PATH  = $(DINGOO_SDK)/lib

OBJ       = dingoo.o start.o



# Compile rules.

.PHONY : all

all : $(LIB_PATH)/dingoo.o $(LIB_PATH)/dingoo.xn

$(LIB_PATH)/dingoo.o : $(OBJ)
	$(LD) -r -o $@ $(OBJ)

$(LIB_PATH)/dingoo.xn : dingoo.xn
	cp -f dingoo.xn $@

%.o : %.S
	$(CC) $(CC_OPTS) -o $@ $<

%.o : %.c
	$(CC) $(CC_OPTS) -o $@ $<



# Clean rules

.PHONY : clean

clean :
	rm -f $(OBJ) $(LIB_PATH)/dingoo.o $(LIB_PATH)/dingoo.xn



# Header rules

.PHONY: headers

headers:

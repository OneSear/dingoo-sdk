ENTRY(_start)
OUTPUT_FORMAT("elf32-tradlittlemips")
PHDRS { text PT_LOAD FLAGS(7); }
SECTIONS
{
  . = DEFINED(_origin) ? _origin : 0x00400000;
  .text : { *(.text*) *(.rodata*) *(.data*) *(.eh_frame*) *(.gcc_except_table*) *(.ctors*) *(.dtors*) *(.sdata*) *(.lit8) *(.lit4) } :text
  . = ALIGN(32);
  .bss : { *(.sbss*) *(.scommon) *(.bss*) *(COMMON) } :text
  _end = .;
  /DISCARD/ : { *(.reginfo) *(.pdr) *(.comment) *(.mdebug*) *(.note*) }
}

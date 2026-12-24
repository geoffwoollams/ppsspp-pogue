OUTPUT_ARCH(mips)
ENTRY(start)
PHDRS { all PT_LOAD FLAGS(7); }
SECTIONS
{
  . = 0x08804000;
  .text : { *(.text.start) *(.text*) *(.stubs) } :all
  .rodata.sceModuleInfo : { *(.rodata.sceModuleInfo) }
  .lib.stub : { libraries = .; *(.lib.stub) libraries_end = .; }
  .rodata : { *(.rodata.numbers) *(.rodata*) }
  .data : { *(.data*) *(.sdata*) }
  .bss : { *(.bss*) *(.sbss*) *(COMMON) }
  /DISCARD/ : { *(.reginfo) *(.MIPS*) *(.comment) *(.pdr) *(.note*) *(.gnu*) *(.eh_frame*) *(.mdebug*) }
}

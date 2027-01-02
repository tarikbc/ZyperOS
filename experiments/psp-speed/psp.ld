ENTRY(_start)
PHDRS { all PT_LOAD FLAGS(7); }
SECTIONS {
	. = 0x08804000;
	.text : { *(.text .text.*) } :all
	.sceStub.text : { *(.sceStub.text) } :all
	__stub_start = .;
	.lib.stub : { KEEP(*(.lib.stub)) } :all
	__stub_end = .;
	.rodata.sceModuleInfo : { KEEP(*(.rodata.sceModuleInfo)) } :all
	.rodata : { *(.rodata.nid) *(.rodata .rodata.*) } :all
	.data : { *(.data .data.*) } :all
	.bss : { *(.bss .bss.* COMMON) } :all
	/DISCARD/ : { *(.reginfo) *(.MIPS.*) *(.pdr) *(.comment) *(.gnu.*) *(.mdebug*) }
}

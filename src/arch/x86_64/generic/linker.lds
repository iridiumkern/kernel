OUTPUT_FORMAT(elf64-x86-64)
ENTRY(kentry)

PHDRS {
	limine_requests PT_LOAD;
	text PT_LOAD;
	rodata PT_LOAD;
	data PT_LOAD;
	dynamic PT_DYNAMIC;
}

SECTIONS {
	. = 0xffffffff80000000;

	__kernel_start = .;

	.limine_requests : {
		__limine_requests_start = .;
		KEEP(*(.limine_requests_start))
		KEEP(*(.limine_requests))
		KEEP(*(.limine_requests_end))
		__limine_requests_end = .;
	} :limine_requests

	. = ALIGN(CONSTANT(MAXPAGESIZE));

	.text : {
		__text_start = .;
		*(.text .text.*)
		__text_end = .;
	} :text

	. = ALIGN(CONSTANT(MAXPAGESIZE));

	.rodata : {
		__rodata_start = .;
		*(.rodata .rodata.*)
		__rodata_end = .;
	} :rodata

	.note.gnu.build-id : {
		*(.note.gnu.build-id)
	} :rodata

	. = ALIGN(CONSTANT(MAXPAGESIZE));

	.data : {
		__data_start = .;
		*(.data .data.*)
		*(.data.rel.ro .data.rel.ro.*)
		__data_end = .;
	} :data

	.dynamic : {
		*(.dynamic)
	} :data :dynamic

	.bss : {
		__bss_start = .;
		*(.bss .bss.*)
		*(COMMON)
		__bss_end = .;
	} :data

	__kernel_end = .;

	/DISCARD/ : {
		*(.eh_frame*)
		*(.note .note.*)
	}
}
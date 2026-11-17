#include <asm/biosdef.h>
#include <csr.h>
// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc
// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50202000
// BIOS function entry (jump here to use BIOS APIs)
.equ bios_func_entry, 0x50150000
// app address
.equ app,0x502001f6

.text
.global main

main:
	// fence on all memory and I/O
	fence
    // a0 is mhartid
	bnez a0, secondary

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	li t0, bios_func_entry
	la a0, msg
	li a7,9
	jalr ra, 0(t0)
	

	
	// TODO: [p1-task4] load task-related arguments and pass them to kernel
	li t0, bios_func_entry

	li a0, kernel

	li t0, os_size_loc
    lhu s0, 0(t0)
    addi s0, s0, 511
    srli s0, s0, 9
	li s1, kernel
	li s2, 1
	li s3, bios_func_entry

read_kernel:
	li t1, 64
	bgeu t1, s0, read_kernel_chunk
	mv t2, t1
	j read_kernel_call

read_kernel_chunk:
        mv t2, s0

read_kernel_call:
	mv a0, s1
	mv s4, t2
	mv a1, s4
	mv a2, s2
	li a7, BIOS_SDREAD
	jalr ra, 0(s3)
	sub s0, s0, s4
	slli t3, s4, 9
	add s1, s1, t3
	add s2, s2, s4
	bnez s0, read_kernel


	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	li t0,kernel
	jr t0
	/************************************************************/
secondary:
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */
	csrw CSR_SIE, zero
	li   t0, SR_SIE
	csrc CSR_SSTATUS, t0

	li   t0, SIP_SSIP
    csrc CSR_SIP, t0

	li t0,kernel
	csrw CSR_STVEC,t0

	li   t0, SIE_SSIE
    csrs CSR_SIE, t0
    li   t0, SR_SIE
    csrs CSR_SSTATUS, t0


wait_for_wakeup:
	wfi
	j wait_for_wakeup

	/************************************************************/
// while(1) --> stop here
stop:
	j stop
	nop

.data

msg: .string "It's WangJunfeng's bootloader...\n\r"


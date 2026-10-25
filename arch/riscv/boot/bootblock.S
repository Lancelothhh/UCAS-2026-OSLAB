#include <asm/biosdef.h>
#include <csr.h>
// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc
// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50201000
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

	li t1, os_size_loc
	lhu a1, 0(t1)
	addi a1,a1,511
	li t2,512
	divu a1,a1,t2	 

	li a2,1

	li a7,BIOS_SDREAD

	jalr ra,0(t0)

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

	li t0,0x50201000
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


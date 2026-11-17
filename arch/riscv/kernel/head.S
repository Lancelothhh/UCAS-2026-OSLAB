/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK0		0xffffffc050500000
#define KERNEL_STACK1		0xffffffc0504ff000

.section ".entry_function","ax"
ENTRY(_start)
  fence
	csrr t0, CSR_MHARTID
  bnez t0, secondary


  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

  /* TODO: [p1-task2] clear BSS for flat non-ELF images */
  la t0,__bss_start
  la t1,__BSS_END__

clear_bss:
  bgeu t0,t1,clear_bss_done
  sb zero,0(t0)
  addi t0,t0,1
  j clear_bss

  /* TODO: [p1-task2] setup C environment */
clear_bss_done:
  li sp,KERNEL_STACK0
  j main

secondary:
  li sp,KERNEL_STACK1
  csrc CSR_SIP, SIP_SSIP
  j secondary_main


loop:
  wfi
  j loop

END(_start)

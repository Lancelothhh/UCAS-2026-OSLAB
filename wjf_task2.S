
.global main
main:

// TODO: [p0-task1] Add your code here!
    li t0,1 #t0=data
    li t1,0#t1=total

loop:
    mv a0,t0
    jal ra,det_prime

    add t1,t1,a0
    addi t0,t0,1
    li t2,200
    ble t0,t2,loop

stop:
    j stop
    nop

det_prime:
    li t3,2#t3辅助
    blt a0,t3,not_prime

    beq a0,t3,is_prime

    andi t3,a0,1 
    beqz t3,not_prime

    li t3,3

det_loop:
    mul t4,t3,t3
    bgt t4,a0,is_prime

    rem t4,a0,t3
    beqz t4,not_prime

    addi t3,t3,2
    j det_loop

is_prime:
    li a0,1
    ret

not_prime:
    li a0,0
    ret 





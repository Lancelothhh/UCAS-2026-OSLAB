.data
result: .word 0

.text
.global main
main:

// TODO: [p0-task1] Add your code here!
    li t0,1//t0:i
    li t1,0//t1:sum
    li t2,50//t2:n

loop:
    bgt t0,t2,end
    add t1,t1,t0
    addi t0,t0,1
    j loop

end:
    la t3,result
    sw t1,0(t3)

stop:
    j stop
    nop

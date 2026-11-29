#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);

int do_net_send(void *txpacket, int length)
{
    if(length<=0) {
        return 0;
    }
    // TODO: [p5-task1] Transmit one network packet via e1000 device
    int ret=0;
    while(1){
        lock_kernel();
        ret=e1000_transmit(txpacket, length);
        if(ret>0) {
            unlock_kernel();
            return ret;
        }
        // TODO: [p5-task3] Enable TXQE interrupt & call do_block_blocked(&current_running->list, &send_block_queue)
        do_scheduler_locked();
    }
}

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens)
{
    // TODO: [p5-task2] Receive one network packet via e1000 device
    uint64_t total_bytes=0;
    for(int i=0;i<pkt_num;i++){
        while(1){
            lock_kernel();
            int ret=e1000_poll((uint8_t *)rxbuffer+total_bytes);
            if(ret>0){
                pkt_lens[i]=ret;
                total_bytes+=ret;
                unlock_kernel();
                break;
            }else{
                do_scheduler_locked();
            }
    // TODO: [p5-task3] Call do_block when there is no packet on the way
        }
    }
    return total_bytes;  // Bytes it has received
}

void net_handle_irq(void)
{
    // TODO: [p5-task4] Handle interrupts from network device
}
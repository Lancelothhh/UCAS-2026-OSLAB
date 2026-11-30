#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>
#include <os/net.h>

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
        e1000_write_reg(e1000, E1000_IMS, E1000_IMS_TXQE);
        do_block_blocked(&current_running->list, &send_block_queue);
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
                e1000_write_reg(e1000,E1000_IMS,E1000_IMS_RXDMT0);
                do_block_blocked(&current_running->list,&recv_block_queue);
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
    lock_kernel();
    uint32_t icr=e1000_read_reg(e1000,E1000_ICR);
    if(icr&E1000_ICR_TXQE){
        e1000_handle_txqe();
    }

    if(icr&E1000_ICR_RXDMT0){
        e1000_handle_rxdmt0();
    }
    unlock_kernel();

}

void e1000_handle_txqe(void){
    list_node_t *node=send_block_queue.next;
    while(node!=&send_block_queue){
        list_node_t *mynode=node->next;
        do_unblock_blocked(node);
        node=mynode;
    }
    e1000_write_reg(e1000,E1000_IMC,E1000_IMC_TXQE);
}

void e1000_handle_rxdmt0(void){
    list_node_t *node=recv_block_queue.next;
    while(node!=&recv_block_queue){
        list_node_t *mynode=node->next;
        do_unblock_blocked(node);
        node=mynode;
    }
    e1000_write_reg(e1000,E1000_IMC,E1000_IMC_RXDMT0);
}
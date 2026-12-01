#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>
#include <os/net.h>

static LIST_HEAD(send_block_queue);

static port_channel_t port_channels[MAX_LISTEN_PORTS];
static uint8_t demux_tmp_buf[RX_PKT_SIZE];

int find_port_channel(int port)
{
    for (int i = 0; i < MAX_LISTEN_PORTS; ++i) {
        if (port_channels[i].port==port && port_channels[i].used==1) {
            return i;
        }
    }
    return -1;
}

int get_or_alloc_port_channel(int port)
{
    int idx=find_port_channel(port);
    if(idx>=0) {
        return idx;
    }
    for(int i=0;i<MAX_LISTEN_PORTS;++i) {
        if(port_channels[i].used==0) {
            port_channels[i].port=port;
            port_channels[i].head=0;
            port_channels[i].used=1;
            port_channels[i].tail=0;
            port_channels[i].count=0;
            port_channels[i].wait_queue.next=&port_channels[i].wait_queue;
            port_channels[i].wait_queue.prev=&port_channels[i].wait_queue;
            return i;
        }
    }
    return -1;
}

int find_tcp_port(const uint8_t *pkt, int len){
    if(len<54){
        return -1;
    }
    uint8_t hign=0;
    uint8_t low=0;
    memcpy(&hign,pkt+36,1);
    memcpy(&low,pkt+37,1);
    uint16_t port=(hign<<8)|low;
    return port;
}

void net_demux_rx(){
    while(1){
        int ret=e1000_poll(demux_tmp_buf);
        if(ret>0){
            int port=find_tcp_port(demux_tmp_buf,ret);
            int idx=-1;
            if(port>0){
                idx=find_port_channel(port);
            }

            if(idx<0){
                idx=find_port_channel(0);
                if(idx<0){
                    continue;
                }
            }



            port_channel_t *channel=&port_channels[idx];
            if(channel->count>=PORT_RX_QUEUE_SIZE){
                continue;
            }
            memcpy(channel->pkts[channel->tail],demux_tmp_buf,ret);
            channel->lens[channel->tail]=ret;
            channel->tail=(channel->tail+1)%PORT_RX_QUEUE_SIZE;
            channel->count++;
            list_node_t *node=channel->wait_queue.next;
            while(node!=&channel->wait_queue){
                list_node_t *mynode=node->next;
                do_unblock_blocked(node);
                node=mynode;
            }
        }else{
            break;
        }
    }
}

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

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens,int port)
{
    // TODO: [p5-task2] Receive one network packet via e1000 device
    lock_kernel();
    int idx=get_or_alloc_port_channel(port);
    if(idx<0){
        unlock_kernel();
        return -1;
    }
    unlock_kernel();
    uint64_t total_bytes=0;
    for(int i=0;i<pkt_num;i++){
        while(1){
            lock_kernel();
            if(port_channels[idx].count==0){
                net_demux_rx();
            }
            if(port_channels[idx].count>0){
                memcpy((char*)(rxbuffer+total_bytes),port_channels[idx].pkts[port_channels[idx].head],port_channels[idx].lens[port_channels[idx].head]);
                pkt_lens[i]=port_channels[idx].lens[port_channels[idx].head];
                total_bytes+=pkt_lens[i];
                port_channels[idx].head=(port_channels[idx].head+1)%PORT_RX_QUEUE_SIZE;
                port_channels[idx].count--;
                unlock_kernel();
                break;
            }else{
                e1000_write_reg(e1000, E1000_IMS, E1000_IMS_RXDMT0);
                do_block_blocked(&current_running->list, &port_channels[idx].wait_queue);
                do_scheduler_locked();
            }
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
    net_demux_rx();
}
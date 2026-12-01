#ifndef __INCLUDE_NET_H__
#define __INCLUDE_NET_H__

#include <os/list.h>
#include <type.h>
#include <e1000.h>

#define PKT_NUM 32

#define ETH_ALEN 6u                 // Length of MAC address
#define ETH_P_IP 0x0800u            // IP protocol
#define MAX_LISTEN_PORTS 4
#define PORT_RX_QUEUE_SIZE 128u
// Ethernet header
struct ethhdr {
    uint8_t ether_dmac[ETH_ALEN];   // destination mac address
    uint8_t ether_smac[ETH_ALEN];   // source mac address
    uint16_t ether_type;            // protocol format
};

typedef struct port_channel{
    int port;
    uint8_t pkts[PORT_RX_QUEUE_SIZE][RX_PKT_SIZE];
    int lens[PORT_RX_QUEUE_SIZE];
    int head;
    int tail;
    int count;
    int used;
    list_head wait_queue;
}port_channel_t;

void net_handle_irq(void);
int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens, int port);
int do_net_send(void *txpacket, int length);
void e1000_handle_txqe(void);
void e1000_handle_rxdmt0(void);

#endif  // !__INCLUDE_NET_H__

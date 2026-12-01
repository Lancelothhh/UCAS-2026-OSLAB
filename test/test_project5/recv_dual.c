#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#define PORT1 50001
#define PORT2 58688

#define MAX_BATCH 64
#define MAX_PKT_SIZE 256
#define PAYLOAD_OFFSET 54
#define PRINT_PAYLOAD_LIM 48

typedef struct {
    int id;
    int port;
    int print_row;
    int batch;
} worker_arg_t;

static uint8_t recv_buf[2][MAX_BATCH * MAX_PKT_SIZE];
static int recv_lens[2][MAX_BATCH];
static int print_lock;

static uint16_t parse_dport(const uint8_t *pkt, int len)
{
    if (len < PAYLOAD_OFFSET) {
        return 0;
    }
    return (uint16_t)(((uint16_t)pkt[36] << 8) | pkt[37]);
}

static void recv_worker(void *arg)
{
    worker_arg_t *cfg = (worker_arg_t *)arg;
    uint8_t *buf = recv_buf[cfg->id];
    int *lens = recv_lens[cfg->id];
    int iteration = 0;
    int total_pkts = 0;
    int mismatch_cnt = 0;

    sys_mutex_acquire(print_lock);
    sys_move_cursor(0, cfg->print_row);
    printf("[PORT %d] waiting for packets (batch=%d)...                \n",
           cfg->port, cfg->batch);
    sys_mutex_release(print_lock);

    while (1) {
        int bytes = sys_net_recv(buf, cfg->batch, lens, cfg->port);
        if (bytes <= 0) {
            continue;
        }
        iteration++;
        total_pkts += cfg->batch;

        int offset = 0;
        const uint8_t *last_pkt = buf;
        int last_len = 0;
        for (int i = 0; i < cfg->batch; ++i) {
            const uint8_t *pkt = buf + offset;
            if (parse_dport(pkt, lens[i]) != (uint16_t)cfg->port) {
                mismatch_cnt++;
            }
            last_pkt = pkt;
            last_len = lens[i];
            offset += lens[i];
        }

        char payload_str[PRINT_PAYLOAD_LIM + 1];
        int plen = 0;
        if (last_len > PAYLOAD_OFFSET) {
            plen = last_len - PAYLOAD_OFFSET;
            if (plen > PRINT_PAYLOAD_LIM) {
                plen = PRINT_PAYLOAD_LIM;
            }
            for (int i = 0; i < plen; ++i) {
                uint8_t c = last_pkt[PAYLOAD_OFFSET + i];
                payload_str[i] = (c >= 32 && c <= 126) ? (char)c : '.';
            }
        }
        payload_str[plen] = '\0';

        sys_mutex_acquire(print_lock);
        sys_move_cursor(0, cfg->print_row);
        printf("[PORT %d] iter=%d total_pkts=%d last_bytes=%d mismatch=%d   \n",
               cfg->port, iteration, total_pkts, bytes, mismatch_cnt);
        sys_move_cursor(0, cfg->print_row + 1);
        printf("  last pkt: len=%d dport=%d payload: %s                     \n",
               last_len, parse_dport(last_pkt, last_len), payload_str);
        sys_mutex_release(print_lock);
    }
}

int main(int argc, char *argv[])
{
    int batch = 16;
    for (int i = 1; i < argc; ++i) {
        if (strncmp(argv[i], "-n", 2) == 0) {
            int val = atoi(argv[i] + 2);
            if (val > 0 && val <= MAX_BATCH) {
                batch = val;
            }
        }
    }

    print_lock = sys_mutex_init(50001);

    static worker_arg_t args[2];
    args[0].id = 0;
    args[0].port = PORT1;
    args[0].print_row = 1;
    args[0].batch = batch;

    args[1].id = 1;
    args[1].port = PORT2;
    args[1].print_row = 4;
    args[1].batch = batch;

    pthread_t t1, t2;
    pthread_create(&t1, recv_worker, &args[0]);
    pthread_create(&t2, recv_worker, &args[1]);

    pthread_join(t1);
    pthread_join(t2);

    return 0;
}

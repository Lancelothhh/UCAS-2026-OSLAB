#include <assert.h>
#include <stdlib.h>
#include <unistd.h>

#define NUM_SWAP_TESTS 2
#define BUF_LEN 16
#define BARR_KEY 0x5357

int main(int argc,char *argv[])
{
    int print_location=argc==1?3:atoi(argv[1]);
    int handle=sys_barrier_init(BARR_KEY,NUM_SWAP_TESTS);
    assert(handle>=0);

    pid_t pids[NUM_SWAP_TESTS];

    for(int i=0;i<NUM_SWAP_TESTS;i++){
        char buf_location[BUF_LEN];
        char buf_handle[BUF_LEN];
        char buf_id[BUF_LEN];

        assert(itoa(print_location+i,buf_location,BUF_LEN,10)!=-1);
        assert(itoa(handle,buf_handle,BUF_LEN,10)!=-1);
        assert(itoa(i,buf_id,BUF_LEN,10)!=-1);

        char *child_argv[4]={"swap_worker",buf_id,buf_location,buf_handle};
        pids[i]=sys_exec(child_argv[0],4,child_argv);
        assert(pids[i]>0);
    }

    for(int i=0;i<NUM_SWAP_TESTS;i++){
        sys_waitpid(pids[i]);
    }

    sys_move_cursor(0,print_location+2);
    printf("Both swap workers exited");
    sys_barrier_destroy(handle);
    return 0;
}
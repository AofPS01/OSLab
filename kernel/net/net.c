#include <e1000.h>
#include <os/list.h>
#include <os/net.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/string.h>
#include <printk.h>
#include <type.h>

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);

int do_net_send(void *txpacket, int length) {
    // TODO: [p5-task1] Transmit one network packet via e1000 device
    // TODO: [p5-task3] Call do_block when e1000 transmit queue is full
    // TODO: [p5-task4] Enable TXQE interrupt if transmit queue is full
    printl("[do_net_send] length=%d\n", length);
    int tail;
    if (!td_sendable(&tail)) {
        printl("do_net_send: transmit queue full, blocking...\n");
        e1000_write_reg(e1000, E1000_IMS, E1000_IMS_TXQE);
        local_flush_dcache();
        do_block(&current_running->list, &send_block_queue, NULL);
        if (list_empty(&send_block_queue)) {
            printl("send_block_queue is empty\n");
            e1000_write_reg(e1000, E1000_IMC, E1000_IMC_TXQE);
            local_flush_dcache();
        }
    }

    return e1000_transmit(txpacket, length); // Bytes it has transmitted
}

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens) {
    // TODO: [p5-task2] Receive one network packet via e1000 device
    // TODO: [p5-task3] Call do_block when there is no packet on the way
    printl("[do_net_recv] pkt_num=%d\n", pkt_num);
    int ret = 0;
    for (int i = 0; i < pkt_num; i++) {
        int tail;
        if (!rd_recvable(&tail)) {
            do_block(&current_running->list, &recv_block_queue, NULL);
        }
        pkt_lens[i] = e1000_poll(rxbuffer + ret);
        ret += pkt_lens[i];
    }
    return ret; // Bytes it has received
}

void net_handle_irq(void) {
    // TODO: [p5-task4] Handle interrupts from network device
    static int cnt0 = 0, cntsend = 0, cntrecv = 0;
    printk("[in net_handle_irq] (%d)\n", cnt0++);

    int tailsend, tailrecv;
    uint32_t int_cause = e1000_read_reg(e1000, E1000_ICR);

    if (int_cause & E1000_ICR_TXQE) {
        printk("check_net_send (%d)\n", cntsend++);
        if (!list_empty(&send_block_queue)) {
            if (td_sendable(&tailsend)) {
                do_unblock(list_pop(&send_block_queue));
            } else {
                printk("td not sendable!\n");
            }
        }
    }

    if (int_cause & E1000_ICR_RXDMT0) {
        printk("check_net_recv (%d)\n", cntrecv++);
        if (!list_empty(&recv_block_queue)) {
            if (rd_recvable(&tailrecv)) {
                do_unblock(list_pop(&recv_block_queue));
            } else {
                printk("rd not recvable!\n");
            }
        }
    }
}

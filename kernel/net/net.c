#include <e1000.h>
#include <os/list.h>
#include <os/net.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/string.h>
#include <printk.h>
#include <type.h>

#define MAXWAIT 1000
#define UNORDERED_NUM 16
#define BUFSIZE 2048

#define IDLE 0
#define RECVRAW 1
#define PARSEHDR 2
#define RSDREQ 3
#define ACKNOWL 4
#define CPDATA 5
#define CPUDDAT 6 // copy unordered data

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);
static LIST_HEAD(free_pool); // 可用数据包链表
static LIST_HEAD(reorder_list);

typedef struct datnode {
    list_node_t list;
    uint16_t length;
    uint32_t seq;
    uint8_t data[BUFSIZE];
} datnode_t;
uint8_t tmp_buf[BUFSIZE]; // 临时缓冲区，用于接收网卡来的原始数据包
datnode_t node_pool[UNORDERED_NUM];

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
    printl("[in net_handle_irq] (%d)\n", cnt0++);

    int tailsend, tailrecv;
    uint32_t int_cause = e1000_read_reg(e1000, E1000_ICR);

    if (int_cause & E1000_ICR_TXQE) {
        printl("check_net_send (%d)\n", cntsend++);
        if (!list_empty(&send_block_queue)) {
            if (td_sendable(&tailsend)) {
                do_unblock(list_pop(&send_block_queue));
            } else {
                printl("td not sendable!\n");
            }
        }
    }

    if (int_cause & E1000_ICR_RXDMT0) {
        printl("check_net_recv (%d)\n", cntrecv++);
        if (!list_empty(&recv_block_queue)) {
            if (rd_recvable(&tailrecv)) {
                do_unblock(list_pop(&recv_block_queue));
            } else {
                printl("rd not recvable!\n");
            }
        }
    }
}

// [P5-TASK4]
// 本函数一次读取所有小程序发送的数据，直到环形缓冲区空或读取到足够数据为止
int do_net_recv_stream(void *buffer, int *nbytes) {
    const int ackgap = 2; // 连续发出ACK的间隔，固定为2
    int ack_cntnum = 0;   // 何时发ACK的统计数
    int waitcnt = 0;
    int state = IDLE;
    int maxlen = *nbytes;
    *nbytes = 0;
    uint8_t flag;
    uint16_t length;
    uint32_t seq;
    uint32_t expectseq = 0;
    while (1) {
        switch (state) {
        case IDLE: {
            state = RECVRAW;
            break;
        }
        case RECVRAW: {
            if (*nbytes >= maxlen) {
                printl("nbytes is %d", *nbytes);
                return 0; // 读取到足够数据，返回
            }
            int tail;
            if (waitcnt > MAXWAIT || (!rd_recvable(&tail))) {
                // 发一次ACK，索要数据
                sendREPLY(ACK_BIT, expectseq);
                ack_cntnum = 0;
            } else {
                do_sleep(1); // 避免死循环占用CPU
                int pkt_len = e1000_poll(tmp_buf);
                if (pkt_len >= SKIPLEN + sizeof(PTL_HDR))
                    state = PARSEHDR;
            }
            break;
        }
        case PARSEHDR: {
            PTL_HDR *ptl = (PTL_HDR *)(tmp_buf + SKIPLEN);
            if (ptl->protocol != PROTOCOL_MAGIC_NUM) {
                printl("Invalid protocol number: 0x%x\n", ptl->protocol);
                state = RECVRAW;
                break;
            }
            flag = ptl->flag;
            length = ntohs(ptl->length);
            seq = ntohl(ptl->seq);
            printl("Parsed header: flag=0x%x, length=%d(%d), seq=%d(%d)\n", flag, length, ptl->length, seq, ptl->seq);
            if (flag & DAT_BIT) {      // Data packet
                if (seq < expectseq) { // 无论什么情况，只要小于expectseq，就说明是重复包，直接发ACK
                    state = ACKNOWL;
                } else if (seq > expectseq) { // 乱序包/丢包
                    buffer_insert_pkt(seq, length, tmp_buf + SKIPLEN + sizeof(PTL_HDR));
                    state = RSDREQ;
                } else { // seq == expectseq，正常包
                    state = CPDATA;
                }
            } else {
                // Unknown packet type
                state = RECVRAW;
            }
            break;
        }
        case RSDREQ: {
            sendREPLY(RSD_BIT, expectseq);
            waitcnt++;
            ack_cntnum = 0;
            state = RECVRAW;
            break;
        }
        case ACKNOWL: {
            sendREPLY(ACK_BIT, expectseq);
            ack_cntnum = 0;
            state = RECVRAW;
            break;
        }
        case CPDATA: {
            int copylen = (length + *nbytes > maxlen) ? (maxlen - *nbytes) : length;
            memcpy(buffer + (*nbytes), tmp_buf + SKIPLEN + sizeof(PTL_HDR), copylen);
            *nbytes += copylen;
            if (*nbytes >= maxlen) {
                printl("nbytes is %d", *nbytes);
                return 0; // 读取到足够数据，返回
            }
            expectseq += length;
            ack_cntnum++;
            buffer_check_and_deliver(&expectseq, buffer, nbytes, maxlen);
            if (ack_cntnum >= ackgap) {
                state = ACKNOWL;
            } else {
                state = RECVRAW;
            }
            break;
        }
        default: {
            state = IDLE;
        }
        }
    }
}

void init_reorder_buffer() {
    for (int i = 0; i < UNORDERED_NUM; i++) {
        list_add_tail(&node_pool[i].list, &free_pool);
    }
}

int buffer_insert_pkt(uint32_t seq, uint16_t len, uint8_t *src_data) {
    if (list_empty(&free_pool))
        return -1; // 缓冲区满了，丢弃该包

    // 1. 检查是否已经是重复的乱序包
    datnode_t *curr;
    list_for_each_entry(curr, &reorder_list, list) {
        if (curr->seq == seq)
            return 0; // 已存在，不处理
    }

    // 2. 取出一个空闲节点
    datnode_t *new_node = list_entry(free_pool.next, datnode_t, list);
    list_delete(free_pool.next);

    new_node->seq = seq;
    new_node->length = len;
    memcpy(new_node->data, src_data, len);

    // 3. 按 seq 从小到大找到插入位置
    list_node_t *prev = &reorder_list;
    list_for_each_entry(curr, &reorder_list, list) {
        if (seq < curr->seq)
            break;
        prev = &curr->list;
    }
    list_insert(&new_node->list, prev->prev, prev); // 插入到合适的位置
    return 1;
}

// 尝试从链表中取出能接上 expect_seq 的数据
void buffer_check_and_deliver(uint32_t *expect_seq, void *user_buffer, int *total_bytes, int max_len) {
    while (!list_empty(&reorder_list)) {
        datnode_t *first = list_entry(reorder_list.next, datnode_t, list);

        if (first->seq == *expect_seq) {
            // 找到了能接上的包！
            int copylen = (first->length + *total_bytes > max_len) ? (max_len - *total_bytes) : first->length;

            memcpy((uint8_t *)user_buffer + *total_bytes, first->data, copylen);

            *total_bytes += copylen;
            *expect_seq += first->length;

            // 释放节点回到空闲池
            list_delete(&first->list);
            list_add_tail(&first->list, &free_pool);
        } else {
            break; // 链表第一个包都接不上，说明中间还有“洞”
        }
    }
}

void sendREPLY(uint8_t flag, uint32_t needseq) {
    uint8_t packet[SKIPLEN + sizeof(PTL_HDR)];
    memcpy(packet, tmp_buf, SKIPLEN); // 复制以太网/IP/TCP头部
    PTL_HDR *send_ptl = (PTL_HDR *)(packet + SKIPLEN);
    send_ptl->protocol = PROTOCOL_MAGIC_NUM;
    send_ptl->flag = flag;
    send_ptl->length = 0;
    send_ptl->seq = htonl(needseq);
    do_net_send(packet, sizeof(PTL_HDR) + SKIPLEN);
}

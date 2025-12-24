#include <e1000.h>
#include <os/list.h>
#include <os/net.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/string.h>
#include <printk.h>
#include <type.h>

#define RSDMAX 5    // 最大重传等待次数
#define ACKMAX 3    // 最大连续收到ACK等待次数
#define ENDWAIT 100 // 数据传输结束后等待次数

#define IDLE 0
#define RECVRAW 1
#define PARSEHDR 2
#define RSDREQ 3
#define ACKNOWL 4
#define COPYDATA 5
#define FINISH 6

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);
static LIST_HEAD(free_pkt_list);      // 可用数据包链表
static LIST_HEAD(unordered_dat_list); // 已接收且按序排列的数据包链表（中间可能有空洞）

struct dat_node {
    list_node_t list;
    uint8_t *data;
    uint16_t length;
    uint32_t seq;
    int valid;
} dats[128];
uint8_t tmp_buf[2048]; // 临时缓冲区，用于接收网卡来的原始数据包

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
    // init_free_pkt_list();
    int expected_seq = 0; // 期望收到的数据包序号
    int max_len = *nbytes;
    *nbytes = 0;
    int rsd_times = 0;
    int ack_times = 0;
    int wait_end_times = 0;
    int statemachine = 0;
    int len = 0;
    int lastsendseq = 0;
    int tail;
    int wait;
    PTL_HDR *hdr;
    list_node_t *node;
    struct dat_node *datnode;
    while (1) {
        switch (statemachine) {
        case IDLE:                      // 当前可以接收数据包
            if (rd_recvable(&tail)) {   // 网卡有原始包数据
                statemachine = RECVRAW; // 接收原始包
            } else {
                if (rsd_times >= RSDMAX) {
                    statemachine = RSDREQ;
                }
                if (ack_times >= ACKMAX && lastsendseq != expected_seq) {
                    printl("I'll send ACK now, expected_seq=%d, lastsendseq=%d\n", expected_seq, lastsendseq);
                    statemachine = ACKNOWL;
                }
                if (*nbytes >= max_len || wait_end_times >= ENDWAIT) {
                    printl("I'll in finish state\n");
                    statemachine = FINISH;
                }
                ack_times++;
                wait_end_times++;
                // 环形缓冲区无数据，阻塞等待
                // do_block(&current_running->list, &recv_block_queue, NULL);
                // 不需要阻塞了，因为最多只会重复指定次数
            }
            break;
        case RECVRAW:
            len = e1000_poll(tmp_buf);
            if (len >= sizeof(PTL_HDR) + SKIPLEN) {
                statemachine = PARSEHDR; // 解析协议头
            } else {
                // 接收到的包长度不够，继续等待
                statemachine = IDLE;
            }
            break;
        case PARSEHDR:
            hdr = (PTL_HDR *)(tmp_buf + SKIPLEN);
            if (hdr->protocol != PROTOCOL_MAGIC_NUM) {
                printl("Invalid protocol number: 0x%x\n", hdr->protocol);
                statemachine = IDLE;
                break;
            }
            uint16_t data_len = ntohs(hdr->length);
            uint32_t seq = ntohl(hdr->seq);
            printl("Received packet: flag=0x%x, length=%d, seq=%d, expected_seq=%d\n",
                   hdr->flag, data_len, seq, expected_seq);
            if (hdr->flag & DAT_BIT) {
                if (seq < expected_seq) {
                    // 收到重复数据包，发送ACK
                    if (lastsendseq != expected_seq) {
                        printl("Received duplicate packet seq=%d, expected_seq=%d. Sending ACK.\n", seq, expected_seq);
                        statemachine = ACKNOWL;
                    } else {
                        statemachine = IDLE;
                    }
                } else {
                    // 按序收到数据包，拷贝数据到用户缓冲区
                    int copy_len = (data_len < (max_len - seq)) ? data_len : (max_len - seq);
                    memcpy(buffer + seq, tmp_buf + SKIPLEN + sizeof(PTL_HDR), copy_len);
                    if (seq == expected_seq) {
                        *nbytes += copy_len;
                        expected_seq += data_len;
                        ack_times = 0;
                        rsd_times += (rsd_times) ? 1 : 0;
                        wait_end_times = 0;
                    } else {
                        node = list_pop(&free_pkt_list);
                        list_add_tail(node, &unordered_dat_list);
                        datnode = list_entry(node, struct dat_node, list);
                        datnode->data = buffer + seq;
                        datnode->length = copy_len;
                        datnode->seq = seq;
                        datnode->valid = 1;
                        rsd_times++;
                    }
                    if (*nbytes >= max_len) {
                        statemachine = ACKNOWL; // 结束前先发ACK
                    } else {
                        statemachine = IDLE;
                    }
                }
            } else {
                // 非数据包，忽略
                statemachine = IDLE;
            }
            break;
        case RSDREQ:
            sendREPLY(RSD_BIT, expected_seq);
            statemachine = IDLE;
            break;
        case ACKNOWL:
            sendREPLY(ACK_BIT, expected_seq);
            lastsendseq = expected_seq;
            wait_end_times = 0;
            statemachine = IDLE;
            break;
        case FINISH:
            return *nbytes;
            break;
        default:
            statemachine = IDLE;
        }
    }
}

void init_free_pkt_list(void) {
    for (int i = 0; i < PKT_NUM; i++) {
        list_add_tail(&dats[i].list, &free_pkt_list);
        dats[i].data = NULL;
        dats[i].length = 0;
        dats[i].seq = 0;
        dats[i].valid = 0;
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

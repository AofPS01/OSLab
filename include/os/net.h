#ifndef __INCLUDE_NET_H__
#define __INCLUDE_NET_H__

#include <os/list.h>
#include <type.h>

#define PKT_NUM 32

#define ETH_ALEN 6u      // Length of MAC address
#define ETH_P_IP 0x0800u // IP protocol
// Ethernet header
struct ethhdr {
    uint8_t ether_dmac[ETH_ALEN]; // destination mac address
    uint8_t ether_smac[ETH_ALEN]; // source mac address
    uint16_t ether_type;          // protocol format
};

#define SEND_WINDOW 10000      // 10000 bytes
#define RECV_WINDOW (1u << 14) // 16384 bytes
#define SKIPLEN 54u            // Ethernet(14) + IP(20) + TCP(20)
#define PROTOCOL_MAGIC_NUM 0x45u
#define DAT_BIT 1u        // Data Packet
#define RSD_BIT (1u << 1) // Resend Request
#define ACK_BIT (1u << 2) // Acknowledgement
struct protocol0x45 {
    uint8_t protocol;      // should be 0x45
    uint8_t flag;          // DAT_BIT: data packet; RSD_BIT: resend request; ACK_BIT: acknowledgement
    uint16_t length;       // length of data, not including header, count by byte
    uint32_t seq;          // sequence number
} __attribute__((packed)); // 共8字节的报头，保证对齐
typedef struct protocol0x45 PTL_HDR;

void net_handle_irq(void);
int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens);
int do_net_send(void *txpacket, int length);
int do_net_recv_stream(void *buffer, int *nbytes);
void init_reorder_buffer(void);
int buffer_insert_pkt(uint32_t seq, uint16_t len, uint8_t *src_data);
void buffer_check_and_deliver(uint32_t *expect_seq, void *user_buffer, int *total_bytes, int max_len);
void sendREPLY(uint8_t flag, uint32_t needseq);

static inline uint16_t ntohs(uint16_t v) {
    return (uint16_t)((v << 8) | (v >> 8));
}
static inline uint32_t ntohl(uint32_t v) {
    return ((v & 0xff000000u) >> 24) |
           ((v & 0x00ff0000u) >> 8) |
           ((v & 0x0000ff00u) << 8) |
           ((v & 0x000000ffu) << 24);
}
static inline uint16_t htons(uint16_t v) {
    return ntohs(v);
}
static inline uint32_t htonl(uint32_t v) {
    return ntohl(v);
}

#endif // __INCLUDE_NET_H__

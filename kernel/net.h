// Network protocol header definitions and byte-order helpers.

#define ETHADDR_LEN 6

// Ethernet II header (14 bytes)
struct eth {
  uint8 dhost[ETHADDR_LEN]; // 宛先MACアドレス (6バイト)
  uint8 shost[ETHADDR_LEN]; // 送信元MACアドレス (6バイト)
  uint16 type;              // 上位プロトコル種別 (EtherType: 2バイト)
} __attribute__((packed));

#define ETHTYPE_IP  0x0800 // IPv4
#define ETHTYPE_ARP 0x0806 // ARP

#define MAKE_IP_ADDR(a, b, c, d) \
  (((uint32)(a) << 24) | ((uint32)(b) << 16) | ((uint32)(c) << 8) | (uint32)(d))

#define LOCAL_IP   MAKE_IP_ADDR(10, 0, 2, 15)
#define GATEWAY_IP MAKE_IP_ADDR(10, 0, 2, 2)

// ARP header for Ethernet + IPv4 (28 bytes)
struct arp {
  uint16 hrd;               // Hardware type (1 = Ethernet)
  uint16 pro;               // Protocol type (0x0800 = IPv4)
  uint8 hln;                // Hardware address length (6)
  uint8 pln;                // Protocol address length (4)
  uint16 op;                // Operation (1 = Request, 2 = Reply)
  uint8 sha[ETHADDR_LEN];   // Sender MAC address
  uint32 sip;               // Sender IP address
  uint8 tha[ETHADDR_LEN];   // Target MAC address
  uint32 tip;               // Target IP address
} __attribute__((packed));

#define ARP_HRD_ETHER 1
#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY   2

// IPv4 header (20 bytes without options)
struct ip {
  uint8 ip_vhl;  // version << 4 | header length >> 2
  uint8 ip_tos;  // type of service
  uint16 ip_len; // total length
  uint16 ip_id;  // identification
  uint16 ip_off; // fragment offset field
  uint8 ip_ttl;  // time to live
  uint8 ip_p;    // protocol (1=ICMP, 6=TCP, 17=UDP)
  uint16 ip_sum; // checksum
  uint32 ip_src; // source IP address
  uint32 ip_dst; // destination IP address
} __attribute__((packed));

#define IPPROTO_ICMP 1
#define IPPROTO_TCP  6
#define IPPROTO_UDP  17

// UDP header (8 bytes)
struct udp {
  uint16 sport; // source port
  uint16 dport; // destination port
  uint16 ulen;  // length (header + payload)
  uint16 sum;   // checksum
} __attribute__((packed));

// TCP header (20 bytes without options)
struct tcp {
  uint16 sport; // source port
  uint16 dport; // destination port
  uint32 seq;   // sequence number
  uint32 ack;   // acknowledgement number
  uint8 off;    // data offset (upper 4 bits, in 32-bit words)
  uint8 flags;  // control flags (FIN, SYN, RST, PSH, ACK)
  uint16 win;   // window size
  uint16 sum;   // checksum
  uint16 urp;   // urgent pointer
} __attribute__((packed));

#define TCP_FIN 0x01
#define TCP_SYN 0x02
#define TCP_RST 0x04
#define TCP_PSH 0x08
#define TCP_ACK 0x10

// IPv4 pseudo-header used for TCP checksum calculation (12 bytes)
struct tcp_pseudo {
  uint32 src;
  uint32 dst;
  uint8 zero;
  uint8 proto;
  uint16 len;
} __attribute__((packed));

// Network byte order (Big Endian) <-> Host byte order (Little Endian)
static inline uint16
htons(uint16 x)
{
  return (x << 8) | (x >> 8);
}

static inline uint16
ntohs(uint16 x)
{
  return htons(x);
}

static inline uint32
htonl(uint32 x)
{
  return ((x & 0x000000ff) << 24) | ((x & 0x0000ff00) << 8) |
         ((x & 0x00ff0000) >> 8) | ((x & 0xff000000) >> 24);
}

static inline uint32
ntohl(uint32 x)
{
  return htonl(x);
}

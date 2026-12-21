// Network protocol stack: Ethernet, ARP, IPv4, UDP echo, TCP 3-way handshake + echo, and minimal HTTP server.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "net.h"

// Local MAC address (matches e1000_init)
static uint8 local_mac[ETHADDR_LEN] = { 0x52, 0x54, 0x00, 0x12, 0x34, 0x56 };
static uint16 ip_id_counter = 1;

// Standard Internet Checksum (RFC 1071)
static uint16
in_cksum(const void *addr, int len)
{
  const uint8 *p = (const uint8 *)addr;
  uint32 sum = 0;

  while (len > 1) {
    sum += ((uint16)p[0] << 8) | p[1];
    p += 2;
    len -= 2;
  }
  if (len == 1) {
    sum += ((uint16)p[0] << 8);
  }
  while (sum >> 16) {
    sum = (sum & 0xffff) + (sum >> 16);
  }
  return htons((uint16)(~sum));
}

// Compute TCP checksum over IPv4 pseudo-header + TCP header + payload.
static uint16
tcp_cksum(uint32 src_ip_be, uint32 dst_ip_be, const void *tcp_seg, int tcp_len)
{
  struct tcp_pseudo ph;
  ph.src = src_ip_be;
  ph.dst = dst_ip_be;
  ph.zero = 0;
  ph.proto = IPPROTO_TCP;
  ph.len = htons(tcp_len);

  uint32 sum = 0;
  const uint8 *p = (const uint8 *)&ph;
  for (int i = 0; i < (int)sizeof(ph); i += 2)
    sum += ((uint16)p[i] << 8) | p[i + 1];

  p = (const uint8 *)tcp_seg;
  int rem = tcp_len;
  while (rem > 1) {
    sum += ((uint16)p[0] << 8) | p[1];
    p += 2;
    rem -= 2;
  }
  if (rem == 1)
    sum += ((uint16)p[0] << 8);

  while (sum >> 16)
    sum = (sum & 0xffff) + (sum >> 16);

  return htons((uint16)(~sum));
}

// Send a raw Ethernet frame.
int
net_tx_eth(uint8 *dst_mac, uint16 ethtype, char *payload, int plen)
{
  char *buf = kalloc();
  if (!buf)
    return -1;

  struct eth *eth = (struct eth *)buf;
  memmove(eth->dhost, dst_mac, ETHADDR_LEN);
  memmove(eth->shost, local_mac, ETHADDR_LEN);
  eth->type = htons(ethtype);
  if (plen > 0)
    memmove(buf + sizeof(struct eth), payload, plen);

  if (e1000_transmit(buf, sizeof(struct eth) + plen) < 0) {
    kfree(buf);
    return -1;
  }
  return 0;
}

// Send an IPv4 packet wrapped in an Ethernet frame.
static int
net_tx_ip(uint8 *dst_mac, uint32 dst_ip, uint8 proto, char *payload, int plen)
{
  char *buf = kalloc();
  if (!buf)
    return -1;

  struct eth *eth = (struct eth *)buf;
  memmove(eth->dhost, dst_mac, ETHADDR_LEN);
  memmove(eth->shost, local_mac, ETHADDR_LEN);
  eth->type = htons(ETHTYPE_IP);

  struct ip *ip = (struct ip *)(buf + sizeof(struct eth));
  ip->ip_vhl = 0x45; // IPv4, header length = 5 * 4 = 20 bytes
  ip->ip_tos = 0;
  ip->ip_len = htons(sizeof(struct ip) + plen);
  ip->ip_id = htons(ip_id_counter++);
  ip->ip_off = 0;
  ip->ip_ttl = 64;
  ip->ip_p = proto;
  ip->ip_sum = 0;
  ip->ip_src = htonl(LOCAL_IP);
  ip->ip_dst = htonl(dst_ip);
  ip->ip_sum = in_cksum(ip, sizeof(struct ip));

  if (plen > 0)
    memmove((char *)ip + sizeof(struct ip), payload, plen);

  int total_len = sizeof(struct eth) + sizeof(struct ip) + plen;
  if (e1000_transmit(buf, total_len) < 0) {
    kfree(buf);
    return -1;
  }
  return 0;
}

// Handle an incoming ARP packet.
static void
net_rx_arp(char *buf, int len)
{
  if (len < sizeof(struct eth) + sizeof(struct arp))
    return;

  struct arp *arp = (struct arp *)(buf + sizeof(struct eth));
  if (ntohs(arp->hrd) != ARP_HRD_ETHER || ntohs(arp->pro) != ETHTYPE_IP)
    return;

  uint16 op = ntohs(arp->op);
  uint32 sip = ntohl(arp->sip);
  uint32 tip = ntohl(arp->tip);

  if (op == ARP_OP_REQUEST && tip == LOCAL_IP) {
    printk("[arp] RX request: who-has %d.%d.%d.%d? tell %d.%d.%d.%d -> TX reply!\n",
           (tip >> 24) & 0xff, (tip >> 16) & 0xff, (tip >> 8) & 0xff, tip & 0xff,
           (sip >> 24) & 0xff, (sip >> 16) & 0xff, (sip >> 8) & 0xff, sip & 0xff);

    struct arp reply;
    reply.hrd = htons(ARP_HRD_ETHER);
    reply.pro = htons(ETHTYPE_IP);
    reply.hln = ETHADDR_LEN;
    reply.pln = 4;
    reply.op = htons(ARP_OP_REPLY);
    memmove(reply.sha, local_mac, ETHADDR_LEN);
    reply.sip = htonl(LOCAL_IP);
    memmove(reply.tha, arp->sha, ETHADDR_LEN);
    reply.tip = arp->sip;

    net_tx_eth(arp->sha, ETHTYPE_ARP, (char *)&reply, sizeof(reply));
  }
}

// Handle an incoming UDP packet and echo it back on port 2000.
static void
net_rx_udp(struct eth *eth, struct ip *ip, struct udp *udp, int max_len)
{
  if (max_len < (int)sizeof(struct udp))
    return;

  uint16 sport = ntohs(udp->sport);
  uint16 dport = ntohs(udp->dport);
  int plen = ntohs(udp->ulen) - sizeof(struct udp);
  if (plen < 0 || plen > max_len - (int)sizeof(struct udp))
    return;

  char *payload = (char *)udp + sizeof(struct udp);
  char msg[65];
  int mlen = plen > 64 ? 64 : plen;
  memmove(msg, payload, mlen);
  msg[mlen] = '\0';

  printk("[udp] RX port %d -> %d len=%d payload=\"%s\"\n", sport, dport, plen, msg);

  if (dport == 2000) {
    // 送信元へ "xv6-udp-echo: <payload>" をUDPで返信する
    char seg[sizeof(struct udp) + 128];
    int rlen = mlen;
    if (rlen > 100)
      rlen = 100;
    const char *prefix = "xv6-udp-echo: ";
    int preflen = strlen(prefix);

    struct udp *ru = (struct udp *)seg;
    ru->sport = htons(dport);
    ru->dport = htons(sport);
    ru->ulen = htons(sizeof(struct udp) + preflen + rlen);
    ru->sum = 0; // IPv4 UDPではチェックサム0は省略可

    memmove(seg + sizeof(struct udp), prefix, preflen);
    memmove(seg + sizeof(struct udp) + preflen, payload, rlen);

    net_tx_ip(eth->shost, ntohl(ip->ip_src), IPPROTO_UDP, seg,
              sizeof(struct udp) + preflen + rlen);
  }
}

// Send a TCP segment (header + optional payload).
static void
net_tx_tcp(uint8 *dst_mac, uint32 dst_ip, uint16 sport, uint16 dport,
           uint32 seq, uint32 ack, uint8 flags, char *data, int dlen)
{
  char seg[sizeof(struct tcp) + 1024];
  if (dlen > 1024)
    dlen = 1024;

  struct tcp *t = (struct tcp *)seg;
  t->sport = htons(sport);
  t->dport = htons(dport);
  t->seq = htonl(seq);
  t->ack = htonl(ack);
  t->off = (sizeof(struct tcp) / 4) << 4;
  t->flags = flags;
  t->win = htons(4096);
  t->sum = 0;
  t->urp = 0;

  if (dlen > 0)
    memmove(seg + sizeof(struct tcp), data, dlen);

  t->sum = tcp_cksum(htonl(LOCAL_IP), htonl(dst_ip), seg,
                     sizeof(struct tcp) + dlen);

  net_tx_ip(dst_mac, dst_ip, IPPROTO_TCP, seg, sizeof(struct tcp) + dlen);
}

// Simple single-connection TCP state for learning 3-way handshake, echo & HTTP on port 2000.
static uint32 tcp_my_seq = 1000;

static void
net_rx_tcp(struct eth *eth, struct ip *ip, struct tcp *tcp, int max_len)
{
  if (max_len < (int)sizeof(struct tcp))
    return;

  uint16 sport = ntohs(tcp->sport);
  uint16 dport = ntohs(tcp->dport);
  uint32 seq = ntohl(tcp->seq);
  uint32 ack = ntohl(tcp->ack);
  int hdrlen = (tcp->off >> 4) * 4;
  if (hdrlen < (int)sizeof(struct tcp) || hdrlen > max_len)
    return;

  int dlen = max_len - hdrlen;
  char *data = (char *)tcp + hdrlen;
  uint32 src_ip = ntohl(ip->ip_src);

  if (dport != 2000)
    return;

  if (tcp->flags & TCP_SYN) {
    // 3ウェイハンドシェイク 1 -> 2: SYN受信 -> SYN-ACK返信
    tcp_my_seq = 1000;
    printk("[tcp] RX SYN (seq=%u) -> TX SYN-ACK (seq=%u, ack=%u)\n",
           seq, tcp_my_seq, seq + 1);
    net_tx_tcp(eth->shost, src_ip, dport, sport, tcp_my_seq, seq + 1,
               TCP_SYN | TCP_ACK, 0, 0);
    tcp_my_seq += 1;
  } else if (tcp->flags & TCP_FIN) {
    // コネクション切断: FIN受信 -> FIN-ACK返信
    printk("[tcp] RX FIN (seq=%u) -> TX FIN-ACK\n", seq);
    net_tx_tcp(eth->shost, src_ip, dport, sport, tcp_my_seq, seq + 1,
               TCP_FIN | TCP_ACK, 0, 0);
    tcp_my_seq += 1;
  } else if (dlen > 0) {
    // L7: HTTP リクエスト ("GET ...") なら HTML レスポンスを返す
    if (dlen >= 4 && strncmp(data, "GET ", 4) == 0) {
      printk("[http] RX GET request (len=%d) -> TX 200 OK HTML\n", dlen);
      const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=UTF-8\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<!DOCTYPE html><html><head><meta charset=\"UTF-8\">"
        "<title>xv6-riscv Web Server</title></head>"
        "<body style=\"font-family:sans-serif;padding:40px;background:#0f172a;color:#e2e8f0;\">"
        "<h1>Hello from xv6-riscv!</h1>"
        "<p>This page was served directly by your custom L2(Ethernet) / L3(IPv4) / L4(TCP) / L7(HTTP) stack.</p>"
        "</body></html>";
      int rlen = strlen(resp);
      net_tx_tcp(eth->shost, src_ip, dport, sport, tcp_my_seq, seq + dlen,
                 TCP_PSH | TCP_ACK | TCP_FIN, (char *)resp, rlen);
      tcp_my_seq += rlen + 1;
      return;
    }

    // 通常のTCPデータ受信 -> ACK + エコー返信
    char msg[65];
    int mlen = dlen > 64 ? 64 : dlen;
    memmove(msg, data, mlen);
    msg[mlen] = '\0';
    printk("[tcp] RX DATA (seq=%u, len=%d) \"%s\" -> TX echo\n", seq, dlen, msg);

    char reply[128];
    const char *prefix = "xv6-tcp-echo: ";
    int preflen = strlen(prefix);
    int rlen = mlen > 100 ? 100 : mlen;
    memmove(reply, prefix, preflen);
    memmove(reply + preflen, data, rlen);

    net_tx_tcp(eth->shost, src_ip, dport, sport, tcp_my_seq, seq + dlen,
               TCP_PSH | TCP_ACK, reply, preflen + rlen);
    tcp_my_seq += preflen + rlen;
  } else if (tcp->flags & TCP_ACK) {
    printk("[tcp] RX ACK (seq=%u, ack=%u) -> ESTABLISHED!\n", seq, ack);
  }
}

// Called by e1000_recv() when an Ethernet frame arrives.
void
net_rx(char *buf, int len)
{
  if (len < sizeof(struct eth)) {
    kfree(buf);
    return;
  }

  struct eth *eth = (struct eth *)buf;
  uint16 type = ntohs(eth->type);

  if (type == ETHTYPE_ARP) {
    net_rx_arp(buf, len);
  } else if (type == ETHTYPE_IP) {
    if (len >= sizeof(struct eth) + sizeof(struct ip)) {
      struct ip *ip = (struct ip *)(buf + sizeof(struct eth));
      int ihl = (ip->ip_vhl & 0x0f) * 4;
      int ip_total = ntohs(ip->ip_len);
      if (ip_total > len - (int)sizeof(struct eth))
        ip_total = len - sizeof(struct eth);

      if (ip->ip_p == IPPROTO_UDP) {
        struct udp *udp = (struct udp *)((char *)ip + ihl);
        net_rx_udp(eth, ip, udp, ip_total - ihl);
      } else if (ip->ip_p == IPPROTO_TCP) {
        struct tcp *tcp = (struct tcp *)((char *)ip + ihl);
        net_rx_tcp(eth, ip, tcp, ip_total - ihl);
      }
    }
  }

  kfree(buf);
}

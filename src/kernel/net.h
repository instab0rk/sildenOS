/* Network internals. Live programs use the simpler calls in silden.h. */
#ifndef NET_H
#define NET_H
#include "kernel.h"
typedef struct Nic {
    char name[64], kind[24]; u8 mac[6]; void *h;                /* firmware handle it lives on */
    int (*send)(struct Nic *, const u8 *frame, int len);
    int (*recv)(struct Nic *, u8 *frame, int cap);              /* length, or 0 when nothing is waiting */
    int (*alive)(struct Nic *);                                  /* 0 after unplugging */
    int (*link)(struct Nic *);
} Nic;
Nic *nic_find(void);                                             /* first usable adapter, or 0 */
void nic_connect(void);                                          /* let the firmware start its network and USB drivers */
void nic_report(void);                                           /* print what hardware there is */
Nic *nic_wifi(void); Nic *wifi_nic(void); void wifi_tick(void);                       /* wifi.c: the Wi-Fi adapter once it is connected */
u64 rdtsc_(void); void random_bytes(void *p, int n);
extern struct Net { Nic *nic; u8 mac[6]; u32 ip, mask, gw, dns; int state; u64 rx, tx; char why[100]; int manual_dns; } net;  /* state: 0 no adapter, 1 asking for an address, 2 online; addresses in network order */
void net_poll(void); void net_tick(void);
int net_wait(int (*done)(void *), void *arg, int ms);
/* The cable as a second network beside the one that leads to the internet: with an address of our own choice, and nothing there but its own devices ("cable", net.c) */
int net_lan(u32 ip), net_can(u32 ip), lan_wanted(void); u32 net_mine(u32 ip);      /* is it on the cable; can it be reached at all; our own address, as that one sees it */
/* firewall.c */
int fw_out(int proto, u32 dst, const u8 *p, int len); int fw_in(int proto, u32 src, const u8 *p, int len); int fw_ask(int proto, u32 ip, int port, char *why, int n); void fw_stray(int proto, u32 src, int port); void fw_other(void); void fw_arp(u32 ip);
int fw_talk(u32 ip, int port, int ours), fw_home(u32 ip, int port, int ours); void fw_home_end(u32 ip, int port, int ours);
typedef struct Tcp Tcp;
#define IP4(a) (int)((a) & 255), (int)((a) >> 8 & 255), (int)((a) >> 16 & 255), (int)((a) >> 24)
#endif

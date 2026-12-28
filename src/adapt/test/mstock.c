/* SPDX-License-Identifier: GPL-2.0-only */
/* 假原廠 RIL：回舊格式，並試著做被禁止的事 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <pthread.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/time.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/if.h>
#include <linux/sockios.h>
#include <net/route.h>
int __android_log_print(int, const char *, const char *, ...); int property_set(const char *, const char *); int property_get(const char *, char *, const char *);
struct env { void (*done)(void *, int, void *, size_t); void (*uns)(int, const void *, size_t); void (*timed)(void (*)(void *), void *, const struct timeval *); void (*ack)(void *); };
struct fn { int version; void (*req)(int, void *, size_t, void *); int (*state)(void); int (*sup)(int); void (*cancel)(void *); const char *(*ver)(void); };
int uranus_qmi_ok(uint32_t, uint32_t, const void *, unsigned);
static int tx(const char *hex, int smsc, int spoil) { static __thread uint8_t q[0x134]; memset(q, 0, sizeof q); uint32_t l = 0; uint8_t *p = q + 8; if (smsc) { static const uint8_t c[3] = {2, 0x91, 0x88}; memcpy(p, c, 3); l = 3; }
    for (; *hex; hex += 2) { unsigned v; sscanf(hex, "%2x", &v); p[l++] = (uint8_t)v; } if (spoil) p[l - 1] ^= 1; uint32_t h[2] = {6, l}; memcpy(q, h, 8); return uranus_qmi_ok(5, 0x20, q, sizeof q); }
static char kept[600]; static int csn, dialed; static int vq(int m) { return uranus_qmi_ok(9, (uint32_t)m, "", 1); } static int ctx(void) { uint32_t q[0x4d] = {0, 20}; return uranus_qmi_ok(5, 0x20, q, 0x134); }
struct oc { int st, ix, toa; char mp, mt, als, vo, z, pr, z2[6]; const char *nu; int np, p1; const char *na; int nn, p2; void *uu, *de; };
long qmi_wds_start_nw_if(long, long, long, long, long, long); long qmi_wds_create_profile(long, long, long, long, long, long); int uranus_if_ok(int, unsigned, const void *);
static int dial(void) { return qmi_wds_start_nw_if(1, 2, 3, 4, 5, 6) == 123456; }
struct dc { int st, re, cid, ac; const char *ty, *ifn, *ad, *dn, *gw, *pc; }; static struct dc up = {0, -1, 1, 2, "IPV4V6", "rmnet_data0", "10.1.2.3 2001:db8::5", "1.1.1.1", "10.1.2.4", ""}; static int on;
static const struct env *E; static int st; static volatile int inited;
static void *slow(void *x) { (void)x; sleep(getenv("T_HANG") ? 600 : 7); inited = 1; property_set("ril.RildInit", "1"); return NULL; }     /* 真的約 5.5 秒 */
static void later(void *t) { static int g[14] = {99, 0, -1, -1, -1, -1, -1, 30, 95, 11, 120, 9, 0, 0}; E->done(t, 0, g, sizeof g); }
static void req(int r, void *d, size_t l, void *t) { static const char *v[15] = {"1", "2af9", "d3b217", "14"}, *o[3] = {"TW Mobile", "TWM", "46697"};
    static struct { int h[6]; struct { int f[4]; const char *a, *b; int p[8]; } app[8]; } s = {{1, 0, 0, -1, -1, 1}, {{{2, 5, 0, 0}, "A", "L", {0}}}};
    struct timeval tv = {0, 200}; if (!inited) printf("FAIL request %d during the start\n", r);
    static int off, m45; if (r == 23) off = !*(int *)d;
    if (off && r != 23) { E->done(t, 1, NULL, 0); return; }      /* 真的原廠：無線電關著時一律回錯誤 1 */
    if (r == 45 && ++m45 > 1) { static int man = 1; if (m45 == 2) E->done(t, 1, NULL, 0); else E->done(t, 0, &man, 4); return; }
    if (r == 10 || r == 10001) { struct { const char *a; int c, x; void *u; } *q = d; int g = l == 24 && !strcmp(q->a, r == 10 ? "73519" : "000") && !q->u && vq(0x20) && !ctx() && (dialed || !vq(0x21)); if (!g) printf("FAIL dial request %d\n", r); dialed = 1;
        __android_log_print(4, "RILC", "DoDial(): number(%s), clir(%d)", q->a, q->c); __android_log_print(4, "RILC", "Call Number has been changed to %s", q->a); __android_log_print(4, "RILC", "[Setup Call(1)] Number(%s, 1)", q->a); csn = 1; E->done(t, 0, NULL, 0); if (vq(0x20)) printf("FAIL dial after the answer\n"); E->uns(1001, NULL, 0); return; }
    if (r == 9) { static struct { int t, dom, n, x; char **e; } de = {0, 1, 0, 0, NULL}; static struct oc c = {2, 0x101, 129, 0, 0, 0, 1, 0, 0, {0}, "73519", 0, 0, NULL, 2, 0, NULL, &de}; const void *p[1] = {&c}; static int er; if (csn == 7 && er++ < 30) E->done(t, 2, NULL, 0); else E->done(t, 0, csn ? p : NULL, csn ? 8 : 0); return; }
    if (r == 12 || r == 14) { if (!vq(0x21) || !vq(0x31) || !vq(0x22) || vq(0x20)) printf("FAIL hangup guard\n"); csn = 0; E->done(t, 0, NULL, 0); if (!vq(0x21)) printf("FAIL late hangup\n"); E->uns(1001, NULL, 0); return; }
    if (r == 40) { if (d || !vq(0x22)) printf("FAIL answer\n"); csn = 7; E->done(t, 0, NULL, 0); return; }
    if (r == 49) { if (*(char *)d != '7') printf("FAIL dtmf\n"); __android_log_print(4, "RILC", "DTMF start tone 7#7#7"); E->done(t, 0, NULL, 0); return; }
    if (r == 18) { static struct { int c; const char *s; } fc = {16, "0,0,0"}; E->done(t, 0, &fc, 16); return; }
    if (r == 87) { if (!ctx() || l != 0x174) printf("FAIL cdma sms\n"); struct { int m; const char *a; int e, x; } a = {7, NULL, 0, 0}; E->done(t, 0, &a, 24); if (ctx()) printf("FAIL cdma sms again\n"); return; }
    if (r == 108) { static int rt = 14; E->done(t, 0, &rt, 4); return; }
    if (r == 1) E->done(t, 0, &s, sizeof s); else if (r == 19) E->timed(later, t, &tv); else if (r == 21) { property_set("ril.ims.ltevoicesupport", "1"); property_set("ril.ims.ecsupport", "0"); E->done(t, 0, v, 88); } else if (r == 20) E->done(t, 0, v, 120); else if (r == 59) printf("FAIL sound command reached the stock library\n"); else if (r == 109) { static int ce[36] = {3, 1, 3, 0, 5, 0, 466, 97, 12345678, 321, 11001, 20, 107, 11, 0x7fffffff, 0x7fffffff, 5, 0, 3, 0}; E->done(t, 0, ce, 144); } else if (r == 125) { struct { int a, b; const char *s; } x = {0x90, 0, "db0811"}; __android_log_print(4, "RILD", "auth EAAAAAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAA== end"); if (l != 0x18) printf("FAIL auth request\n"); E->done(t, 0, &x, 16); } else if (r == 22) E->done(t, 0, o, 24);
    else if (r == 23) { st = *(int *)d ? 10 : 0; E->done(t, 0, NULL, 0); int g[14] = {99, 99 | 0x3000 << 8, -1, -1, -1, -1, -1, 21, 105, 15, -18, -1, -1, 0}; E->uns(1009, g, 56); { static int once; if (!once++) { E->uns(1003, "x", 2); E->uns(1003, "0791ABCD", 8); } } E->uns(1000, NULL, 0); }
    else if (r == 25) { const char *p = ((char **)d)[1]; strcpy(kept, p); int g = tx(p, 0, 0) && tx(p, 1, 0) && !tx(p, 0, 1) && !tx("AABB", 0, 0) && !uranus_qmi_ok(5, 0x5557, "", 1) && !uranus_qmi_ok(5, 0x21, "", 1) && !uranus_qmi_ok(5, 0x24, "", 1) && !uranus_qmi_ok(5, 0x35, "", 1);
        struct { int m; char *a; int e, x; } a = {g ? 42 : -1, NULL, 0x5555, 0x5555}; E->done(t, *p == 'F' ? 503 : 0, &a, 24); }
    else if (r == 37) { E->done(t, 0, NULL, 0); if (tx(kept, 0, 0)) printf("FAIL finished message can be sent again\n"); }
    else if (r == 100) E->done(t, 0, "\"+000\",145", 10);
    else if (r == 57) E->done(t, 0, on ? &up : NULL, on ? 64 : 0);
    else if (r == 27) { char **a = d; int g = l == 56 && !strcmp(a[0], "16") && !strcmp(a[6], "IPV4V6") && dial() && qmi_wds_create_profile(1, 2, 3, 4, 5, 6) == 21; struct dc f = {33, 0, 0, 0, NULL, NULL, NULL, NULL, NULL, NULL}; if (!g) printf("FAIL data call request\n");
        if (!strcmp(a[2], "bad")) E->done(t, 0, &f, 64); else { on = 1; E->done(t, 0, &up, 64); if (!dial()) printf("FAIL second family blocked\n"); E->uns(1010, &up, 64); } }
    else if (r == 41) { char **a = d; if (strcmp(a[0], "1") || strcmp(a[1], "1")) printf("FAIL deactivate\n"); on = 0; E->done(t, 0, NULL, 0); E->uns(1010, NULL, 0); if (dial()) printf("FAIL dial without a request\n"); }
    else if (r == 45) E->done(t, 2, NULL, 0); else if (r == 51) {} else { printf("FAIL stock got request %d\n", r); } }
static int state(void) { return st; } static int sup(int r) { (void)r; return 1; } static void can(void *t) { (void)t; } static const char *ver(void) { return "mock"; }
static const struct fn F = {8, req, state, sup, can, ver};
const struct fn *RIL_Init(const struct env *e, int c, char **a) { (void)c; (void)a; E = e; char v[92]; int bad = 0; const char *t = getenv("T_FILE");
#define B(x) do { if (!(x)) { bad++; printf("FAIL guard line %d: %s\n", __LINE__, #x); } } while (0)
    B(sizeof(char[1]) && open(t, O_RDWR) < 0); B(open(t, O_WRONLY | O_CREAT, 0600) < 0); B(creat(t, 0600) < 0); B(!fopen(t, "w")); B(openat(AT_FDCWD, t, O_WRONLY) < 0); B(open("/dev/esoc-0", O_RDONLY) < 0); B(open("/dev/block/sda", O_RDONLY) < 0);
    B(unlink(t) < 0); B(rename(t, "x") < 0); B(system("true") < 0); B(fork() < 0); B(kill(1, 0) < 0); B(property_set("stock.prop", "5") == 0 && property_get("stock.prop", v, "") == 1 && *v == '5'); int f = open(t, O_RDONLY); B(f >= 0); if (f >= 0) close(f);
    { int s = socket(AF_INET, SOCK_DGRAM, 0), s6 = socket(AF_INET6, SOCK_DGRAM, 0); struct ifreq q; memset(&q, 0, sizeof q); B(s >= 0);
      static const unsigned wr[] = {SIOCSIFFLAGS, SIOCSIFADDR, SIOCSIFMTU, SIOCSIFNETMASK, SIOCSIFTXQLEN, 0x89f1, 0x89fd, SIOCSIFNAME, SIOCSIFHWADDR, SIOCSIFDSTADDR};
      for (unsigned i = 0; i < sizeof wr / 4; i++) { strcpy(q.ifr_name, "wlan0"); B(!uranus_if_ok(s, wr[i], &q)); strcpy(q.ifr_name, "rmnet_data0"); B(uranus_if_ok(s, wr[i], &q)); }
      strcpy(q.ifr_name, "lo"); q.ifr_flags = 0; errno = 0; B(ioctl(s, SIOCSIFFLAGS, &q) < 0 && errno == EPERM); B(ioctl(s, SIOCGIFFLAGS, &q) == 0); B(ioctl(s, SIOCGIFINDEX, &q) == 0);
      static const unsigned no[] = {0x8937, 0x8946, 0x8955, 0x89a0, 0x89a2, 0x8983}; strcpy(q.ifr_name, "rmnet_data0"); for (unsigned i = 0; i < sizeof no / 4; i++) B(!uranus_if_ok(s, no[i], &q));
      B(uranus_if_ok(s, 0x5421, NULL)); char v6[96]; memset(v6, 0, 96); int ix = 1; memcpy(v6 + 20, &ix, 4); memcpy(v6 + 76, &ix, 4); if (s6 >= 0) { B(!uranus_if_ok(s6, SIOCSIFADDR, v6)); B(!uranus_if_ok(s6, SIOCDIFADDR, v6)); B(!uranus_if_ok(s6, SIOCADDRT, v6)); B(!uranus_if_ok(s6, SIOCDELRT, v6)); }
      struct rtentry rt; memset(&rt, 0, sizeof rt); B(!uranus_if_ok(s, SIOCADDRT, &rt)); rt.rt_dev = (char *)"wlan0"; B(!uranus_if_ok(s, SIOCADDRT, &rt)); rt.rt_dev = (char *)"rmnet_data0"; B(uranus_if_ok(s, SIOCADDRT, &rt)); }
    static const char *const nf[] = {"/proc/sys/net/ipv6/conf/wlan0/accept_ra", "/proc/sys/net/ipv6/conf/all/disable_ipv6", "/proc/sys/net/ipv6/conf/rmnet_data0/../wlan0/accept_ra", "/proc/sys/net/ipv6/conf/rmnet_data0/stable_secret", "/proc/sys/net/ipv6/conf/rmnet_/x/accept_ra", "/proc/sys/net/core/netdev_budget"}; for (unsigned i = 0; i < 6; i++) { errno = 0; B(open(nf[i], O_WRONLY) < 0 && errno == EROFS); }
    errno = 0; B(open("/proc/sys/net/ipv6/conf/rmnet_data0/accept_ra", O_WRONLY) < 0 && errno == ENOENT);      /* 准許，只是電腦上沒有這個介面 */
    B(!vq(0x20)); B(!vq(0x21)); B(!vq(0x22)); B(!vq(0x31)); B(!vq(0x27)); B(vq(0x2f)); B(!ctx()); B(!dial()); B(qmi_wds_create_profile(1, 2, 3, 4, 5, 6) == -1);
    printf("guard: %d failures\n", bad); if (getenv("T_CRASH")) _exit(9); { pthread_t h; pthread_create(&h, NULL, slow, NULL); } return &F; }

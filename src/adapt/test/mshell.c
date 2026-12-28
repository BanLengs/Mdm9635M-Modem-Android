/* SPDX-License-Identifier: GPL-2.0-only */
/* 假外殼：照 libril_sem.so 的方式登記、送指令、收回答，並跑測試劇本 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <signal.h>
static int sfd = -1; static int snd_open(void) { signal(SIGPIPE, SIG_IGN); struct sockaddr_un a; const char *nm = getenv("T_SND"); memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; strcpy(a.sun_path + 1, nm); sfd = socket(AF_UNIX, SOCK_STREAM, 0); struct timeval tv = {2, 0}; setsockopt(sfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    for (int i = 0; i < 20; i++) { if (!connect(sfd, (struct sockaddr *)&a, (socklen_t)(3 + strlen(nm)))) return 1; usleep(100000); } return 0; }
static int hfd = -1; static void hlp_open(void) { struct sockaddr_un a; const char *nm = getenv("T_HLP"); memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; strcpy(a.sun_path + 1, nm); hfd = socket(AF_UNIX, SOCK_DGRAM, 0); struct timeval tv = {2, 0}; setsockopt(hfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); if (bind(hfd, (struct sockaddr *)&a, (socklen_t)(3 + strlen(nm)))) printf("FAIL helper socket\n"); }
static int hlp(int c, int v) { int m[3]; return recv(hfd, m, sizeof m, 0) == 8 && m[0] == c && m[1] == v; }
static void snd_put(int id, const void *c, int l) { int v[4] = {(int)htonl(12 + (uint32_t)((l + 3) & ~3)), 59, id, l}; char b[64] = {0}; memcpy(b, v, 16); memcpy(b + 16, c, (size_t)l); size_t k = 16 + (size_t)((l + 3) & ~3); if (write(sfd, b, 7) != 7) return; usleep(20000); if (write(sfd, b + 7, k - 7) < 0) return; }
static int snd_get(int *v) { uint32_t l; if (recv(sfd, &l, 4, MSG_WAITALL) != 4) return 0; l = ntohl(l); if (l > 64 || recv(sfd, v, l, MSG_WAITALL) != (ssize_t)l) return 0; return (int)l; }
struct fn { int version; void (*req)(int, void *, size_t, void *); int (*state)(void); int (*sup)(int); void (*cancel)(void *); const char *(*ver)(void); };
static struct fn f; static int bad, n, ans[64], err[64]; static size_t len[64]; static int first[64]; static char txt8[16]; static volatile int vops; static volatile int ev[2000], bars, bar, order;
#define C(e) do { n++; if (!(e)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #e); } } while (0)
int property_set(const char *, const char *);
void RIL_startEventLoop(void) {} void rilc_configure_thread_pool(void) {}
void RIL_register(const struct fn *x) { f = *x; }
void RIL_onRequestComplete(void *t, int e, void *d, size_t l) { int i = (int)(intptr_t)t; __sync_fetch_and_add(&ans[i], 1); err[i] = e; len[i] = l; if (d && l >= 4) memcpy(&first[i], d, 4); if (d && l == 16) { const char *q; memcpy(&q, (char *)d + 8, 8); if (first[i] == 0x90 && q) snprintf(txt8, 16, "%s", q); } if (d && l == 0x470) vops = ((char *)d)[0x438] * 2 + ((char *)d)[0x439] == 2; }
void RIL_onUnsolicitedResponse(int c, const void *d, size_t l) { if (c == 11091) { C(l == 28 && d); bar = ((const int *)d)[5]; order = ev[1009]; __sync_fetch_and_add(&bars, 1); } if (c == 1003) C(l == 8 && !memcmp(d, "0791ABCD", 8)); if (c < 2000) __sync_fetch_and_add(&ev[c], 1); }
static void put(const char *s) { FILE *g = fopen(getenv("T_STATE"), "w"); C(g != NULL); if (g) { fputs(s, g); fclose(g); } }
static int ask(int i, int r, void *d, size_t l) { ans[i] = 0; err[i] = -9; f.req(r, d, l, (void *)(intptr_t)i); for (int k = 0; k < 40 && !ans[i]; k++) usleep(50000); return err[i]; }
static void *many(void *x) { int b = (int)(intptr_t)x; for (int k = 0; k < 300; k++) C(ask(b, 19 + k % 3, NULL, 0) == 0); return NULL; }
void rilc_thread_pool(void) {
    int one = 1, again = !strcmp(getenv("T_MODE"), "again"); setvbuf(stdout, NULL, _IOLBF, 0);
    C(f.version == 12 && f.state() == 1); C(ask(1, 1, NULL, 0) == 1); C(ask(2, 9, NULL, 0) == 1); C(property_set("shell.prop", "1") == 7);      /* 外殼設屬性要到真的 libcutils */
    put("ONLINE\n"); for (int i = 0; i < (again ? 24 : 40) && f.state() == 1; i++) { f.req(1, NULL, 0, (void *)31); usleep(500000); }
    if (getenv("T_HANG")) { C(f.state() == 1); C(ask(1, 1, NULL, 0) == 1); C(ev[1000] == 0); printf("hang: closed\n"); fflush(stdout); _exit(0); }
    if (again) { int q[16]; C(snd_open()); snd_put(4, "\x08\x03\x00\x06\x00\x03", 6); int g = snd_get(q); if (getenv("T_BADUID")) C(!g); else C(g == 16 && q[0] == 0 && q[1] == 4 && q[2] == 1); C(f.state() == 1); C(ask(1, 1, NULL, 0) == 1); C(ev[1000] == 0); printf("again: %d checks, %d failures\n", n, bad); _exit(!!bad); }
    C(f.state() == 0); usleep(300000); C(ev[1000] == 1 && ev[1019] == 1);
    C(ask(1, 1, NULL, 0) == 0 && len[1] == 0x1b8 && first[1] == 1); C(ask(2, 20001, NULL, 0) == 0 && len[2] == 0x278);
    C(ask(3, 19, NULL, 0) == 0 && len[3] == 0x84); C(ask(4, 20, NULL, 0) == 0 && len[4] == 0x460); C(ask(5, 21, NULL, 0) == 0 && len[5] == 0x470); C(ask(6, 22, NULL, 0) == 0 && len[6] == 24);
    C(ask(7, 23, &one, 4) == 0 && f.state() == 10); C(ask(8, 9, NULL, 0) == 0 && len[8] == 0); C(ask(9, 20009, NULL, 0) == 0 && len[9] == 0);
    static const int no[] = {2, 10, 27, 29, 41, 60, 73, 87, 111, 129, 136, 10041, 63, 64, 101, 20113}; for (unsigned i = 0; i < sizeof no / 4; i++) C(ask(10, no[i], &one, 4) == 6);
    const char *sm[2] = {"", "01000481ABCD0000"}; C(ask(12, 25, sm, 16) == 0 && len[12] == 24 && first[12] == 42); C(ask(13, 20025, sm, 16) == 0 && first[13] == 42);
    sm[1] = "FF00"; C(ask(14, 25, sm, 16) == 2); sm[1] = "xyz"; C(ask(15, 25, sm, 16) == 2);      /* 三星錯誤碼改成一般失敗；內容不對不送 */
    int ak[2] = {1, 0}; C(ask(16, 37, ak, 8) == 0 && len[16] == 0); C(ask(17, 100, NULL, 0) == 0 && len[17] == 11);
    { const char *a[19] = {"0", "0", "internet", "", "", "0", "2", "0", "17", "0", "0", "0", NULL, NULL, "1", "3", "1", "", ""}, *w[2] = {"1", "2"};
      C(ask(18, 57, NULL, 0) == 0 && len[18] == 0); C(ask(19, 27, a, 152) == 0 && len[19] == 831240 && first[19] == 0); usleep(100000); C(ev[1010] == 1); C(ask(18, 57, NULL, 0) == 0 && len[18] == 831240);
      a[2] = "bad"; C(ask(19, 27, a, 152) == 0 && first[19] == 33); C(ask(18, 41, w, 16) == 0 && len[18] == 0); usleep(100000); C(ev[1010] == 2); }
    { struct { int t, p; const char *d, *a; } au = {129, 0, "EAAAAAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAA==", "A0000000871004"}; C(ask(17, 125, &au, 0x18) == 0 && len[17] == 16 && first[17] == 0x90 && !strcmp(txt8, "2wgR")); C(vops == 1); }
    {   /* 3G／CDMA 通話 */
        struct { const char *a; int c, x; void *u, *d; } di = {"73519", 0, 0, NULL, NULL}; int ix = 1, e0 = ev[1001]; char sm[0x174] = {0}; struct { const char *a; int z[10]; } em = {"000", {0}}; C(sizeof em == 0x30);
        C(ask(17, 9, NULL, 0) == 0 && len[17] == 0); C(ask(18, 20010, &di, 0x20) == 0 && len[18] == 0); usleep(50000); C(ev[1001] == e0 + 1); C(ask(17, 9, NULL, 0) == 0 && len[17] == 8 && ask(17, 20009, NULL, 0) == 0 && len[17] == 8);
        C(ask(18, 49, "7", 8) == 0); C(ask(18, 12, &ix, 4) == 0); C(ask(17, 9, NULL, 0) == 0 && len[17] == 0); C(ask(18, 18, NULL, 0) == 0 && len[18] == 16 && first[18] == 16); C(ask(18, 10, &di, 0x18) == 0 && ask(18, 14, NULL, 0) == 0); C(ask(18, 205, &em, 0x30) == 0 && ask(18, 14, NULL, 0) == 0);
        C(ask(17, 9, NULL, 0) == 0); C(ask(18, 40, NULL, 0) == 0); int k = 0; while (ask(17, 9, NULL, 0) == 2 && k < 40) k++; C(k == 20 && err[17] == 0 && len[17] == 0);      /* 一直問不到：不可永遠回錯誤 */
        C(ask(18, 14, NULL, 0) == 0); C(ask(17, 9, NULL, 0) == 0); C(ask(18, 87, sm, 0x174) == 0 && len[18] == 24 && first[18] == 7 && ask(18, 20087, sm, 0x174) == 0); C(ask(18, 108, NULL, 0) == 0 && first[18] == 14); }
    C(ask(16, 109, NULL, 0) == 0 && len[16] == 2 * 0x468 && first[16] == 3);
    { int q[16]; C(snd_open()); snd_put(1, "\x08\x05\x00\x06\x02\x5a", 6); C(snd_get(q) == 16 && q[1] == 1 && q[2] == 2);      /* 助手沒開：回失敗，不可當掉 */
      hlp_open(); snd_put(1, "\x08\x05\x00\x06\x02\x5a", 6); C(snd_get(q) == 16 && q[0] == 0 && q[1] == 1 && q[2] == 0 && q[3] == 0); C(hlp(1, 2));
      snd_put(2, "\x08\x03\x00\x06\x00\x03", 6); C(snd_get(q) == 16 && !q[0] && q[1] == 2 && !q[2]); C(hlp(3, 3) && hlp(2, 0));
      snd_put(3, "\x08\x0d\x00\x06\x00\x01", 6); C(snd_get(q) == 16 && q[1] == 3 && q[2] == 0);
      static const char *const no[] = {"\x0f\x03\x00\x06\x00\x03", "\x08\x04\x00\x06\x00\x03", "\x08\x05\x00\x06\x0f\x00", "\x08\x03\x00\x07\x00\x03", "\x08\x03\x00\x06\x04\x03"}; for (int i = 0; i < 5; i++) { snd_put(8 + i, no[i], 6); C(snd_get(q) == 16 && q[1] == 8 + i && q[2] == 2); }
      snd_put(5, "\x08\x0b\x00\x05\x01", 5); C(snd_get(q) == 16 && q[1] == 5 && q[2] == 0); C(hlp(5, 1)); }
    C(ask(11, 45, NULL, 0) == 2);                       /* 假原廠回錯誤，照樣傳回 */
    C(ask(11, 45, NULL, 0) == 1);                       /* 無線電開著時的錯誤 1 不可代答 */
    C(ask(11, 45, NULL, 0) == 0 && len[11] == 4 && first[11] == 1);
    { int z = 0, one1 = 1, e9 = ev[1000]; C(ask(7, 23, &z, 4) == 0 && f.state() == 0);      /* 飛航模式：這四題要正常回答，其他照樣是錯誤 */
      for (int i = 0; i < 3; i++) { first[4] = first[5] = 9; C(ask(4, 20, NULL, 0) == 0 && len[4] == 0x460 && first[4] == 0); C(ask(5, 21, NULL, 0) == 0 && len[5] == 0x470 && first[5] == 0); C(vops == 0); C(ask(6, 22, NULL, 0) == 0 && len[6] == 24); C(ask(11, 45, NULL, 0) == 0 && len[11] == 4 && first[11] == 1); }
      C(ask(17, 9, NULL, 0) == 0 && len[17] == 0);
      C(ask(3, 19, NULL, 0) == 1); C(ask(16, 109, NULL, 0) == 1); C(ask(1, 1, NULL, 0) == 1);
      C(ask(7, 23, &one1, 4) == 0 && f.state() == 10); usleep(200000); C(ev[1000] > e9); C(ask(5, 21, NULL, 0) == 0 && first[5] == 1 && vops == 1); }
    C(bars >= 1 && bar == 3 && order < ev[1009]);       /* 格數有送，而且在訊號之前 */
    C(ev[1009] >= 1 && ev[1003] == 1);                  /* 訊號有傳；正常的簡訊有傳，壞的沒傳 */
    pthread_t t[4]; for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, many, (void *)(intptr_t)(20 + i)); for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    ans[30] = 0; f.req(51, NULL, 0, (void *)30); usleep(200000); C(ans[30] == 0);     /* 假原廠故意不回答 */
    int e0 = ev[1000]; put("OFFLINE\n"); for (int i = 0; i < 12 && f.state() != 1; i++) usleep(500000);
    usleep(300000); C(f.state() == 1 && ev[1000] == e0 + 1 && bar == 0); C(ans[30] == 1 && err[30] == 1); { int q[16]; C(hlp(4, 0)); int big = -1; if (write(sfd, &big, 4) != 4) C(0); C(!snd_get(q)); C(snd_open()); snd_put(6, "\x08\x03\x00\x06\x00\x03", 6); C(snd_get(q) == 16 && q[2] == 1); } C(ask(31, 19, NULL, 0) == 1);
    put("ONLINE\n"); sleep(3); C(f.state() == 1);       /* 這個行程不再載入，接著要自己結束 */
    for (int i = 1; i < 32; i++) C(ans[i] <= 1);
    printf("flow: %d checks, %d failures\n", n, bad); fflush(stdout); if (bad) _exit(1); sleep(30); _exit(7);      /* 7：沒有自己結束 */
}

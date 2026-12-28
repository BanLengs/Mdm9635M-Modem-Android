/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS：自己寫的 QMI 查詢小程式，只讀不改設定。直接走 /dev/mhi_pipe_14（要先停 qmuxd）。不查也不印 IMEI、電話號碼 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif
static int fd; static uint16_t txid = 1;
static void out(const char *f, ...) {
    char b[700]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    puts(b); fflush(stdout);
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_INFO, "uranus_mdm_query", b);
#endif
}
static unsigned g16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void p16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
/* 送出一個要求並等對應的回覆（最多 5 秒）。回傳 TLV 長度，-1 失敗 */
static int req(int svc, int cid, int msg, const uint8_t *tlv, int tl, uint8_t *r, int rmax) {
    uint8_t b[256]; int ctl = svc == 0, h = ctl ? 12 : 13, n = h + tl; unsigned id = txid++;
    if (n > (int)sizeof b) return -1;
    if (ctl) id = (id % 255) + 1;
    b[0] = 1; p16(b + 1, n - 1); b[3] = 0; b[4] = svc; b[5] = cid; b[6] = 0;
    if (ctl) b[7] = id; else p16(b + 7, id);
    p16(b + h - 4, msg); p16(b + h - 2, tl); if (tl) memcpy(b + h, tlv, tl);
    if (write(fd, b, n) != n) { out("write msg 0x%x: %s", msg, strerror(errno)); return -1; }
    static uint8_t in[8192]; static int have = 0; long end = now() + 5000;
    for (;;) {
        while (have >= 6) {
            if (in[0] != 1) { have = 0; break; }
            int len = g16(in + 1) + 1; if (len < 12 || len > (int)sizeof in) { have = 0; break; }
            if (have < len) break;
            uint8_t m[8192]; memcpy(m, in, len); memmove(in, in + len, have - len); have -= len;
            int c2 = m[4] == 0, h2 = c2 ? 12 : 13; if (len < h2) continue;
            unsigned i2 = c2 ? m[7] : g16(m + 7), m2 = g16(m + h2 - 4), l2 = g16(m + h2 - 2);
            int isresp = c2 ? (m[6] & 1) : (m[6] & 2);
            if (m[4] != svc || !isresp || i2 != id || (int)m2 != msg || (int)l2 > len - h2 || (int)l2 > rmax) continue;
            memcpy(r, m + h2, l2); return l2;
        }
        long left = end - now(); if (left <= 0) { out("msg 0x%x: no answer in 5 s", msg); return -1; }
        struct pollfd p = { fd, POLLIN, 0 }; int k = poll(&p, 1, left);
        if (k < 0 && errno != EINTR) { out("poll: %s", strerror(errno)); return -1; }
        if (k > 0) { int x = read(fd, in + have, sizeof in - have);
            if (x < 0 && errno != EINTR) { out("read: %s", strerror(errno)); return -1; }
            if (x == 0) usleep(20000);
            if (x > 0) have += x; }
    }
}
static const uint8_t *tl(const uint8_t *b, int n, int t, int *l) {
    for (int i = 0; i + 3 <= n;) { int k = g16(b + i + 1); if (i + 3 + k > n) break; if (b[i] == t) { *l = k; return b + i + 3; } i += 3 + k; }
    return NULL;
}
static int good(const char *w, const uint8_t *r, int n) {
    int l; const uint8_t *p; if (n < 0) return 0;
    p = tl(r, n, 2, &l); if (!p || l < 4) { out("%s: bad answer", w); return 0; }
    if (g16(p)) { out("%s: modem error %u", w, g16(p + 2)); return 0; }
    return 1;
}
static int cid_get(int svc) { uint8_t t[4] = { 1, 1, 0, svc }, r[4096]; int l, n = req(0, 0, 0x22, t, 4, r, sizeof r);
    if (!good("client id", r, n)) return -1;
    const uint8_t *p = tl(r, n, 1, &l); return p && l >= 2 && p[0] == svc ? p[1] : -1; }
static void cid_put(int svc, int c) { uint8_t t[5] = { 1, 2, 0, svc, c }, r[4096]; req(0, 0, 0x23, t, 5, r, sizeof r); }
static const char *nm(int s) { switch (s) { case 0: return "CTL"; case 1: return "WDS data"; case 2: return "DMS device"; case 3: return "NAS network"; case 4: return "QOS"; case 5: return "WMS sms";
    case 6: return "PDS gps"; case 7: return "AUTH"; case 9: return "VOICE call"; case 0xb: return "UIM sim"; case 0xc: return "PBM contacts"; case 0x12: return "IMSS volte"; case 0x1a: return "WDA"; case 0x1f: return "IMSP"; case 0x21: return "IMSA"; } return ""; }
int main(int c, char **v) {
    const char *dev = c > 1 ? v[1] : "/dev/mhi_pipe_14"; uint8_t r[4096]; int n, l, id; const uint8_t *p;
    alarm(60);
    fd = open(dev, O_RDWR); if (fd < 0) { out("open %s: %s", dev, strerror(errno)); return 1; }
    out("start %s", dev);
    n = req(0, 0, 0x21, NULL, 0, r, sizeof r);
    if (!good("service list", r, n)) { out("END: QMI channel does not answer"); return 2; }
    p = tl(r, n, 1, &l);
    if (p && l >= 1) for (int i = 0; i < p[0] && 1 + i * 5 + 5 <= l; i++) { const uint8_t *q = p + 1 + i * 5; out("service 0x%02x v%u.%u %s", q[0], g16(q + 1), g16(q + 3), nm(q[0])); }
    if ((id = cid_get(2)) >= 0) {
        n = req(2, id, 0x23, NULL, 0, r, sizeof r); if (good("revision", r, n) && (p = tl(r, n, 1, &l))) out("modem revision: %.*s", l, p);
        n = req(2, id, 0x2d, NULL, 0, r, sizeof r); if (good("mode", r, n) && (p = tl(r, n, 1, &l)) && l >= 1) out("operating mode: %u (0 online, 1 low power, 3 offline)", p[0]);
        cid_put(2, id);
    }
    if ((id = cid_get(0xb)) >= 0) {
        n = req(0xb, id, 0x2f, NULL, 0, r, sizeof r);
        if (good("sim status", r, n) && (p = tl(r, n, 0x10, &l)) && l >= 9) { out("sim slots: %u", p[8]); if (p[8] && l >= 10) out("sim slot 1 state: %u (0 absent, 1 present, 2 error)", p[9]); }
        cid_put(0xb, id);
    }
    if ((id = cid_get(3)) >= 0) {
        n = req(3, id, 0x24, NULL, 0, r, sizeof r);
        if (good("network", r, n) && (p = tl(r, n, 1, &l)) && l >= 1) out("network registration: %u (0 none, 1 registered, 2 searching, 3 denied)", p[0]);
        cid_put(3, id);
    }
    close(fd); out("END: ok"); return 0;
}

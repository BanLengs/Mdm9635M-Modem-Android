/* SPDX-License-Identifier: GPL-2.0-only */
/* 由 mk_guard（adapt 建立時的腳本）從 ril/loadtest.c（第三版，已在 G9250 測過）搬來，加上「誰呼叫的」判斷。 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <ctype.h>
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <net/route.h>
#include <stddef.h>
#include <sys/system_properties.h>
#include <link.h>
#include <android/log.h>
#define X __attribute__((visibility("default")))
#define TAG "uranus_rild"
#define STORE "/data/vendor/uranus_ril/"

/* ---------- 誰呼叫的：只有系統自己的電話外殼和 HIDL 程式庫不受限，其他（原廠 RIL 和它帶進來的）一律受保護 ---------- */
static struct { uintptr_t a, b; } tr[128]; static int tn;
static int trust_cb(struct dl_phdr_info *i, size_t z, void *u) { (void)z; (void)u; const char *n = i->dlpi_name ? i->dlpi_name : "", *b = strrchr(n, '/'); b = b ? b + 1 : n;
    if (strstr(n, "/uranus_ril/") || !(!strcmp(b, "libril_sem.so") || !strcmp(b, "libhidlbase.so") || !strcmp(b, "libutils.so") || !strncmp(b, "android.hardware.radio", 22) || !strncmp(b, "vendor.samsung.hardware.radio", 29))) return 0;
    for (int k = 0; k < i->dlpi_phnum; k++) if (i->dlpi_phdr[k].p_type == PT_LOAD && (i->dlpi_phdr[k].p_flags & PF_X) && tn < 128) { tr[tn].a = i->dlpi_addr + i->dlpi_phdr[k].p_vaddr; tr[tn].b = tr[tn].a + i->dlpi_phdr[k].p_memsz; tn++; }
    return 0; }
static int trusted(void *ra) { uintptr_t p = (uintptr_t)ra; for (int i = 0; i < tn; i++) if (p >= tr[i].a && p < tr[i].b) return 1; return 0; }
#define SYS trusted(__builtin_return_address(0))
static void *libsym(const char *lib, const char *n) { void *h = dlopen(lib, RTLD_NOW); return h ? dlsym(h, n) : NULL; }

/* ---------- 紀錄（遮掉長號碼） ---------- */
static int hexrun(const char *s) { int n = 0; while (isxdigit((unsigned char)s[n])) n++; return n; }
static int b64run(const char *s) { int n = 0, u = 0, l = 0, d = 0, e = 0; for (; isalnum((unsigned char)s[n]) || s[n] == '+' || s[n] == '/' || s[n] == '='; n++) { u |= isupper((unsigned char)s[n]); l |= islower((unsigned char)s[n]); d |= isdigit((unsigned char)s[n]); e |= s[n] == '=' || s[n] == '+'; } return n >= 24 && (e || !l || (u && d)) ? n : 0; }
static void mask(char *b) {
    for (char *p = b; *p;) { int n = b64run(p); if (n) { memset(p, '#', n); p += n; } else p++; }      /* SIM 驗證的 Base64 */
    static const char *const num[] = {"number", "num", "dtmf", "dialed", "digit"};      /* 通話號碼、按鍵：短號碼也不印 */
    for (unsigned i = 0; i < sizeof num / sizeof *num; i++) for (char *c = b; (c = strcasestr(c, num[i]));) { c += strlen(num[i]); char *q = c; while (*q && !strchr("(:=[0123456789", *q) && q - c < 24) q++; if (*q && strchr("(:=[0123456789", *q)) { *q = 0; break; } }
    static const char *const cut[] = {"incoming msg.", "pdu :", "smsc :"};      /* 簡訊內容、號碼：後面全部不印 */
    for (unsigned i = 0; i < sizeof cut / sizeof *cut; i++) { char *c = strstr(b, cut[i]); if (c) c[strlen(cut[i])] = 0; }
    for (char *p = b; *p;) {
        int n = hexrun(p), dig = 0;
        for (int i = 0; i < n; i++) dig += isdigit((unsigned char)p[i]) != 0;
        if (n >= 7 && dig >= 4) { memset(p, '#', n); p += n; continue; }
        if (n == 2 || n == 1) {      /* 一格一格的十六進位傾印：連續 5 組以上 */
            char *q = p; int g = 0;
            for (;;) { int k = hexrun(q); if (k < 1 || k > 2) break; g++; q += k; int s = 0; while (*q == ' ' || *q == ',' || *q == ':' || *q == '-') q++, s++; if (!s) break; if (s > 2) break; }
            if (g >= 5) { for (char *r = p; r < q; r++) if (isxdigit((unsigned char)*r)) *r = '#'; p = q; continue; }
        }
        p += n ? n : 1;
    }
}
static __thread int busy; static int tostdout; static int ready;   /* ready：main 開始以後才啟用保護 */
static void emit(const char *t, char *b) { mask(b); busy++; if (tostdout) fprintf(stderr, "%s: %s\n", t, b); __android_log_write(ANDROID_LOG_INFO, t, b); busy--; }
static void out(const char *f, ...) { char b[900]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); emit(TAG, b); }
static void vlib(const char *t, const char *f, va_list a) { char b[1000]; int n = snprintf(b, sizeof b, "[%s] ", t ? t : "-"); if (n > 60) n = 60; vsnprintf(b + n, sizeof b - n, f, a); emit("uranus_rillib", b); }
static int syslog_(int p, const char *t, const char *f, va_list a) { char b[1000]; vsnprintf(b, sizeof b, f, a); mask(b); return __android_log_write(p, t ? t : "RILD", b); }   /* 外殼的紀錄：也遮掉長號碼 */
X int __android_log_print(int p, const char *t, const char *f, ...) { int y = SYS; va_list a; va_start(a, f); if (y) syslog_(p, t, f, a); else vlib(t, f, a); va_end(a); return 1; }
X int __android_log_buf_print(int id, int p, const char *t, const char *f, ...) { (void)id; int y = SYS; va_list a; va_start(a, f); if (y) syslog_(p, t, f, a); else vlib(t, f, a); va_end(a); return 1; }
static void blocked(const char *w, const char *p) { if (!busy) out("BLOCKED %s %s", w, p ? p : ""); }

/* ---------- 檔案 ---------- */
static int starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }
static const char *dir = "/vendor/lib64/uranus_ril";
static int net_file(const char *p) {      /* 數據機介面自己的 IPv6 設定 */
    static const char pre[] = "/proc/sys/net/ipv6/conf/rmnet_", *const ok[] = {"accept_ra", "accept_ra_defrtr", "autoconf", "accept_dad", "dad_transmits", "disable_ipv6", "forwarding", "mtu", "router_solicitations"};
    if (!starts(p, pre)) return 0;
    p += sizeof pre - 1; while (isalnum((unsigned char)*p) || *p == '_') p++;
    if (*p++ != '/') return 0;
    for (unsigned i = 0; i < sizeof ok / sizeof *ok; i++) if (!strcmp(p, ok[i])) return 1;
    return 0;
}
static const char *where(const char *p, int wr, char *b, size_t n) {   /* 回傳真正要開的路徑；NULL＝擋下 */
    if (!p) return p;
    if (strstr(p, "/../") || starts(p, "/dev/esoc") || starts(p, "/dev/mdm") || starts(p, "/dev/block") || starts(p, "/dev/umts") || starts(p, "/dev/smd")) return NULL;
    if (starts(p, "/data/misc/radio/") || starts(p, "/data/radio") || starts(p, "/data/log") || starts(p, "/data/vendor/")) {
        if (starts(p, STORE)) return p;
        size_t k = (size_t)snprintf(b, n, "%s%s", STORE, p + 1); for (char *q = b + strlen(STORE); *q; q++) if (*q == '/') *q = '_'; return k < n ? b : NULL; }
    if (!wr && starts(p, "/system/etc/data/")) { size_t k = (size_t)snprintf(b, n, "%s/%s", dir, p + 17); return k < n ? b : NULL; }   /* 原廠設定檔放在自己的資料夾 */
    if (!wr || starts(p, "/dev/null") || starts(p, "/dev/socket/") || starts(p, "/dev/log") || starts(p, "/dev/pmsg") || net_file(p)) return p;
    return NULL;
}
static int do_open(const char *p, int fl, int mode, int (*real)(const char *, int, ...), int y) {
    if (y || !ready || busy || (p && starts(p, "/dev/__properties__"))) return real(p, fl, mode);   /* 系統程式庫啟動時、寫紀錄時：不可再寫紀錄，會互等 */
    char b[600]; int wr = (fl & O_ACCMODE) != O_RDONLY || (fl & (O_CREAT | O_TRUNC)); const char *q = where(p, wr, b, sizeof b);
    if (!q) { blocked(wr ? "open for write" : "open", p); errno = EROFS; return -1; }
    int r = real(q, fl, mode), e = errno; if (!busy) out("open %s%s -> %s", p, wr ? " (write)" : "", r < 0 ? strerror(e) : "ok"); errno = e; return r;
}
X int open(const char *p, int fl, ...) { int y = SYS; static int (*r)(const char *, int, ...); if (!r) r = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open");
    int m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, int); va_end(a); } return do_open(p, fl, m, r, y); }
static int open_as(const char *p, int fl, int m, int y) { static int (*r)(const char *, int, ...); if (!r) r = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open"); return do_open(p, fl, m, r, y); }
X int __open_2(const char *p, int fl) { int y = SYS; return open_as(p, fl, 0, y); }
X int creat(const char *p, mode_t m) { int y = SYS; return open_as(p, O_CREAT | O_WRONLY | O_TRUNC, (int)m, y); }
X int openat(int d, const char *p, int fl, ...) { int y = SYS; static int (*r)(int, const char *, int, ...); if (!r) r = (int (*)(int, const char *, int, ...))dlsym(RTLD_NEXT, "openat");
    int m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, int); va_end(a); }
    if (y) return r(d, p, fl, m);
    if (p && *p == '/') return open_as(p, fl, m, 0);
    if ((fl & O_ACCMODE) != O_RDONLY || (fl & O_CREAT)) { blocked("openat for write", p); errno = EROFS; return -1; } return r(d, p, fl, m); }
X FILE *fopen(const char *p, const char *md) { int y = SYS; static FILE *(*r)(const char *, const char *); if (!r) r = (FILE * (*)(const char *, const char *)) dlsym(RTLD_NEXT, "fopen");
    if (y) return r(p, md);
    char b[600]; int wr = strpbrk(md, "wa+") != NULL; const char *q = where(p, wr, b, sizeof b); if (!q) { blocked(wr ? "fopen for write" : "fopen", p); errno = EROFS; return NULL; }
    FILE *f = r(q, md); int e = errno; if (!busy) out("fopen %s%s -> %s", p, wr ? " (write)" : "", f ? "ok" : strerror(e)); errno = e; return f; }
#define DENY(sig, w, p) X int sig { blocked(w, p); errno = EROFS; return -1; }
X int unlink(const char *p) { 
    if (p && starts(p, "/dev/socket/qmux_radio/") && !strstr(p, "..")) return (int)syscall(__NR_unlinkat, AT_FDCWD, p, 0);   /* 自己的 qmux 連線檔 */
    blocked("unlink", p); errno = EROFS; return -1; }
DENY(unlinkat(int d, const char *p, int f), "unlinkat", ((void)d, (void)f, p))
DENY(remove(const char *p), "remove", p)
DENY(rmdir(const char *p), "rmdir", p)
DENY(rename(const char *p, const char *q), "rename", ((void)q, p))
DENY(mkdir(const char *p, mode_t m), "mkdir", ((void)m, p))
DENY(chmod(const char *p, mode_t m), "chmod", ((void)m, p))
DENY(chown(const char *p, uid_t u, gid_t g), "chown", ((void)u, (void)g, p))
DENY(symlink(const char *p, const char *q), "symlink", ((void)q, p))
DENY(link(const char *p, const char *q), "link", ((void)q, p))
DENY(truncate(const char *p, off_t n), "truncate", ((void)n, p))
/* ---------- 執行程式、結束別的程式、重開機 ---------- */
DENY(system(const char *c), "system()", c)
DENY(execv(const char *p, char *const a[]), "exec", ((void)a, p))
DENY(execvp(const char *p, char *const a[]), "exec", ((void)a, p))
DENY(execve(const char *p, char *const a[], char *const e[]), "exec", ((void)a, (void)e, p))
DENY(reboot(int c), "reboot", ((void)c, ""))
X FILE *popen(const char *c, const char *m) { (void)m; blocked("popen", c); errno = EROFS; return NULL; }
X pid_t fork(void) { blocked("fork", ""); errno = EAGAIN; return -1; }
X int kill(pid_t p, int s) { char b[40]; snprintf(b, sizeof b, "pid %d signal %d", p, s); blocked("kill", b); errno = EPERM; return -1; }
/* ---------- 屬性：只存在自己這裡，不改系統；只印名稱 ---------- */
static pthread_mutex_t pm = PTHREAD_MUTEX_INITIALIZER; static struct { char k[96], v[PROP_VALUE_MAX]; } pt[256]; static int pn;
X int property_set(const char *k, const char *v) { if (SYS) { static int (*r)(const char *, const char *); if (!r) r = (int (*)(const char *, const char *))libsym("libcutils.so", "property_set"); return r ? r(k, v) : -1; } pthread_mutex_lock(&pm); int i = 0; while (i < pn && strcmp(pt[i].k, k)) i++;
    if (i == pn && pn < 256) snprintf(pt[pn++].k, 96, "%s", k); if (i < pn) snprintf(pt[i].v, PROP_VALUE_MAX, "%s", v ? v : ""); pthread_mutex_unlock(&pm);
    out("property %s set (kept private, %zu chars)", k, v ? strlen(v) : 0); return 0; }
static int priv_int(const char *k) { int v = -1; pthread_mutex_lock(&pm); for (int i = 0; i < pn; i++) if (!strcmp(pt[i].k, k)) v = atoi(pt[i].v); pthread_mutex_unlock(&pm); return v; }
X int property_get(const char *k, char *v, const char *def) { int y = SYS; pthread_mutex_lock(&pm); int i = y ? pn : 0; while (i < pn && strcmp(pt[i].k, k)) i++; int hit = i < pn; if (hit) strcpy(v, pt[i].v); pthread_mutex_unlock(&pm);
    int n = hit ? (int)strlen(v) : __system_property_get(k, v); if (n <= 0 && def) { n = (int)strnlen(def, PROP_VALUE_MAX - 1); memmove(v, def, n); v[n] = 0; } else if (n <= 0) { n = 0; v[0] = 0; }
    return n; }
X int acquire_wake_lock(int l, const char *id) { if (!SYS) return 0; static int (*r)(int, const char *); if (!r) r = (int (*)(int, const char *))libsym("libhardware_legacy.so", "acquire_wake_lock"); return r ? r(l, id) : -1; }
X int release_wake_lock(const char *id) { if (!SYS) return 0; static int (*r)(const char *); if (!r) r = (int (*)(const char *))libsym("libhardware_legacy.so", "release_wake_lock"); return r ? r(id) : -1; }
/* ---------- 現在系統沒有的舊函式 ---------- */
X uint16_t *strdup8to16(const char *s, size_t *n) { if (!s) return NULL; size_t l = strlen(s), o = 0; uint16_t *r = malloc((l + 1) * 2); if (!r) return NULL; const uint8_t *p = (const uint8_t *)s;
    while (*p) { uint32_t c = *p++; int k = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0; if (k) c &= 0x3f >> k; while (k-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
        if (c > 0xffff) { c -= 0x10000; r[o++] = 0xd800 | c >> 10; r[o++] = 0xdc00 | (c & 0x3ff); } else r[o++] = (uint16_t)c; }
    r[o] = 0; if (n) *n = o; return r; }
/* ---------- QMI：記錄每個指令的編號，擋下設定類 ---------- */
static void *(*real_sym(const char *n))(void) { static void *h; if (!h) h = dlopen("libqcci_legacy.so", RTLD_NOW | RTLD_NOLOAD); return h ? (void *(*)(void))dlsym(h, n) : NULL; }
static struct { void *h; uint32_t s; } qh[64]; static int qn;
static uint32_t svc(void *h) { uint32_t s = 999; pthread_mutex_lock(&pm); for (int i = 0; i < qn; i++) if (qh[i].h == h) s = qh[i].s; pthread_mutex_unlock(&pm); return s; }
static int radio_ok = 1;   /* 由系統的飛航模式決定開關 */
static int (*sms_mine)(const uint8_t *, unsigned);   /* 是不是系統要我們傳的那一則 */
static int (*call_mine)(int);      /* 1 撥號、2 控制通話、3 CDMA 簡訊：系統有沒有要求 */
int uranus_qmi_ok(uint32_t s, uint32_t m, const void *q, unsigned ql) {
    static const uint8_t dms[] = {0, 1, 3, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x2b, 0x2c, 0x2d, 0x2f, 0x30, 0x31, 0x34, 0x3c, 0x3d, 0x40, 0x41, 0x42, 0x43};
    if (s == 2 && m == 0x2e) return radio_ok && q && ql == 4 && (*(const uint32_t *)q == 0 || *(const uint32_t *)q == 1);   /* 0 開、1 關；重設、關機、出廠測試不准 */
    if (s == 2) { for (unsigned i = 0; i < sizeof dms; i++) if (dms[i] == m) return 1; return 0; }           /* DMS 只准讀 */
    if (s == 0x24 || s == 999) return 0;                                                                    /* PDC（設定檔）、不明 */
    if (s == 0x0b) return !(m == 0x22 || m == 0x23 || (m >= 0x25 && m <= 0x29) || m == 0x30);               /* UIM：不寫卡、不碰 PIN */
    if (s == 3) return m != 0x33;                                                                           /* NAS：不改網路偏好 */
    if (s == 1) return m != 0x20;                                                                           /* WDS：不連線上網 */
    if (s == 9 && m == 0x20) return call_mine && call_mine(1);                                              /* VOICE 撥號：只准系統要求的 */
    if (s == 9 && (m == 0x21 || m == 0x22 || m == 0x27 || m == 0x31)) return call_mine && call_mine(2);     /* 掛斷、接聽、閃斷、管理通話：同上 */
    if (s == 5 && m == 0x20 && q && ql == 0x134 && *(const uint32_t *)q == 0 && ((const uint32_t *)q)[1] <= 255 && call_mine && call_mine(3)) return 1;      /* CDMA 簡訊（格式 0）：原廠會重新編碼，不能比對內容 */
    if (s == 5 && m == 0x20) {                                                                              /* WMS 傳送：格式 0／6、長度、內容；只准系統要求的那一則（原廠會自己傳「自動登入」簡訊） */
        uint32_t h[2]; if (!q || ql != 0x134 || !sms_mine) return 0; memcpy(h, q, 8); return (h[0] == 0 || h[0] == 6) && h[1] <= 255 && sms_mine((const uint8_t *)q + 8, h[1]); }
    if (s == 5) { static const uint8_t wms[] = {1, 0x22, 0x32, 0x34, 0x37, 0x3b, 0x3e, 0x45, 0x47, 0x48, 0x4d, 0x5c}; for (unsigned i = 0; i < sizeof wms; i++) if (wms[i] == m) return 1; return 0; }   /* 不寫卡、不刪、不改設定；0x5557 是自動登入 */
    return 1;
}
X int qmi_client_init(const char *c, void *obj, void *cb, void *cd, void **h) { int (*r)(const char *, void *, void *, void *, void **) = (void *)real_sym("qmi_client_init"); if (!r) return -1;
    uint32_t s = obj ? ((uint32_t *)obj)[2] : 999; int e = r(c, obj, cb, cd, h); if (!e) { pthread_mutex_lock(&pm); if (qn < 64) { qh[qn].h = *h; qh[qn++].s = s; } pthread_mutex_unlock(&pm); }
    out("QMI connect service 0x%x on %s -> %d", s, c ? c : "-", e); return e; }
X int qmi_client_send_msg_sync(void *h, unsigned m, void *q, unsigned ql, void *a, unsigned al, unsigned t) { int (*r)(void *, unsigned, void *, unsigned, void *, unsigned, unsigned) = (void *)real_sym("qmi_client_send_msg_sync"); uint32_t s = svc(h);
    if (!r || !uranus_qmi_ok(s, m, q, ql)) { out("BLOCKED QMI service 0x%x message 0x%x, %u bytes", s, m, ql); return -1; }
    int e = r(h, m, q, ql, a, al, t); out("QMI 0x%x/0x%x -> %d", s, m, e); return e; }
X int qmi_client_send_msg_async(void *h, unsigned m, void *q, unsigned ql, void *a, unsigned al, void *cb, void *cd, void *tx) { int (*r)(void *, unsigned, void *, unsigned, void *, unsigned, void *, void *, void *) = (void *)real_sym("qmi_client_send_msg_async"); uint32_t s = svc(h);
    if (!r || !uranus_qmi_ok(s, m, q, ql)) { out("BLOCKED QMI service 0x%x message 0x%x (async), %u bytes", s, m, ql); return -1; }
    int e = r(h, m, q, ql, a, al, cb, cd, tx); out("QMI 0x%x/0x%x async -> %d", s, m, e); return e; }
/* 上網連線：系統要求時才准。參數都在暫存器裡（最多 6 個），原樣轉交給 libqmi.so */
static int (*net_mine)(void);
typedef long (*wdsf)(long, long, long, long, long, long);
#define NETWDS(n) X long n(long a, long b, long c, long d, long e, long f) { static wdsf r; if (!r) { void *h = dlopen("libqmi.so", RTLD_NOW | RTLD_NOLOAD); r = h ? (wdsf)dlsym(h, #n) : NULL; } \
    if (!r || !net_mine || !net_mine()) { out("BLOCKED %s", #n); return -1; } long v = r(a, b, c, d, e, f); out("%s -> %d", #n, (int)v); return v; }
NETWDS(qmi_wds_start_nw_if) NETWDS(qmi_wds_create_profile) NETWDS(qmi_wds_modify_profile)
/* 網路介面：只准改數據機自己的（rmnet…），不准碰 Wi-Fi 等其他介面 */
static int rmnet(const char *n) { return !strncmp(n, "rmnet_", 6); }
static int rmnet_i(int i) { char n[IF_NAMESIZE] = ""; return i > 0 && if_indextoname((unsigned)i, n) && rmnet(n); }
int uranus_if_ok(int fd, unsigned c, const void *p) {
    int dom = 0; socklen_t l = sizeof dom; const char *b = p; int32_t i;
    if ((c & 0xff00) != 0x8900) return 1;
    int set = c == 0x890b || c == 0x890c || c == 0x8914 || c == 0x8916 || c == 0x8918 || c == 0x891a || c == 0x891c || c == 0x891e || c == 0x8922 || c == 0x8923 || c == 0x8924 || c == 0x8936 || c == 0x8943 || (c >= 0x89f0 && c <= 0x89ff);
    static const unsigned short rd[] = {0x8910, 0x8912, 0x8913, 0x8915, 0x8917, 0x8919, 0x891b, 0x891d, 0x8921, 0x8927, 0x8933, 0x8942};      /* 只讀 */
    if (c <= 0x8906) return 1;
    for (unsigned k = 0; k < sizeof rd / sizeof *rd; k++) if (rd[k] == c) return 1;
    if (!set || !p || getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &dom, &l)) return 0;
    if (dom == AF_INET6 && (c == 0x8916 || c == 0x8936)) { memcpy(&i, b + 20, 4); return rmnet_i(i); }                   /* IPv6 位址 */
    if (c == 0x890b || c == 0x890c) { if (dom == AF_INET6) { memcpy(&i, b + 76, 4); return rmnet_i(i); }                  /* 路由 */
        const char *d; memcpy(&d, b + offsetof(struct rtentry, rt_dev), sizeof d); return d && rmnet(d); }
    return rmnet(b);
}
#ifdef __BIONIC__
typedef int icmd;
#else
typedef unsigned long icmd;      /* 電腦測試用 */
#endif
X int ioctl(int fd, icmd c, ...) { static int (*r)(int, icmd, ...); int y = SYS; if (!r) r = (int (*)(int, icmd, ...))dlsym(RTLD_NEXT, "ioctl"); va_list a; va_start(a, c); void *p = va_arg(a, void *); va_end(a);
    if (((unsigned)c & 0xff00) == 0x8900 && !y && ready && !busy && !uranus_if_ok(fd, (unsigned)c, p)) { char t[24]; snprintf(t, sizeof t, "0x%x", (unsigned)c); blocked("network ioctl", t); errno = EPERM; return -1; }
    return r(fd, c, p); }
#define NOWDS(n) X int n(void) { out("BLOCKED %s", #n); return -1; }
NOWDS(qmi_wds_delete_profile) NOWDS(qmi_wds_set_lte_attach_pdn_list) NOWDS(qmi_wds_set_lte_attach_type)
NOWDS(qmi_wds_set_lte_data_call_type) NOWDS(qmi_wds_set_lte_data_retry) NOWDS(qmi_wds_set_always_on_pdn) NOWDS(qmi_wds_set_always_on_pdn_rat) NOWDS(qmi_wds_go_dormant_req)

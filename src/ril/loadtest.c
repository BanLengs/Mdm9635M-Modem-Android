/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS：原廠 G9250 libsec-ril.so 載入測試（研究用）。
 * 用法：uranus_ril_loadtest load|init|radio [程式庫資料夾]
 *   load = 只載入；init = 再呼叫 RIL_Init，問數據機版本和 SIM 卡狀態。init 不會要求開啟無線電；radio = 打開無線電等註冊，最後關閉。
 * 保護：這支程式自己匯出 open/fopen/system/property_set…，載入的原廠程式庫會先用到這裡的版本：
 *   不准寫 /efs、/sys、/proc、/dev/block，不准碰 /dev/esoc-0，不准執行外部程式，不改系統屬性；
 *   QMI 的設定類指令擋下。紀錄裡 7 位以上的數字／十六進位一律遮掉（IMEI、IMSI、ICCID、電話）。 */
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
#include <sys/system_properties.h>
#include <android/log.h>
#define X __attribute__((visibility("default")))
#define TAG "uranus_ril"
#define STORE "/data/vendor/uranus_ril/"

/* ---------- 紀錄（遮掉長號碼） ---------- */
static int hexrun(const char *s) { int n = 0; while (isxdigit((unsigned char)s[n])) n++; return n; }
static void mask(char *b) {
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
static __thread int busy; static int ready;   /* ready：main 開始以後才啟用保護 */
static void emit(const char *t, char *b) { mask(b); busy++; fprintf(stdout, "%s: %s\n", t, b); fflush(stdout); __android_log_write(ANDROID_LOG_INFO, t, b); busy--; }
static void out(const char *f, ...) { char b[900]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); emit(TAG, b); }
static void vlib(const char *t, const char *f, va_list a) { char b[1000]; int n = snprintf(b, sizeof b, "[%s] ", t ? t : "-"); if (n > 60) n = 60; vsnprintf(b + n, sizeof b - n, f, a); emit("uranus_rillib", b); }
X int __android_log_print(int p, const char *t, const char *f, ...) { (void)p; va_list a; va_start(a, f); vlib(t, f, a); va_end(a); return 1; }
X int __android_log_buf_print(int id, int p, const char *t, const char *f, ...) { (void)id; (void)p; va_list a; va_start(a, f); vlib(t, f, a); va_end(a); return 1; }
static void blocked(const char *w, const char *p) { if (!busy) out("BLOCKED %s %s", w, p ? p : ""); }

/* ---------- 檔案 ---------- */
static int starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }
static const char *dir = "/vendor/lib64/uranus_ril";
static const char *where(const char *p, int wr, char *b, size_t n) {   /* 回傳真正要開的路徑；NULL＝擋下 */
    if (!p) return p;
    if (strstr(p, "/../") || starts(p, "/dev/esoc") || starts(p, "/dev/mdm") || starts(p, "/dev/block") || starts(p, "/dev/umts") || starts(p, "/dev/smd")) return NULL;
    if (starts(p, "/data/misc/radio/") || starts(p, "/data/radio") || starts(p, "/data/log") || starts(p, "/data/vendor/")) {
        if (starts(p, STORE)) return p;
        size_t k = (size_t)snprintf(b, n, "%s%s", STORE, p + 1); for (char *q = b + strlen(STORE); *q; q++) if (*q == '/') *q = '_'; return k < n ? b : NULL; }
    if (!wr && starts(p, "/system/etc/data/")) { size_t k = (size_t)snprintf(b, n, "%s/%s", dir, p + 17); return k < n ? b : NULL; }   /* 原廠設定檔放在自己的資料夾 */
    if (!wr || starts(p, "/dev/null") || starts(p, "/dev/socket/") || starts(p, "/dev/log") || starts(p, "/dev/pmsg")) return p;
    return NULL;
}
static int do_open(const char *p, int fl, int mode, int (*real)(const char *, int, ...)) {
    if (!ready || busy || (p && starts(p, "/dev/__properties__"))) return real(p, fl, mode);   /* 系統程式庫啟動時、寫紀錄時：不可再寫紀錄，會互等 */
    char b[600]; int wr = (fl & O_ACCMODE) != O_RDONLY || (fl & (O_CREAT | O_TRUNC)); const char *q = where(p, wr, b, sizeof b);
    if (!q) { blocked(wr ? "open for write" : "open", p); errno = EROFS; return -1; }
    int r = real(q, fl, mode), e = errno; if (!busy) out("open %s%s -> %s", p, wr ? " (write)" : "", r < 0 ? strerror(e) : "ok"); errno = e; return r;
}
X int open(const char *p, int fl, ...) { static int (*r)(const char *, int, ...); if (!r) r = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open");
    int m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, int); va_end(a); } return do_open(p, fl, m, r); }
X int __open_2(const char *p, int fl) { return open(p, fl, 0); }
X int creat(const char *p, mode_t m) { return open(p, O_CREAT | O_WRONLY | O_TRUNC, m); }
X int openat(int d, const char *p, int fl, ...) { static int (*r)(int, const char *, int, ...); if (!r) r = (int (*)(int, const char *, int, ...))dlsym(RTLD_NEXT, "openat");
    int m = 0; if (fl & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, fl); m = va_arg(a, int); va_end(a); }
    if (p && *p == '/') return open(p, fl, m);
    if ((fl & O_ACCMODE) != O_RDONLY || (fl & O_CREAT)) { blocked("openat for write", p); errno = EROFS; return -1; } return r(d, p, fl, m); }
X FILE *fopen(const char *p, const char *md) { static FILE *(*r)(const char *, const char *); if (!r) r = (FILE * (*)(const char *, const char *)) dlsym(RTLD_NEXT, "fopen");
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
X int property_set(const char *k, const char *v) { pthread_mutex_lock(&pm); int i = 0; while (i < pn && strcmp(pt[i].k, k)) i++;
    if (i == pn && pn < 256) snprintf(pt[pn++].k, 96, "%s", k); if (i < pn) snprintf(pt[i].v, PROP_VALUE_MAX, "%s", v ? v : ""); pthread_mutex_unlock(&pm);
    out("property %s set (kept private, %zu chars)", k, v ? strlen(v) : 0); return 0; }
X int property_get(const char *k, char *v, const char *def) { pthread_mutex_lock(&pm); int i = 0; while (i < pn && strcmp(pt[i].k, k)) i++; int hit = i < pn; if (hit) strcpy(v, pt[i].v); pthread_mutex_unlock(&pm);
    int n = hit ? (int)strlen(v) : __system_property_get(k, v); if (n <= 0 && def) { n = (int)strnlen(def, PROP_VALUE_MAX - 1); memmove(v, def, n); v[n] = 0; } else if (n <= 0) { n = 0; v[0] = 0; }
    return n; }
X int acquire_wake_lock(int l, const char *id) { (void)l; (void)id; return 0; }
X int release_wake_lock(const char *id) { (void)id; return 0; }
/* ---------- 現在系統沒有的舊函式 ---------- */
X uint16_t *strdup8to16(const char *s, size_t *n) { if (!s) return NULL; size_t l = strlen(s), o = 0; uint16_t *r = malloc((l + 1) * 2); if (!r) return NULL; const uint8_t *p = (const uint8_t *)s;
    while (*p) { uint32_t c = *p++; int k = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0; if (k) c &= 0x3f >> k; while (k-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
        if (c > 0xffff) { c -= 0x10000; r[o++] = 0xd800 | c >> 10; r[o++] = 0xdc00 | (c & 0x3ff); } else r[o++] = (uint16_t)c; }
    r[o] = 0; if (n) *n = o; return r; }
/* ---------- QMI：記錄每個指令的編號，擋下設定類 ---------- */
static void *(*real_sym(const char *n))(void) { static void *h; if (!h) h = dlopen("libqcci_legacy.so", RTLD_NOW | RTLD_NOLOAD); return h ? (void *(*)(void))dlsym(h, n) : NULL; }
static struct { void *h; uint32_t s; } qh[64]; static int qn;
static uint32_t svc(void *h) { uint32_t s = 999; pthread_mutex_lock(&pm); for (int i = 0; i < qn; i++) if (qh[i].h == h) s = qh[i].s; pthread_mutex_unlock(&pm); return s; }
static int radio_ok;   /* 只有 radio 模式才可開關無線電 */
int uranus_qmi_ok(uint32_t s, uint32_t m, const void *q, unsigned ql) {
    static const uint8_t dms[] = {0, 1, 3, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x2b, 0x2c, 0x2d, 0x2f, 0x30, 0x31, 0x34, 0x3c, 0x3d, 0x40, 0x41, 0x42, 0x43};
    if (s == 2 && m == 0x2e) return radio_ok && q && ql == 4 && (*(const uint32_t *)q == 0 || *(const uint32_t *)q == 1);   /* 0 開、1 關；重設、關機、出廠測試不准 */
    if (s == 2) { for (unsigned i = 0; i < sizeof dms; i++) if (dms[i] == m) return 1; return 0; }           /* DMS 只准讀 */
    if (s == 0x24 || s == 999) return 0;                                                                    /* PDC（設定檔）、不明 */
    if (s == 0x0b) return !(m == 0x22 || m == 0x23 || (m >= 0x25 && m <= 0x29) || m == 0x30);               /* UIM：不寫卡、不碰 PIN */
    if (s == 3) return m != 0x33;                                                                           /* NAS：不改網路偏好 */
    if (s == 1) return m != 0x20;                                                                           /* WDS：不連線上網 */
    if (s == 9) return m != 0x20 && m != 0x21;                                                              /* VOICE：不撥號 */
    if (s == 5) return m != 0x20 && m != 0x21 && m != 0x24 && m != 0x42;                                    /* WMS：不傳、不寫、不刪簡訊 */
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
#define NOWDS(n) X int n(void) { out("BLOCKED %s", #n); return -1; }
NOWDS(qmi_wds_start_nw_if) NOWDS(qmi_wds_create_profile) NOWDS(qmi_wds_modify_profile) NOWDS(qmi_wds_delete_profile) NOWDS(qmi_wds_set_lte_attach_pdn_list) NOWDS(qmi_wds_set_lte_attach_type)
NOWDS(qmi_wds_set_lte_data_call_type) NOWDS(qmi_wds_set_lte_data_retry) NOWDS(qmi_wds_set_always_on_pdn) NOWDS(qmi_wds_set_always_on_pdn_rat) NOWDS(qmi_wds_go_dormant_req)
/* ---------- RIL_Env ---------- */
typedef void (*tcb)(void *);
struct ev { struct timespec t; tcb f; void *p; struct ev *n; }; static struct ev *evs; static pthread_mutex_t em = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t ec;
static void *evloop(void *x) { (void)x; pthread_mutex_lock(&em); for (;;) { if (!evs) { pthread_cond_wait(&ec, &em); continue; }
        struct timespec n; clock_gettime(CLOCK_MONOTONIC, &n); struct ev *e = evs; if (n.tv_sec < e->t.tv_sec || (n.tv_sec == e->t.tv_sec && n.tv_nsec < e->t.tv_nsec)) { struct timespec t = e->t; pthread_cond_timedwait(&ec, &em, &t); continue; }
        evs = e->n; pthread_mutex_unlock(&em); e->f(e->p); free(e); pthread_mutex_lock(&em); } return NULL; }
static void timed(tcb f, void *p, const struct timeval *r) { struct ev *e = calloc(1, sizeof *e), **q; if (!e) return; clock_gettime(CLOCK_MONOTONIC, &e->t); if (r) { e->t.tv_sec += r->tv_sec; e->t.tv_nsec += r->tv_usec * 1000; e->t.tv_sec += e->t.tv_nsec / 1000000000; e->t.tv_nsec %= 1000000000; }
    e->f = f; e->p = p; pthread_mutex_lock(&em); for (q = &evs; *q && ((*q)->t.tv_sec < e->t.tv_sec || ((*q)->t.tv_sec == e->t.tv_sec && (*q)->t.tv_nsec <= e->t.tv_nsec)); q = &(*q)->n) {} e->n = *q; *q = e; pthread_cond_signal(&ec); pthread_mutex_unlock(&em); }
static int answers, reg[2] = {-1, -1}, named, radio_done = -1;
static void done(void *tok, int e, void *r, size_t n) { int q = (int)(intptr_t)tok; __sync_fetch_and_add(&answers, 1); out("ANSWER request %d: error %d, %zu bytes", q, e, n);
    if (!e && r && q == 1 && n >= 24) { int *c = r; out("SIM card state %d (1 = present), applications %d", c[0], c[5]); }
    if (q == 23) radio_done = e;
    if (!e && r && (q == 20 || q == 21) && n >= 8 && ((char **)r)[0]) reg[q - 20] = atoi(((char **)r)[0]);
    if (!e && r && q == 22 && n >= 8 && ((char **)r)[0] && *((char **)r)[0]) named = 1;
    if (!e && r && (q == 20 || q == 21) && n >= 32) { char **c = r; out("%s registration %.8s, radio technology %.8s", q == 20 ? "voice" : "data", c[0] ? c[0] : "-", c[3] ? c[3] : "-"); }
    if (!e && r && q == 22 && n >= 24) { char **c = r; out("operator %.40s / %.20s / %.8s", c[0] ? c[0] : "-", c[1] ? c[1] : "-", c[2] ? c[2] : "-"); }
    if (!e && r && q == 19 && n >= 8) { int *c = r; out("GSM signal %d, words %zu", c[0], n / 4); }
    if (!e && r && q == 51) out("baseband %.60s", (char *)r); }
static void unsol(int c, const void *d, size_t n) { (void)d; out("EVENT %d, %zu bytes", c, n); }
static void ack(void *t) { out("ACK request %d", (int)(intptr_t)t); }
static const struct { void *a, *b, *c, *d; } env = {(void *)done, (void *)unsol, (void *)timed, (void *)ack};
struct fn { int version; void (*req)(int, void *, size_t, void *); int (*state)(void); int (*sup)(int); void (*cancel)(void *); const char *(*ver)(void); };

static const char *LIBS[] = {"libmdmdetect", "libdiag", "libdsutils", "libxml", "libconfigdb", "libidl", "libqmiservices", "libqmi_client_qmux", "libqmi", "libqcci_legacy", "librmnetctl", "librilutils", "libprotobuf-cpp-full", "libperipheral_client", "libril", "libril-qcril-hook-oem", "libsec-ril"};
int main(int c, char **v) {
    const char *md = c > 1 ? v[1] : "load"; void *h = NULL; if (c > 2) dir = v[2]; char p[400];
    pthread_condattr_t ca; pthread_condattr_init(&ca); pthread_condattr_setclock(&ca, CLOCK_MONOTONIC); pthread_cond_init(&ec, &ca);
    setvbuf(stdout, NULL, _IOLBF, 0); alarm(75); { char w[PROP_VALUE_MAX]; __system_property_get("ro.build.id", w); __android_log_write(ANDROID_LOG_INFO, TAG, "guard on"); } ready = 1; out("START %s", md);
    for (unsigned i = 0; i < sizeof LIBS / sizeof *LIBS; i++) { snprintf(p, sizeof p, "%s/%s.so", dir, LIBS[i]); h = dlopen(p, RTLD_NOW | RTLD_LOCAL); if (!h) { out("LOAD FAILED %s", dlerror()); _exit(1); } out("loaded %s", LIBS[i]); }
    const struct fn *(*in)(const void *, int, char **) = (const struct fn *(*)(const void *, int, char **))dlsym(h, "RIL_Init"); if (!in) { out("no RIL_Init"); _exit(1); }
    /* 確認保護真的蓋到原廠程式庫：由程式庫自己的查找順序決定，這裡用 selftest 另外驗 */
    if (!strcmp(md, "load")) { out("LOAD OK"); _exit(0); }
    radio_ok = !strcmp(md, "radio"); if (strcmp(md, "init") && !radio_ok) { out("unknown mode"); _exit(1); }
    char st[20] = ""; busy++; int fd = open("/sys/bus/msm_subsys/devices/subsys0/state", O_RDONLY); if (fd >= 0) { ssize_t n = read(fd, st, 19); if (n < 0) n = 0; st[n] = 0; close(fd); } busy--;
    if (!starts(st, "ONLINE")) { out("modem is not ONLINE, stopped"); _exit(2); }
    if (access("/dev/socket/qmux_radio", X_OK)) { out("qmuxd is not running, stopped"); _exit(2); }
    char nm[PROP_VALUE_MAX] = ""; __system_property_get("debug.uranus.rilnet", nm); if (strcmp(nm, "1")) property_set("persist.data.mode", "tethered");   /* 跳過上網介面設定 */
    pthread_t t; pthread_create(&t, NULL, evloop, NULL);
    char *av[] = {(char *)"rild", NULL}; const struct fn *f = in(&env, 1, av); if (!f) { out("RIL_Init returned nothing"); _exit(1); }
    out("RIL_Init OK, version %d, %.80s", f->version, f->ver ? f->ver() : "-");
    for (int i = 0; i < 15; i++) { sleep(1); if (i % 5 == 4) { out("asking state"); out("radio state %d after %d s", f->state(), i + 1); } }
    static const int rq[] = {51, 1, 20, 21, 22, 19}; const int nq = sizeof rq / sizeof *rq;      /* 只讀的問題 */
    for (int k = 0; k < nq; k++) { out("ask %d", rq[k]); f->req(rq[k], NULL, 0, (void *)(intptr_t)rq[k]); sleep(2); }
    for (int i = 0; i < 15 && answers < nq; i++) sleep(1);
    if (radio_ok) {
        static int on[4] = {1, 0, 0, 0}, off[4] = {0, 0, 0, 0};
        alarm(140); out("RADIO ON"); f->req(23, on, 4, (void *)23);
        for (int i = 0; i < 20 && radio_done < 0; i++) sleep(1);
        out("radio on answer %d, radio state %d", radio_done, f->state());
        for (int i = 0; i < 9; i++) { static const int w[] = {20, 21, 22, 19}; int ok = (reg[0] == 1 || reg[0] == 5) && (reg[1] == 1 || reg[1] == 5) && named;
            sleep(ok ? 1 : 5); for (int k = 0; k < 4; k++) { f->req(w[k], NULL, 0, (void *)(intptr_t)w[k]); usleep(500000); } if (ok) { out("REGISTERED"); break; } }
        radio_done = -1; out("RADIO OFF"); f->req(23, off, 4, (void *)23); for (int i = 0; i < 12 && radio_done < 0; i++) sleep(1); sleep(2);
        out("radio off answer %d, radio state %d", radio_done, f->state());
    }
    out("radio state %d, answers %d", f->state(), answers); out("END"); _exit(0);
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS 高通 RIL 轉接（G9250 研究用，radio 身分，不用 root）
 *   Android 17 ↔ libril_sem.so（IRadio 1.4／ISehRadio 2.2 外殼） ↔ 這支程式 ↔ 原廠 Android 7 的 libsec-ril.so ↔ 數據機
 * 外殼一開始就掛上，數據機沒開時一律回答「無線電還沒準備好」。原廠 RIL 每次開機最多載入一次。 */
#include "guard.inc"
#include "conv.h"
#include <net/if.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <poll.h>
#include <stddef.h>
#ifndef STATE
#define STATE "/sys/bus/msm_subsys/devices/subsys0/state"
#define QMUX "/dev/socket/qmux_radio"
#define SHELL "libril_sem.so"
#define BOOTID "/proc/sys/kernel/random/boot_id"
#endif
enum { ST_OFF = 0, ST_UNAVAILABLE = 1 };
struct fn { int version; void (*req)(int, void *, size_t, void *); int (*state)(void); int (*sup)(int); void (*cancel)(void *); const char *(*ver)(void); };
typedef void (*tcb)(void *);

/* ---------- 新外殼 ---------- */
static struct { void (*loop)(void); void (*pool)(void); void (*join)(void); void (*reg)(const struct fn *); void (*done)(void *, int, void *, size_t); void (*unsol)(int, const void *, size_t); } sh;
/* ---------- 原廠 RIL ---------- */
static const struct fn *old; static volatile int live;      /* live：原廠 RIL 已啟動而且數據機在線 */
struct tok { struct tok *n; void *t; int req; unsigned pl; uint8_t pdu[SMS_MAX]; };      /* pdu：系統要傳的簡訊 */
static struct tok *pend; static pthread_mutex_t tm = PTHREAD_MUTEX_INITIALIZER, call = PTHREAD_MUTEX_INITIALIZER;
static struct tok *take(void *p) { pthread_mutex_lock(&tm); struct tok **q = &pend, *r = NULL; for (; *q; q = &(*q)->n) if ((void *)*q == p) { r = *q; *q = r->n; break; } pthread_mutex_unlock(&tm); return r; }

/* 原廠要送出的簡訊是不是系統要求、還沒完成的那一則：前面可以多一段簡訊中心號碼 */
static int mine_sms(const uint8_t *p, unsigned l) {
    int ok = 0; pthread_mutex_lock(&tm);
    for (struct tok *k = pend; k && !ok; k = k->n) if (k->pl && l >= k->pl) { unsigned h = l - k->pl; ok = (!h || (h <= 12 && p[0] + 1u == h)) && !memcmp(p + h, k->pdu, k->pl); }
    pthread_mutex_unlock(&tm); return ok;
}
/* 上網：只有系統正在要求、或已經有連線時，才准原廠真的連線 */
static volatile int nets;
static int want_net(void) { int ok = nets > 0; pthread_mutex_lock(&tm); for (struct tok *k = pend; k && !ok; k = k->n) ok = k->req == 27; pthread_mutex_unlock(&tm); return ok; }
/* 通話：原廠真的要撥號、掛斷、接聽時，只有系統正在要求才准（或剛要求過，原廠有時先回答再做） */
static volatile int cs, cerr; static volatile time_t cop;      /* cs：可能有通話 */
static time_t now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }
static int mine_call(int what) {      /* 1 撥號、2 控制通話、3 CDMA 簡訊 */
    int ok = what == 2 && cop && now() - cop < 15; pthread_mutex_lock(&tm);
    for (struct tok *k = pend; k && !ok; k = k->n) ok = what == 3 ? conv_cdma_sms(k->req) != 0 : conv_call(k->req) == what;
    pthread_mutex_unlock(&tm); return ok;
}
static int mtu(const char *n) { struct ifreq r; memset(&r, 0, sizeof r); snprintf(r.ifr_name, IFNAMSIZ, "%s", n); int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0); if (s < 0) return 0; int e = ioctl(s, SIOCGIFMTU, &r); close(s); return e ? 0 : r.ifr_mtu; }
static int vops(int w) { return priv_int(w ? "ril.ims.ecsupport" : "ril.ims.ltevoicesupport") == 1; }      /* 原廠每次回答上網註冊前會先更新 */
static void bars(const void *r, size_t n) { int32_t b[7]; if (conv_bars(r, n, b)) sh.unsol(11091, b, sizeof b); }      /* 沒有這個，One UI 不顯示訊號格 */
#include "sound.inc"
static void old_done(void *t, int e, void *r, size_t n) {
    struct tok *k = take(t); if (!k) { out("answer for an unknown or finished request dropped"); return; }
    static volatile int sel; const void *q = r;      /* 無線電關著：代答，不然 Wi-Fi 通話的狀態會一直被清掉 */
    if (e == E_NOT_AVAILABLE && live && old->state() == ST_OFF && conv_off(k->req, sel, &q, &n)) { r = (void *)(uintptr_t)q; e = 0; out("radio is off, request %d answered as not registered", k->req); }
    else if (!e && k->req == 45 && r && n >= 4) sel = *(const int32_t *)r;
    if (conv_call(k->req) == 2) cop = now();
    if (conv_request(k->req, NULL, 0, &(int){0}) == 9 && e && (!cs || ++cerr > 20)) { e = 0; r = NULL; n = 0; cs = cerr = 0; }      /* 沒有通話時問不到就回答「沒有」；回錯誤的話系統會一直重問 */
    const void *o = NULL; size_t on = 0; void *b = calloc(1, conv_space(k->req, n)); int c = e > 22 ? E_GENERIC : e;      /* 22 以後是三星自己的，新系統看不懂 */
    if (!c) c = b ? conv_response(k->req, r, n, b, &o, &on) : E_GENERIC;
    if (!e && c) out("request %d: answer of %zu bytes has an unknown format", k->req, n);
    if (c) { o = NULL; on = 0; }
    if (k->req != 28 || c) out("request %d -> %d, %zu bytes to %zu", k->req, c, n, on);
    if (k->req == 19 && !c) bars(r, n);
    if ((k->req == 9 || k->req == 20009) && !c) { static size_t was; cs = on > 0; cerr = 0; if (on != was) out("%zu calls", on / 8); was = on; }
    if (k->req == 18 && !c) out("last call ended, cause %d", *(const int32_t *)o);
    if (k->req == 27 && !c) { int32_t v[2]; const char *pc = NULL; memcpy(v, o, 8); if (on >= 0x40) memcpy(&pc, (const char *)o + 0x38, 8); out("data call: status %d, retry %d, VoLTE server %s", v[0], v[1], pc && *pc ? "yes" : "no");      /* 只記有沒有，不記位址 */ if (conv_active(o, on)) nets++; }
    if (k->req == 57 && !c) nets = conv_active(o, on);
    if (k->req == 125 && !c) { int32_t v[2]; memcpy(v, o, 8); out("SIM authentication: sw %02x %02x, answer %s", v[0], v[1], ((const char *const *)o)[1] ? "yes" : "no"); }      /* 只記狀態，不記內容 */
    if (k->req == 21 && !c) { static int was = -1; int v = ((const char *)o)[0x438]; if (v != was) out("network %s VoLTE", v ? "supports" : "does not support"); was = v; }
    sh.done(k->t, c, (void *)(uintptr_t)o, on); if (b && k->req == 125) memset(b, 0, CONV_MAX); free(b); free(k);
}
static void old_unsol(int id, const void *d, size_t n) {
    const void *o; size_t on; void *b = calloc(1, conv_space(id, n)); if (!b) return;
    int k = live && conv_unsol(id, d, n, b, &o, &on); out("event %d, %zu bytes%s", id, n, k ? "" : " (not passed on)");
    if (k && (id == 1001 || id == 1018)) cs = 1;
    if (k && id == 1009) bars(d, n);
    if (k && id == 1010) { nets = conv_active(o, on); out("%d data calls up", nets); }
    if (k) sh.unsol(id, o, on);
    free(b);
}
static void old_ack(void *t) { (void)t; }
/* 計時工作：和載入測試相同 */
struct ev { struct timespec t; tcb f; void *p; struct ev *n; }; static struct ev *evs; static pthread_mutex_t em = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t ec;
static void *evloop(void *x) { (void)x; pthread_mutex_lock(&em); for (;;) { if (!evs) { pthread_cond_wait(&ec, &em); continue; }
        struct timespec n; clock_gettime(CLOCK_MONOTONIC, &n); struct ev *e = evs; if (n.tv_sec < e->t.tv_sec || (n.tv_sec == e->t.tv_sec && n.tv_nsec < e->t.tv_nsec)) { struct timespec t = e->t; pthread_cond_timedwait(&ec, &em, &t); continue; }
        evs = e->n; pthread_mutex_unlock(&em); e->f(e->p); free(e); pthread_mutex_lock(&em); } return NULL; }
static void timed(tcb f, void *p, const struct timeval *r) { struct ev *e = calloc(1, sizeof *e), **q; if (!e) return; clock_gettime(CLOCK_MONOTONIC, &e->t); if (r) { e->t.tv_sec += r->tv_sec; e->t.tv_nsec += r->tv_usec * 1000; e->t.tv_sec += e->t.tv_nsec / 1000000000; e->t.tv_nsec %= 1000000000; }
    e->f = f; e->p = p; pthread_mutex_lock(&em); for (q = &evs; *q && ((*q)->t.tv_sec < e->t.tv_sec || ((*q)->t.tv_sec == e->t.tv_sec && (*q)->t.tv_nsec <= e->t.tv_nsec)); q = &(*q)->n) {} e->n = *q; *q = e; pthread_cond_signal(&ec); pthread_mutex_unlock(&em); }
static const struct { void *a, *b, *c, *d; } env = {(void *)old_done, (void *)old_unsol, (void *)timed, (void *)old_ack};

/* ---------- 給新外殼用的 RIL ---------- */
static void on_request(int req, void *d, size_t n, void *t) {
    int e; if (!live) { sh.done(t, E_NOT_AVAILABLE, NULL, 0); return; }
    int o = conv_request(req, d, n, &e);
    if (!o && req == 27 && d && n == 152) { char *const *s = d; out("setup data call not understood: auth %s, protocol %s/%s, network %s", s[5] ? s[5] : "-", s[6] ? s[6] : "-", s[7] ? s[7] : "-", s[15] ? s[15] : "-"); }
    if (!o) { if (e) out("request %d is not supported yet", req); sh.done(t, e, NULL, 0); return; }
    struct conv_net q; const void *od; size_t on; conv_args(req, d, n, &q, &od, &on);
    if (req == 27) out("setup data call: tech %s, profile %s, %s", q.s[0], q.s[1], q.s[6]);
    struct tok *k = calloc(1, sizeof *k); if (!k) { sh.done(t, E_GENERIC, NULL, 0); return; }
    if (conv_sms(req)) { const char *p = ((const char *const *)d)[1]; k->pl = (unsigned)conv_hex(p, strlen(p), k->pdu, sizeof k->pdu); }
    if (conv_call(req)) { cs = 1; cop = conv_call(req) == 2 ? now() : cop; out("call request %d", req); }      /* 只記種類，不記號碼 */
    k->t = t; k->req = req; pthread_mutex_lock(&tm); k->n = pend; pend = k; pthread_mutex_unlock(&tm);
    if (!live) { if (take(k)) { sh.done(t, E_NOT_AVAILABLE, NULL, 0); free(k); } return; }      /* 剛好在這時斷線 */
    pthread_mutex_lock(&call); old->req(o, (void *)(uintptr_t)od, on, k); pthread_mutex_unlock(&call);
}
static int on_state(void) { return live ? old->state() : ST_UNAVAILABLE; }
static int on_supports(int r) { int e; return conv_request(r, NULL, 0, &e) || !e; }
static void on_cancel(void *t) { (void)t; }
static const char *on_version(void) { return "UranusOS MDM9x35 RIL 16"; }
static const struct fn mine = {12, on_request, on_state, on_supports, on_cancel, on_version};

static int modem_on(void) { char s[20] = ""; busy++; int f = open(STATE, O_RDONLY); if (f >= 0) { ssize_t n = read(f, s, 19); s[n > 0 ? n : 0] = 0; close(f); } busy--; return starts(s, "ONLINE"); }
/* 這次開機第一次載入原廠 RIL 才回傳 1；先寫紀錄再載入，當掉重啟後就不會再載入 */
static int first_try(void) {
    char id[48] = "", o[48] = ""; busy++; int f = open(BOOTID, O_RDONLY); if (f >= 0) { ssize_t n = read(f, id, 36); id[n > 0 ? n : 0] = 0; close(f); }
    f = open(STORE "boot", O_RDONLY); if (f >= 0) { ssize_t n = read(f, o, 36); o[n > 0 ? n : 0] = 0; close(f); }
    int ok = strlen(id) == 36 && strcmp(id, o); if (ok) { f = open(STORE "boot", O_WRONLY | O_CREAT | O_TRUNC, 0600); ok = f >= 0 && write(f, id, 36) == 36 && !fsync(f); if (f >= 0) close(f); }
    busy--; return ok;
}
/* 數據機離線了：下次上線是新的一輪，准許再載入一次。數據機在線時當掉不會走到這裡，所以不會一直重試 */
static void new_round(void) { busy++; int f = open(STORE "boot", O_WRONLY | O_TRUNC); if (f >= 0) close(f); busy--; }
#ifndef LEAVE_WAIT
#define LEAVE_WAIT 2
#endif
static const char *LIBS[] = {"libmdmdetect", "libdiag", "libdsutils", "libxml", "libconfigdb", "libidl", "libqmiservices", "libqmi_client_qmux", "libqmi", "libqcci_legacy", "librmnetctl", "librilutils", "libprotobuf-cpp-full", "libperipheral_client", "libril", "libril-qcril-hook-oem", "libsec-ril"};
static void *load_old(void) {
    void *h = NULL; char p[400];
    for (unsigned i = 0; i < sizeof LIBS / sizeof *LIBS; i++) { snprintf(p, sizeof p, "%s/%s.so", dir, LIBS[i]); if (!(h = dlopen(p, RTLD_NOW | RTLD_LOCAL))) { out("LOAD FAILED %s", dlerror()); return NULL; } }
    return h;
}
static int start_old(void) {
    void *h = load_old(); if (!h) return 0;
    const struct fn *(*in)(const void *, int, char **) = (const struct fn *(*)(const void *, int, char **))dlsym(h, "RIL_Init"); if (!in) { out("no RIL_Init"); return 0; }
    { char v[PROP_VALUE_MAX] = ""; __system_property_get("debug.uranus.rilnet", v); if (!strcmp(v, "0")) { property_set("persist.data.mode", "tethered"); out("mobile data interfaces are off (debug.uranus.rilnet=0)"); } }      /* 有問題時可以跳過介面設定 */
    static char *av[] = {(char *)"rild", NULL}; old = in(&env, 1, av); if (!old) { out("RIL_Init returned nothing"); return 0; }
    out("stock RIL started, version %d", old->version); return 1;
}
static void drop_all(void) { for (;;) { pthread_mutex_lock(&tm); struct tok *k = pend; if (k) pend = k->n; pthread_mutex_unlock(&tm); if (!k) return; sh.done(k->t, E_NOT_AVAILABLE, NULL, 0); free(k); } }
#ifndef INIT_WAIT
#define INIT_WAIT 90
#endif
/* 原廠 RIL 在背景初始化。沒做完就讓請求進去，它內部的編號會錯開，之後打不開無線電（同一次開機救不回來） */
static int init_done(void) {
    for (int i = 0; i < INIT_WAIT * 5; i++) { if (priv_int("ril.RildInit") >= 0) { sleep(1); return 1; } if (i % 10 == 9 && !modem_on()) { out("modem went away during the start"); return 0; } usleep(200000); }
    out("stock RIL did not finish starting, requests stay closed"); return 0;
}
static void *watch(void *x) {
    (void)x; int on = 0, tried = 0, round = 0;
    for (;; sleep(2)) {
        int m = modem_on(); if (m) round = 0; else if (!round) { round = 1; new_round(); }
        if (m && !tried && !access(QMUX, X_OK)) {
            tried = 1; sleep(2); if (!modem_on()) { out("modem went away before the start"); continue; }
            if (!first_try()) { out("stock RIL already ran in this boot, not loading it again"); continue; }
            if (!start_old()) continue;
            if (!init_done()) continue;
            live = on = 1; out("READY, radio state %d", old->state()); sh.unsol(1000, NULL, 0); sh.unsol(1019, NULL, 0);
        } else if (on && !m) { on = live = 0; nets = 0; cs = 0; snd_end(); out("modem is gone, radio unavailable"); { int32_t z[7] = {0}; sh.unsol(11091, z, sizeof z); } sh.unsol(1000, NULL, 0); drop_all(); }
        /* 原廠 RIL 不能在同一個行程重來：離線後結束自己，init 會重新啟動，等數據機再上線 */
        if (tried && !m) { out("starting over for the next modem start"); sleep(LEAVE_WAIT); _exit(0); }
    }
    return NULL;
}
/* 當成服務執行時停在這裡，不讓 init 一直重啟 */
static int fail(int c) { if (c > 1) return 1; for (;;) sleep(1000); }
int main(int c, char **v) {
    int check = c > 1 && !strcmp(v[1], "check"); if (c > 1 && !check) dir = v[1];
    tostdout = c > 1;
    pthread_condattr_t ca; pthread_condattr_init(&ca); pthread_condattr_setclock(&ca, CLOCK_MONOTONIC); pthread_cond_init(&ec, &ca);
    { char w[PROP_VALUE_MAX]; __system_property_get("ro.build.id", w); __android_log_write(ANDROID_LOG_INFO, TAG, "start"); }
    void *h = dlopen(SHELL, RTLD_NOW | RTLD_LOCAL); if (!h) { out("LOAD FAILED %s", dlerror()); return fail(c); }
    dl_iterate_phdr(trust_cb, NULL); sms_mine = mine_sms; net_mine = want_net; call_mine = mine_call; conv_mtu = mtu; conv_vops = vops; ready = 1;
#define SYM(f, n) *(void **)&sh.f = dlsym(h, n); if (!sh.f) { out("missing %s", n); return fail(c); }
    SYM(loop, "RIL_startEventLoop") SYM(pool, "rilc_configure_thread_pool") SYM(join, "rilc_thread_pool") SYM(reg, "RIL_register") SYM(done, "RIL_onRequestComplete") SYM(unsol, "RIL_onUnsolicitedResponse")
    if (check) { int ok = load_old() != NULL; out(ok ? "CHECK OK, both sides load together" : "CHECK FAILED"); return !ok; }      /* 只載入，不登記服務、不啟動 RIL */
    pthread_t t; pthread_create(&t, NULL, evloop, NULL);
    sh.loop(); sh.pool(); sh.reg(&mine); out("registered, waiting for the modem");
    snd_start(); pthread_create(&t, NULL, watch, NULL); sh.join(); for (;;) sleep(1000);
}

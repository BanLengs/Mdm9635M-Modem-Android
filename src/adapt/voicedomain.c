/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS: tells the Qualcomm modem to prefer VoLTE for voice (QMI NAS "voice domain" 3).
   Sends one setting only, marked "until the modem is switched off", so nothing is kept in the modem.
   usage: uranus_voicedomain [3|0|get]      3 = VoLTE preferred, 0 = the modem's own value (circuit switched only) */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <dlfcn.h>
#include <android/log.h>
static void out(const char *f, ...) { char b[300]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    puts(b); fflush(stdout); __android_log_write(ANDROID_LOG_INFO, "uranus_voicedomain", b); }
typedef void *(*svc_f)(int, int, int);
typedef int (*init_f)(void *, unsigned, void *, void *, void *, uint32_t, void **);
typedef int (*raw_f)(void *, unsigned, void *, unsigned, void *, unsigned, unsigned *, unsigned);
typedef int (*rel_f)(void *);
static union { uint64_t align; char b[1024]; } os;   /* larger than the stock os_params */
static raw_f rq; static void *h;
/* returns 0 and the voice domain (-1 = not in the answer); every length is checked */
static int ask(int msg, uint8_t *q, unsigned ql, int *dom) {
    static uint8_t r[4096]; unsigned n = 0; int res = -1; *dom = -1;
    int e = rq(h, msg, q, ql, r, sizeof r, &n, 5000);
    if (e) { out("request 0x%x failed %d", msg, e); return 1; }
    if (n > sizeof r) return 1;
    for (unsigned i = 0; i + 3 <= n;) { unsigned l = r[i + 1] | r[i + 2] << 8; if (i + 3 + l > n) { out("damaged answer"); return 1; }
        if (r[i] == 2 && l >= 4) { res = r[i + 3] | r[i + 4] << 8; if (res) out("request 0x%x: modem error %u", msg, r[i + 5] | r[i + 6] << 8); }
        if (msg == 0x34 && r[i] == 0x20 && l == 4) *dom = r[i + 4] | r[i + 5] | r[i + 6] ? -1 : r[i + 3];
        i += 3 + l; }
    if (res < 0) out("request 0x%x: no result", msg);
    return res != 0;
}
int main(int c, char **v) {
    const char *w = c > 1 ? v[1] : "3"; int want, now, rc = 1;
    if (!strcmp(w, "3")) want = 3; else if (!strcmp(w, "0")) want = 0; else if (!strcmp(w, "get")) want = -1; else { out("usage: 3, 0 or get"); return 2; }
    alarm(30);
    void *s = dlopen("libqmiservices.so", RTLD_NOW), *q = dlopen("libqmi_cci.so", RTLD_NOW);
    if (!s || !q) { out("dlopen: %s", dlerror()); return 1; }
    init_f in = (init_f)dlsym(q, "qmi_client_init_instance"); rq = (raw_f)dlsym(q, "qmi_client_send_raw_msg_sync"); rel_f rl = (rel_f)dlsym(q, "qmi_client_release");
    svc_f ns = (svc_f)dlsym(s, "nas_get_service_object_internal_v01");
    if (!in || !rq || !rl || !ns) { out("missing symbol"); return 1; }
    void *na = NULL; for (int i = 0; i < 256 && !na; i++) na = ns(1, i, 6);
    if (!na) { out("no service object"); return 1; }
    int e = -1; for (int i = 0; i < 3 && e; i++) { if (i) sleep(1); memset(&os, 0, sizeof os); h = NULL; e = in(na, 0xffff, NULL, NULL, &os, 6000, &h); }
    if (e) { out("connect failed %d", e); return 1; }
    if (ask(0x34, NULL, 0, &now)) goto end;
    out("voice domain is %d", now);
    if (want < 0) { rc = 0; goto end; }
    if (now < 0 || now > 3) { out("unknown value, nothing changed"); goto end; }
    if (now == want) { out("already set"); rc = 0; goto end; }
    /* 0x17 = 0: only until the modem is switched off; 0x23: voice domain */
    uint8_t m[] = {0x17, 1, 0, 0, 0x23, 4, 0, (uint8_t)want, 0, 0, 0}; int x;
    if (ask(0x33, m, sizeof m, &x)) { out("not accepted, nothing changed"); goto end; }
    if (ask(0x34, NULL, 0, &now)) goto end;
    out("voice domain is now %d%s", now, now == want ? "" : ", NOT what was asked"); rc = now != want;
end: rl(h); out("end %d", rc); return rc;
}

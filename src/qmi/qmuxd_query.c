/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS：經過原廠 libqmi_cci + qmuxd 查數據機版本（RIL 走的就是這條路）。只讀，不查 IMEI */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <dlfcn.h>
#include <android/log.h>
static void out(const char *f, ...) { char b[700]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    puts(b); fflush(stdout); __android_log_write(ANDROID_LOG_INFO, "uranus_qmuxd_query", b); }
typedef void *(*svc_f)(int, int, int);
typedef int (*init_f)(void *, unsigned, void *, void *, void *, uint32_t, void **);
typedef int (*raw_f)(void *, unsigned, void *, unsigned, void *, unsigned, unsigned *, unsigned);
typedef int (*rel_f)(void *);
static union { uint64_t align; char b[1024]; } os;   /* 比原廠的 os_params 大很多 */
static void ask(void *so, init_f in, raw_f rq, rel_f rl, const char *w, void *obj, int msg, int tag) {
    void *h = NULL; uint8_t r[4096]; unsigned n = 0; memset(&os, 0, sizeof os); (void)so;
    if (!obj) { out("%s: no service object", w); return; }
    int e = in(obj, 0xffff, NULL, NULL, &os, 8000, &h); if (e) { out("%s: connect failed %d", w, e); return; }
    out("%s: connected", w);
    e = rq(h, msg, NULL, 0, r, sizeof r, &n, 5000);
    if (e) out("%s: request failed %d", w, e);
    else for (unsigned i = 0; i + 3 <= n;) { unsigned l = r[i + 1] | r[i + 2] << 8; if (i + 3 + l > n) break;
        if (r[i] == 2 && l >= 4 && (r[i + 3] | r[i + 4] << 8)) out("%s: modem error %u", w, r[i + 5] | r[i + 6] << 8);
        if (r[i] == tag) { if (tag == 1 && msg == 0x23) out("%s revision: %.*s", w, (int)l, (char *)r + i + 3); else if (l) out("%s value: %u", w, r[i + 3]); }
        i += 3 + l; }
    rl(h);
}
int main(void) {
    alarm(60); out("start");
    void *s = dlopen("libqmiservices.so", RTLD_NOW), *c = dlopen("libqmi_cci.so", RTLD_NOW);
    if (!s || !c) { out("dlopen: %s", dlerror()); return 1; }
    init_f in = (init_f)dlsym(c, "qmi_client_init_instance"); raw_f rq = (raw_f)dlsym(c, "qmi_client_send_raw_msg_sync"); rel_f rl = (rel_f)dlsym(c, "qmi_client_release");
    svc_f d = (svc_f)dlsym(s, "dms_get_service_object_internal_v01"), n = (svc_f)dlsym(s, "nas_get_service_object_internal_v01");
    if (!in || !rq || !rl || !d || !n) { out("missing symbol"); return 1; }
    void *dm = NULL, *na = NULL;
    for (int v = 0; v < 256; v++) { if (!dm) dm = d(1, v, 6); if (!na) na = n(1, v, 6); }   /* 次版本要和程式庫相同 */
    ask(c, in, rq, rl, "DMS", dm, 0x23, 1);
    ask(c, in, rq, rl, "DMS mode", dm, 0x2d, 1);
    ask(c, in, rq, rl, "NAS registration", na, 0x24, 1);
    out("END"); return 0;
}

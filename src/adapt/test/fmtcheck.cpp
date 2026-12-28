/* SPDX-License-Identifier: GPL-2.0-only */
// 用真正的 libril_sem.so 檢查轉換後的資料：假的接收端收下外殼要交給 Android 的內容，逐欄比對。不登記服務、不碰數據機。
extern "C" {
#include "../conv.h"
}
#include <initializer_list>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <ucontext.h>
static int n, bad;
#define C(e) do { n++; if (!(e)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #e); } } while (0)
struct Ret { uint64_t a[5]; };                 // Return<void>：全 0 就是成功
typedef const char *P;
static int I(P b, size_t o) { int v; memcpy(&v, b + o, 4); return v; }
static P Q(P b, size_t o) { P p; memcpy(&p, b + o, 8); return p; }
static bool S(P b, size_t o, P s) { P p = Q(b, o); unsigned z = (unsigned)I(b, o + 8); return z == strlen(s) && (!z || (p && !memcmp(p, s, z))); }
static void (*want)(P); static int got, rerr;
static Ret cap(void *, P info, P x) { got++; rerr = I(info, 8); want(x); Ret r; memset(&r, 0, sizeof r); return r; }
static void *vt[400], *obj[1] = {vt};
static int chk; static void status(void *, P r) { chk++; C(I(r, 0) == 0 && I(r, 4) == 0); }      // 三星外殼送完後呼叫自己的狀態檢查
static void *own[100];
static char self[0x200] __attribute__((aligned(16)));
typedef void (*F)(void *, int, int, int, int, void *, size_t);
typedef Ret (*FR)(void *, int, int, int, int, void *, size_t);
static void *h;
static void run(P sym, bool sret, size_t field, size_t slot, int req, const void *r, size_t len, void (*w)(P), int e = 0) {
    void *f = dlsym(h, sym); if (!f) { bad++; printf("missing %s\n", sym); return; }
    alignas(16) static char b0[CONV_MAX]; char *b = b0; if (!e && conv_space(req, len) > CONV_MAX) b = (char *)calloc(1, conv_space(req, len)); const void *o = nullptr; size_t z = 0; if (!e) { int c = conv_response(req, r, len, b, &o, &z); C(c == 0); }
    memset(self, 0, sizeof self); own[0x1b0 / 8] = (void *)status; void *q = own; memcpy(self, &q, 8); void *p = obj; memcpy(self + field, &p, 8); vt[slot / 8] = (void *)cap; want = w; got = 0; rerr = -1;
    if (sret) ((FR)f)(self, 0, 0, 5, e, (void *)o, z); else ((F)f)(self, 0, 0, 5, e, (void *)o, z);
    vt[slot / 8] = nullptr; C(got == 1); C(rerr == e);
}
static void sims(P x, size_t st, bool seh) {
    C(I(x, 0) == 1 && I(x, 4) == 3 && I(x, 8) == 0 && I(x, 12) == -1 && I(x, 16) == 1 && I(x, 0x20) == 2 && I(x, 0x28) == 0); C(S(x, 0x30, "") && S(x, 0x40, "") && S(x, 0x50, ""));
    P a = Q(x, 0x18); C(a != nullptr); if (!a) return;
    for (int i = 0; i < 2; i++, a += st) { C(I(a, 0) == 2 + i * 3 && I(a, 4) == 5 && I(a, 8) == 1 && S(a, 0x10, i ? "A000000087100488" : "A000000087100287") && S(a, 0x20, i ? "ISIM" : "USIM") && I(a, 0x30) == 0 && I(a, 0x34) == 3 && I(a, 0x38) == 1);
        if (seh) C(I(a, 0x40) == 3 && I(a, 0x44) == 10 && I(a, 0x48) == 2 && I(a, 0x4c) == 9 && I(a, 0x50) == 7); }
}
static int ty; static bool named;
static void cid(P c) {      // 1.2 CellIdentity
    C(I(c, 0) == ty); static const int at[] = {0, 8, 0x28, 0x38, 0x18, 0x48}; for (int t = 1; t < 6; t++) C(I(c, at[t] + 8) == (t == ty)); if (!ty) return;
    P l = Q(c, at[ty]); C(l != nullptr); if (!l) return; C(S(l, 0, named ? "466" : "") && S(l, 0x10, named ? "97" : "") && S(l, ty == 1 ? 0x30 : 0x30, named ? "TW Mobile" : "") && S(l, 0x40, named ? "TWM" : ""));
    if (ty == 3) C(I(l, 0x20) == 0xd3b217 && I(l, 0x28) == 0x2af9 && I(l, 0x2c) == NONE && I(l, 0x50) == NONE);
    else { C(I(l, 0x20) == 0x2af9 && I(l, 0x24) == (ty == 1 ? 0x3b21 : 0xd3b217)); if (ty == 1) C((unsigned char)l[0x2c] == 0xff); else C(I(l, 0x28) == 0x1a); }
}
static int rat; static bool lte;
static void voice(P x) { C(I(x, 0) == 1 && I(x, 4) == rat && x[8] == 0 && I(x, 0xc) == 0 && I(x, 0x18) == 0); cid(x + 0x20); }
static void data(P x) { C(I(x, 0) == 1 && I(x, 4) == rat && I(x, 8) == 0 && I(x, 0xc) == 20); cid(x + 0x10); if (ty == 3) C(I(Q(x + 0x10, 0x38), 0x24) == 0x1c); }
static void sig(P x) {
    C(I(x, 0) == 99 && I(x, 4) == (lte ? 99 : 0)); C(I(x, 0xc) == -1 && I(x, 0x10) == -1 && I(x, 0x14) == -1 && I(x, 0x18) == -1 && I(x, 0x1c) == -1);
    if (lte) C(I(x, 0x20) == 30 && I(x, 0x24) == 95 && I(x, 0x28) == 11 && I(x, 0x2c) == 120 && I(x, 0x30) == NONE && I(x, 0x34) == 4); else C(I(x, 0x20) == 99 && I(x, 0x24) == NONE && I(x, 0x28) == NONE && I(x, 0x2c) == NONE);
    printf("  3G %d %d %d %d, 5G %d %d %d %d %d %d\n", I(x, 0x44), I(x, 0x48), I(x, 0x4c), I(x, 0x50), I(x, 0x54), I(x, 0x58), I(x, 0x5c), I(x, 0x60), I(x, 0x64), I(x, 0x68));
    C(I(x, 0x44) == 99 && I(x, 0x48) == 99 && I(x, 0x4c) == 255 && I(x, 0x50) == 255); for (int o = 0x54; o <= 0x68; o += 4) C(I(x, o) == NONE);
}
static void crash(int, siginfo_t *i, void *u) { uintptr_t pc = ((ucontext_t *)u)->uc_mcontext.pc, lr = ((ucontext_t *)u)->uc_mcontext.regs[30]; Dl_info a, b; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); dladdr((void *)pc, &a); dladdr((void *)lr, &b);
    printf("CRASH addr %p pc %s+%lx lr %s+%lx\n", i->si_addr, a.dli_fname, pc - (uintptr_t)a.dli_fbase, b.dli_fname, lr - (uintptr_t)b.dli_fbase); _Exit(9); }
static void none(P) {}
// 簡訊：收到的內容、送出的結果、簡訊中心號碼（後兩個是外殼的全域函式，經過 radioService[0]）
static int gi; static Ret capi(void *, int type, P v) { gi++; static const unsigned char w[4] = {7, 0x91, 0xab, 0xcd}; C(type == 1 || type == 0); C(I(v, 8) == 4 && Q(v, 0) && !memcmp(Q(v, 0), w, 4)); Ret r; memset(&r, 0, sizeof r); return r; }
static void sms() {
    P NEW = "_ZN5radio9newSmsIndEiii9RIL_ErrnoPvm", SMSC = "_ZN5radio22getSmscAddressResponseEiii9RIL_ErrnoPvm", SEND = "_ZN9RadioImpl15sendSmsResponseEiii9RIL_ErrnoPvm"; typedef void (*G)(int, int, int, int, void *, size_t);
    void **svc = (void **)dlsym(h, "radioService"); G ni = (G)dlsym(h, NEW), sc = (G)dlsym(h, SMSC); C(svc && ni && sc); if (!svc || !ni || !sc) return; alignas(16) static char b[CONV_MAX]; const void *o; size_t z;
    static struct { int ref; P ack; int e, x; } a = {42, nullptr, 0x5555, 0x5555}; puts("sms send"); run(SEND, false, 0x10, 0x128, 25, &a, 24, [](P x) { C(I(x, 0) == 42 && S(x, 8, "") && I(x, 0x18) == -1); });
    a.ack = "0001AB"; run(SEND, false, 0x10, 0x128, 26, &a, 24, [](P x) { C(I(x, 0) == 42 && S(x, 8, "0001AB") && I(x, 0x18) == -1); }); run(SEND, false, 0x10, 0x128, 25, nullptr, 0, none, 2);
    void *keep = svc[0]; memset(self, 0, sizeof self); void *q = own, *p = obj; memcpy(self, &q, 8); memcpy(self + 0x10, &p, 8); memcpy(self + 0x18, &p, 8); svc[0] = self;
    puts("sms receive"); vt[0x80 / 8] = (void *)capi; C(conv_unsol(1003, "0791ABCD", 9, b, &o, &z)); ni(0, 0, 0, 0, (void *)o, z); C(gi == 1); vt[0x80 / 8] = nullptr;
    puts("sms centre"); static P num = "\"+000\",145"; vt[0x330 / 8] = (void *)cap; got = 0; want = [](P x) { C(S(x, 0, num)); }; C(!conv_response(100, num, strlen(num), b, &o, &z)); sc(0, 0, 5, 0, (void *)o, z); C(got == 1 && rerr == 0); vt[0x330 / 8] = nullptr; svc[0] = keep;
}
// 上網：位址、DNS、閘道都要變成分開的項目
struct DC { int st, re, cid, ac; P ty, ifn, ad, dn, gw, pc; };
static DC dc[2] = {{0, -1, 1, 2, "IPV4V6", "rmnet_data0", "10.1.2.3 2001:db8::5", "1.1.1.1 2001:db8::1", "10.1.2.4 fe80::1", ""}, {0, -1, 2, 1, "IPV6", "rmnet_data1", "2001:db8::7", "2001:db8::1", "fe80::1", "2001:db8::9 2001:db8::a"}};
static void one4(P x, int i) { C(I(x, 0) == 0 && I(x, 4) == -1 && I(x, 8) == i + 1 && I(x, 12) == 2 - i && I(x, 0x10) == (i ? 1 : 2) && S(x, 0x18, i ? "rmnet_data1" : "rmnet_data0") && I(x, 0x68) == 1500);
    static const P w[2][4][2] = {{{"10.1.2.3/29", "2001:db8::5/64"}, {"1.1.1.1", "2001:db8::1"}, {"10.1.2.4", "fe80::1"}, {nullptr, nullptr}}, {{"2001:db8::7/64", nullptr}, {"2001:db8::1", nullptr}, {"fe80::1", nullptr}, {"2001:db8::9", "2001:db8::a"}}};
    for (int j = 0; j < 4; j++) { int k = 0; while (k < 2 && w[i][j][k]) k++; P v = Q(x, 0x28 + j * 16); C(I(x, 0x30 + j * 16) == k); for (int m = 0; m < k && v && m < I(x, 0x30 + j * 16); m++) C(S(v, m * 16, w[i][j][m])); } }
static int li; static Ret capl(void *, int, P v) { li++; C(I(v, 8) == 2); P a = Q(v, 0); if (a && I(v, 8) == 2) { one4(a, 0); one4(a + 0x70, 1); } Ret r; memset(&r, 0, sizeof r); return r; }
static void net() {
    P SET = "_ZN14RadioImpl_V1_421setupDataCallResponseEiii9RIL_ErrnoPvm", LIST = "_ZN9RadioImpl23getDataCallListResponseEiii9RIL_ErrnoPvm", IND = "_ZN14RadioImpl_V1_422dataCallListChangedIndEiii9RIL_ErrnoPvm";
    puts("data call"); for (int i = 0; i < 2; i++) { static int k; k = i; run(SET, false, 0x68, 0x538, 27, &dc[i], O_CALL, [](P x) { one4(x, k); }); }
    static DC f = {33, 0, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}; run(SET, false, 0x68, 0x538, 27, &f, O_CALL, [](P x) { C(I(x, 0) == 33 && I(x, 12) == 0 && I(x, 0x30) == 0); }); run(SET, false, 0x68, 0x538, 27, nullptr, 0, none, 2);
    puts("data call list"); run(LIST, false, 0x10, 0x210, 57, dc, 2 * O_CALL, [](P v) { C(I(v, 8) == 2); P x = Q(v, 0); for (int i = 0; x && i < 2; i++, x += 0x78) C(I(x, 8) == i + 1 && S(x, 0x10, i ? "IPV6" : "IPV4V6") && S(x, 0x20, i ? "rmnet_data1" : "rmnet_data0") && S(x, 0x30, i ? "2001:db8::7/64" : "10.1.2.3/29 2001:db8::5/64") && S(x, 0x40, i ? "2001:db8::1" : "1.1.1.1 2001:db8::1") && I(x, 0x70) == 1500); });
    run(LIST, false, 0x10, 0x210, 57, nullptr, 0, [](P v) { C(I(v, 8) == 0); });
    puts("data call change"); typedef void (*F6)(void *, int, int, int, int, void *, size_t); F6 ind = (F6)dlsym(h, IND); C(ind != nullptr); if (!ind) return;
    char *b = (char *)calloc(1, conv_space(1010, 2 * O_CALL)); const void *o; size_t z; C(conv_unsol(1010, dc, 2 * O_CALL, b, &o, &z)); memset(self, 0, sizeof self); void *q = own, *p = obj; memcpy(self, &q, 8); memcpy(self + 0x70, &p, 8); vt[0x230 / 8] = (void *)capl; ind(self, 0, 0, 0, 0, (void *)o, z); C(li == 1); vt[0x230 / 8] = nullptr; free(b);
}
int main(int c, char **v) {
    setvbuf(stdout, nullptr, _IONBF, 0); struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = crash; sa.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &sa, nullptr); sigaction(SIGABRT, &sa, nullptr); sigaction(SIGTRAP, &sa, nullptr); sigaction(SIGILL, &sa, nullptr);
    h = dlopen(c > 1 ? v[1] : "/vendor/lib64/libril_sem.so", RTLD_NOW); if (!h) { printf("LOAD FAILED %s\n", dlerror()); return 2; } puts("libril_sem loaded");
    for (auto s : {"RIL_startEventLoop", "rilc_configure_thread_pool", "rilc_thread_pool", "RIL_register", "RIL_onRequestComplete", "RIL_onUnsolicitedResponse"}) C(dlsym(h, s) != nullptr);
    P ICC = "_ZN14RadioImpl_V1_424getIccCardStatusResponseEiii9RIL_ErrnoPvm", SICC = "_ZN16SehRadioImpl_2_124getIccCardStatusResponseEiii9RIL_ErrnoPvm", SIG = "_ZN14RadioImpl_V1_425getSignalStrengthResponseEiii9RIL_ErrnoPvm", VO = "_ZN14RadioImpl_V1_233getVoiceRegistrationStateResponseEiii9RIL_ErrnoPvm", DA = "_ZN14RadioImpl_V1_432getDataRegistrationStateResponseEiii9RIL_ErrnoPvm";
    static struct { int h[6]; struct { int f[4]; P a, l; int t[8]; } app[8]; } s = {{1, 3, 0, -1, 1, 2}, {{{2, 5, 1}, "A000000087100287", "USIM", {0, 3, 1, 3, 10, 2, 9, 7}}, {{5, 5, 1}, "A000000087100488", "ISIM", {0, 3, 1, 3, 10, 2, 9, 7}}}}; static_assert(sizeof s == O_SIM, "");
    puts("SIM"); run(ICC, false, 0x68, 0x518, 1, &s, O_SIM, [](P x) { sims(x, 0x40, false); }); puts("SIM samsung"); run(SICC, true, 0x30, 0x1c0, 20001, &s, O_SIM, [](P x) { sims(x, 0x58, true); });
    puts("signal"); static int g[14] = {99, 0, -1, -1, -1, -1, -1, 30, 95, 11, 120, -1, 4, 0}; lte = true; run(SIG, false, 0x68, 0x550, 19, g, 56, sig); lte = false; run(SIG, false, 0x68, 0x550, 19, g, 28, sig);
    puts("registration"); const void *o; size_t z; char b[CONV_MAX]; static P op[3] = {"TW Mobile", "TWM", "46697"};
    for (int k = 0; k < 2; k++) { if (k) conv_response(22, op, 24, b, &o, &z); named = k;
        static const struct { P r; int rat, ty; } R[] = {{"14", 14, 3}, {"19", 19, 3}, {"3", 3, 4}, {"15", 15, 4}, {"2", 2, 1}, {"0", 0, 0}, {"18", 18, 0}};
        for (auto &r : R) { rat = r.rat; ty = r.ty; P cell = ty == 1 ? "3b21" : "00d3b217"; P vs[15] = {"1", "2af9", cell, r.r, "", "", "", "0", "", "", "0", "0", "0", "0", "1a"}, ds[11] = {"1", "2af9", cell, r.r, nullptr, "20", "0x2af9", "0x1c", "0x00d3b217", "", ""};
            run(VO, false, 0x38, 0x4d0, 20, vs, 120, voice);
            if (ty != 4) run(DA, false, 0x68, 0x510, 21, ds, 88, data); else { ds[6] = ds[7] = ds[8] = ""; static auto w = [](P x) { C(I(x, 4) == rat); P l = Q(x + 0x10, 0x18); C(l && I(l, 0x24) == 0xd3b217 && I(l, 0x28) == NONE); }; run(DA, false, 0x68, 0x510, 21, ds, 88, [](P x) { w(x); }); } } }
    sms(); net();
    puts("cells"); { static int ce[4][18] = {{3, 1, 3, 0, 5, 0, 466, 97, 12345678, 321, 11001, 20, 107, 11, 0x7fffffff, 0x7fffffff, 5}, {3, 0, 3, 0, 5, 0, 0x7fffffff, 0x7fffffff, 0x7fffffff, 88, 0x7fffffff, 99, 120, 14, 0x7fffffff, 0x7fffffff, 0x7fffffff}, {4, 0, 3, 0, 5, 0, 466, 1, 700, 7654321, 300, 12, 3}, {1, 0, 3, 0, 5, 0, 466, 1, 800, 4321, 15, 2}};
        run("_ZN14RadioImpl_V1_423getCellInfoListResponseEiii9RIL_ErrnoPvm", false, 0x68, 0x508, 109, ce, sizeof ce, [](P v) { P x = Q(v, 0); C(x && I(v, 8) == 4); if (!x) return; auto B = [](P p, int o) { return (unsigned char)p[o]; };
            C(B(x, 0) == 1 && I(x, 4) == 1 && B(x, 8) == 4); P u = x + 0x10; C(S(u, 0, "466") && S(u, 0x10, "97") && I(u, 0x20) == 12345678 && I(u, 0x24) == 321 && I(u, 0x28) == 11001 && S(u, 0x40, "TWM") && S(u, 0x30, "TW Mobile") && I(u, 0x58) == 20 && I(u, 0x5c) == 107 && I(u, 0x60) == 11 && I(u, 0x6c) == 5);
            x += 0x88; u = x + 0x10; C(!B(x, 0) && I(x, 4) == 0 && B(x, 8) == 4 && S(u, 0, "") && S(u, 0x10, "") && I(u, 0x20) == NONE && I(u, 0x24) == 88 && I(u, 0x5c) == 120 && I(u, 0x60) == 14);
            x += 0x88; u = x + 0x10; C(!B(x, 0) && B(x, 8) == 2 && S(u, 0, "466") && S(u, 0x10, "01") && I(u, 0x20) == 700 && I(u, 0x24) == 7654321 && I(u, 0x28) == 300 && I(u, 0x50) == 12);
            x += 0x88; u = x + 0x10; C(!B(x, 0) && B(x, 8) == 0 && S(u, 0, "466") && I(u, 0x20) == 800 && I(u, 0x24) == 4321 && I(u, 0x50) == 15 && I(u, 0x54) == 2); });
        run("_ZN14RadioImpl_V1_423getCellInfoListResponseEiii9RIL_ErrnoPvm", false, 0x68, 0x508, 109, nullptr, 0, [](P v) { C(I(v, 8) == 0); }); }
    puts("VoLTE support"); { static int w; conv_vops = [](int k) { return w >> k & 1; }; P ds[11] = {"1", "2af9", "00d3b217", "14", nullptr, "20", "0x2af9", "0x1c", "0x00d3b217", "", ""}; for (int i = 0; i < 4; i++) { w = i; run(DA, false, 0x68, 0x510, 21, ds, 88, [](P x) { printf("  vops %d:", w); for (int j = 0x64; j < 0x70; j++) printf(" %02x", (unsigned char)x[j]); puts(""); C(x[0x68] == 1 && x[0x69] == (w & 1) && x[0x6a] == (w >> 1) && !x[0x6b] && !x[0x6c] && !x[0x6d]); }); } conv_vops = nullptr; }
    puts("radio off"); { const void *r; size_t l; C(conv_off(20, 0, &r, &l)); run(VO, false, 0x38, 0x4d0, 20, r, l, [](P x) { C(I(x, 0) == 0 && I(x, 4) == 0); }); C(conv_off(21, 0, &r, &l)); run(DA, false, 0x68, 0x510, 21, r, l, [](P x) { C(I(x, 0) == 0 && I(x, 4) == 0); }); }
    puts("calls"); { static struct { int t, dom, n, x; const P *e; } de = {0, 1, 1, 0, nullptr}; static const P ex[1] = {"k=v"}; de.e = ex;      // 3G／CDMA 通話清單
        static struct { int st, ix, toa; char mp, mt, als, vo, z, pr, z2[6]; P nu; int np, p1; P na; int nn, p2; const void *uu, *de; } oc[2] = {{0, 0x101, 145, 1, 0, 1, 1, 9, 1, {}, "+000", 0, 0, "N", 1, 0, nullptr, &de}, {5, 2, 129, 0, 1, 0, 1, 9, 0, {}, nullptr, 2, 0, nullptr, 2, 0, nullptr, nullptr}}; static_assert(sizeof oc[0] == O_VCALL, "");
        static const void *pp[2] = {&oc[0], &oc[1]}; static size_t st; auto w = [](P v) { C(I(v, 8) == 2); P x = Q(v, 0); if (!x || I(v, 8) != 2) return;
            C(I(x, 0) == 0 && I(x, 4) == 1 && I(x, 8) == 145 && x[0xc] == 1 && x[0xd] == 0 && x[0xe] == 1 && x[0xf] == 1 && x[0x10] == 1 && S(x, 0x18, "+000") && I(x, 0x28) == 0 && S(x, 0x30, "N") && I(x, 0x40) == 1 && I(x, 0x50) == 0 && I(x, 0x58) == 0);
            if (st == 0x70) { P d = Q(x, 0x60); C(I(x, 0x68) == 1 && d && I(d, 0) == 0 && I(d, 0x10) == 1 && S(Q(d, 8), 0, "k=v")); }
            x += st; C(I(x, 0) == 5 && I(x, 4) == 2 && I(x, 8) == 129 && !x[0xc] && x[0xd] == 1 && !x[0xe] && x[0xf] == 1 && !x[0x10] && S(x, 0x18, "") && I(x, 0x28) == 2 && S(x, 0x30, "") && I(x, 0x40) == 2 && I(x, 0x50) == 0); if (st == 0x70) C(I(x, 0x68) == 0); };
        P C12 = "_ZN14RadioImpl_V1_223getCurrentCallsResponseEiii9RIL_ErrnoPvm", CSE = "_ZN12SehRadioImpl23getCurrentCallsResponseEiii9RIL_ErrnoPvm"; auto z0 = [](P v) { C(I(v, 8) == 0); };
        st = 0x60; run(C12, false, 0x38, 0x4c0, 9, pp, 16, w); run(C12, false, 0x38, 0x4c0, 9, nullptr, 0, z0); puts("calls samsung"); st = 0x70; run(CSE, true, 0x10, 0x80, 20009, pp, 16, w); run(CSE, true, 0x10, 0x80, 20009, nullptr, 0, z0);
        void **svc = (void **)dlsym(h, "radioService"); typedef void (*G)(int, int, int, int, void *, size_t); G lf = (G)dlsym(h, "_ZN5radio28getLastCallFailCauseResponseEiii9RIL_ErrnoPvm"), cs = (G)dlsym(h, "_ZN5radio27getCDMASubscriptionResponseEiii9RIL_ErrnoPvm"); C(svc && lf && cs);
        if (svc && lf) { puts("call end"); void *keep = svc[0]; memset(self, 0, sizeof self); void *q = own, *p = obj; memcpy(self, &q, 8); memcpy(self + 0x10, &p, 8); svc[0] = self; static struct { int c, x; P s; } fc = {16, 0, "0,0"}; alignas(16) static char bb[CONV_MAX]; const void *o; size_t z;
            vt[0xf0 / 8] = (void *)cap; got = 0; want = [](P x) { C(I(x, 0) == 16 && S(x, 8, "0,0")); }; C(!conv_response(18, &fc, 16, bb, &o, &z)); lf(0, 0, 5, 0, (void *)o, z); C(got == 1 && rerr == 0); vt[0xf0 / 8] = nullptr; svc[0] = keep; } }
    puts("errors"); for (int e : {1, 6}) { run(ICC, false, 0x68, 0x518, 1, nullptr, 0, none, e); run(SICC, true, 0x30, 0x1c0, 20001, nullptr, 0, none, e); run(SIG, false, 0x68, 0x550, 19, nullptr, 0, none, e); run(VO, false, 0x38, 0x4d0, 20, nullptr, 0, none, e); run(DA, false, 0x68, 0x510, 21, nullptr, 0, none, e); }
    printf("real shell: %d checks, %d failures\n", n, bad); fflush(stdout); _Exit(!!bad);
}

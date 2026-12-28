/* SPDX-License-Identifier: GPL-2.0-only */
/* 格式轉換測試：位置照反組譯的外殼函式讀回來 */
#include "../conv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
static int n, bad;
#define C(e) do { n++; if (!(e)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #e); } } while (0)
static int I(const void *b, size_t o) { int v; memcpy(&v, (const char *)b + o, 4); return v; }
static const char *S(const void *b, size_t o) { const char *p; memcpy(&p, (const char *)b + o, 8); return p; }
#define CS(o) ((const char *)out + (o))
static int vv[2]; static int vp(int w) { return vv[w]; }
int main(void) {
    void *b = malloc(CONV_MAX); const void *out; size_t z; int e;
    /* 無線電關著時的代答 */
    { const void *r = NULL; size_t l = 0; for (int q = 0; q < 200; q++) C(conv_off(q, 0, &r, &l) == (q == 20 || q == 21 || q == 22 || q == 45));
      C(conv_off(20, 0, &r, &l) && !conv_response(20, r, l, b, &out, &z) && z == 0x460 && I(out, 0) == 0 && I(out, 4) == 0);
      C(conv_off(21, 0, &r, &l) && !conv_response(21, r, l, b, &out, &z) && z == 0x470 && I(out, 0) == 0 && I(out, 4) == 0 && I(out, 8) == 0 && I(out, 12) == 4 && !CS(0x438)[0] && !CS(0x439)[0]);
      C(conv_off(22, 0, &r, &l) && !conv_response(22, r, l, b, &out, &z) && z == 24 && !*S(out, 0) && !*S(out, 8) && !*S(out, 16));
      for (int m = 0; m < 2; m++) C(conv_off(45, m, &r, &l) && !conv_response(45, r, l, b, &out, &z) && z == 4 && I(out, 0) == m); }
    /* SIM：舊格式 24 + 8 x 64 */
    char *o = calloc(1, 0x218); int h[6] = {1, 3, 0, -1, 1, 2}; memcpy(o, h, 24);
    for (int a = 0; a < 2; a++) { int f[3] = {2 + a * 3, 5, 0}; const char *p[2] = {a ? "AID1" : "AID0", "LBL"}; int t[8] = {0, 3, 1, 3 + a, 10, 2, 9, 7}; memcpy(o + 24 + a * 64, f, 12); memcpy(o + 24 + a * 64 + 16, p, 16); memcpy(o + 24 + a * 64 + 32, t, 32); }
    C(conv_response(1, o, 0x218, b, &out, &z) == 0 && z == 0x1b8);
    C(I(out, 0) == 1 && I(out, 4) == 3 && I(out, 8) == 0 && I(out, 12) == -1 && I(out, 16) == 1 && I(out, 20) == 2);
    for (int a = 0; a < 2; a++) { size_t q = 0x18 + a * 0x30; C(I(out, q) == 2 + a * 3 && I(out, q + 4) == 5 && !strcmp(S(out, q + 16), a ? "AID1" : "AID0") && !strcmp(S(out, q + 24), "LBL") && I(out, q + 36) == 3 && I(out, q + 40) == 1); }
    C(I(out, 0x198) == 0 && !*S(out, 0x1a0) && !*S(out, 0x1a8));
    C(conv_response(20001, o, 0x218, b, &out, &z) == 0 && z == 0x278);
    for (int a = 0; a < 2; a++) { size_t q = 0x18 + a * 0x48; C(I(out, q) == 2 + a * 3 && !strcmp(S(out, q + 16), a ? "AID1" : "AID0") && I(out, q + 0x24) == 3 && I(out, q + 0x28) == 1 && I(out, q + 0x30) == 3 + a && I(out, q + 0x34) == 10 && I(out, q + 0x38) == 2 && I(out, q + 0x3c) == 9 && I(out, q + 0x40) == 7); }
    C(I(out, 0x258) == 0 && !*S(out, 0x260) && !*S(out, 0x268) && !*S(out, 0x270));
    h[2] = 7; memcpy(o, h, 24); C(!conv_response(1, o, 0x218, b, &out, &z) && I(out, 8) == -1);      /* 索引超出範圍 */
    h[5] = 9; memcpy(o, h, 24); C(conv_response(1, o, 0x218, b, &out, &z)); h[5] = -1; memcpy(o, h, 24); C(conv_response(1, o, 0x218, b, &out, &z));
    C(conv_response(1, o, 0x217, b, &out, &z)); C(conv_response(1, NULL, 0, b, &out, &z)); free(o);
    /* 電信名稱 */
    const char *op[3] = {"TW Mobile", "TWM", "46697"}; C(!conv_response(22, op, 24, b, &out, &z) && z == 24 && out == (void *)op); C(conv_response(22, op, 16, b, &out, &z));
    /* 通話註冊：4G */
    const char *v[15] = {"1", "2af9", "00d3b217", "14", "0", "0", "0", "0", "0", "0", "0", "0", "0", "0", "ffff"};
    C(!conv_response(20, v, 120, b, &out, &z) && z == 0x460); C(I(out, 0) == 1 && I(out, 4) == 14 && I(out, 0x18) == 0 && I(out, 0x20) == 3);
    C(!strcmp(CS(0x28), "466") && !strcmp(CS(0x2c), "97") && I(out, 0x30) == 0xd3b217 && I(out, 0x34) == NONE && I(out, 0x38) == 0x2af9 && I(out, 0x3c) == NONE && !strcmp(CS(0x28 + 0x218), "TW Mobile") && !strcmp(CS(0x28 + 0x18), "TWM") && I(out, 0x28 + 0x418) == NONE);
    C(I(out, 0x450) == 0 && CS(0x458)[0] == 0);
    v[3] = "3"; v[14] = "1a"; C(!conv_response(20, v, 120, b, &out, &z) && I(out, 0x20) == 4 && I(out, 0x30) == 0x2af9 && I(out, 0x34) == 0xd3b217 && I(out, 0x38) == 0x1a);
    v[3] = "2"; C(!conv_response(20, v, 120, b, &out, &z) && I(out, 0x20) == 1 && I(out, 0x34) == NONE && (unsigned char)CS(0x28 + 0x14)[0] == 0xff && !strcmp(CS(0x28 + 0x215), "TW Mobile"));
    v[0] = "2"; v[3] = "0"; v[1] = ""; v[2] = NULL; C(!conv_response(20, v, 120, b, &out, &z) && I(out, 0) == 2 && I(out, 0x20) == 0);
    C(conv_response(20, v, 24, b, &out, &z)); C(conv_response(20, v, 121, b, &out, &z)); C(conv_response(20, NULL, 0, b, &out, &z));
    /* 上網註冊 */
    const char *d[11] = {"1", "2af9", "00d3b217", "14", NULL, "20", "0x2af9", "0x01c", "0x00d3b217", "", "0"};
    C(!conv_response(21, d, 88, b, &out, &z) && z == 0x470 && I(out, 0) == 1 && I(out, 4) == 14 && I(out, 8) == 0 && I(out, 12) == 20 && I(out, 0x10) == 3);
    C(I(out, 0x20) == 0xd3b217 && I(out, 0x24) == 0x1c && I(out, 0x28) == 0x2af9 && !strcmp(CS(0x18), "466")); for (int i = 0x438; i < 0x470; i++) C(CS(i)[0] == 0);
    d[0] = "abc"; d[1] = "ffffffff"; d[6] = NULL; d[8] = "ffffffff"; C(!conv_response(21, d, 88, b, &out, &z) && I(out, 0) == 4 && I(out, 0x28) == NONE && I(out, 0x20) == 0xd3b217);
    char lg[700]; memset(lg, 'x', 699); lg[699] = 0; conv_operator(lg, lg, "310410"); C(!conv_response(21, d, 88, b, &out, &z) && !strcmp(CS(0x18), "310") && !strcmp(CS(0x1c), "410")); conv_operator("a", "b", "46x97"); C(!conv_response(21, d, 88, b, &out, &z) && !*CS(0x18));
    /* 訊號：14 個數字 */
    int g[14] = {99, 0, -1, -2, -3, -4, -5, 30, 95, 11, 120, 9, 4, 55};
    C(!conv_response(19, g, 56, b, &out, &z) && z == 0x84 && I(out, 0) == 99 && I(out, 4) == 99 && I(out, 0xc) == -1 && I(out, 0x1c) == -5 && I(out, 0x20) == 30 && I(out, 0x24) == 95 && I(out, 0x28) == 11 && I(out, 0x2c) == 120 && I(out, 0x30) == 9 && I(out, 0x34) == 4);
    C(I(out, 0x3c) == NONE && I(out, 0x40) == 99 && I(out, 0x44) == 99 && I(out, 0x48) == 255 && I(out, 0x4c) == 255 && I(out, 0x50) == -NONE && I(out, 0x58) == NONE && I(out, 0x64) == NONE);
    C(!conv_response(19, g, 48, b, &out, &z) && I(out, 0x34) == NONE); C(!conv_response(19, g, 28, b, &out, &z) && I(out, 0x20) == 99 && I(out, 0x24) == NONE); C(conv_response(19, g, 24, b, &out, &z));
    C(conv_unsol(1009, g, 56, b, &out, &z) && z == 0x84 && I(out, 0x24) == 95); C(!conv_unsol(1009, g, 8, b, &out, &z));
    {
    /* 有 4G 時 2G 欄位要是 99，RSRQ 一律正數；格數：原廠放在第二個數字 */
    int32_t q[7]; int hh[14] = {99, 0x200063, -1, -1, -1, -1, -1, 21, 107, -3, -48, -1, 0x55, NONE};    /* 手機上的真實樣子：第二個數字 = 錯誤率 99 | 0x2000 << 8 */
#define LV(l) (99 | (l) << 8)
    C(!conv_response(19, hh, 56, b, &out, &z) && I(out, 0) == 99 && I(out, 4) == 99 && I(out, 0x20) == 21 && I(out, 0x24) == 107 && I(out, 0x28) == 3 && I(out, 0x2c) == -48);
    C(conv_bars(hh, 56, q) && q[5] == 2 && !q[0] && !q[1] && !q[2] && !q[3] && !q[4] && !q[6]);
    for (int l = 0; l < 16; l++) { hh[1] = LV(l << 12); C(conv_bars(hh, 56, q) && q[5] == (l > 4 ? 4 : l) && !q[2]); }
    hh[1] = LV(0x3002); hh[0] = 0x4000 | 9; C(conv_bars(hh, 56, q) && q[5] == 3 && !q[2]);                          /* 第一個數字不影響 4G 格數 */
    hh[8] = NONE; static const int as[][3] = {{0, 0, 0}, {2, 0, 0}, {3, 0, 1}, {5, 0, 2}, {8, 0, 3}, {12, 0, 4}, {31, 0, 4}, {99, 0, 0}, {31, 1, 1}, {99, 3, 3}, {5, 9, 4}};
    for (unsigned i = 0; i < sizeof as / 12; i++) { hh[0] = as[i][0]; hh[1] = LV(as[i][1]); C(conv_bars(hh, 56, q) && q[2] == as[i][2] && q[3] == as[i][2] && !q[5]); C(!conv_response(19, hh, 56, b, &out, &z) && I(out, 0) == hh[0] && I(out, 4) == 99); }
    hh[1] = 5 | 0x200 << 8; C(!conv_response(19, hh, 56, b, &out, &z) && I(out, 4) == 5);
    C(!conv_bars(NULL, 0, q) && !conv_bars(hh, 8, q));
    }
    /* 網路時間 */
    const char *t = "26/12/27,10:30:15+32,00,46697,1"; C(conv_unsol(1008, t, strlen(t) + 1, b, &out, &z) && !strcmp(out, "26/12/27,10:30:15+32,00") && z == strlen(out) + 1);
    t = "26/12/27,10:30:15+32,00"; C(conv_unsol(1008, t, strlen(t), b, &out, &z) && !strcmp(out, t)); C(!conv_unsol(1008, "x", 2, b, &out, &z)); C(!conv_unsol(1008, NULL, 0, b, &out, &z));
    /* 只放行這些主動消息 */
    for (int i = 0; i < 60000; i++) { if (i == 1008 || i == 1009) continue; C(conv_unsol(i, NULL, 0, b, &out, &z) == (i == 1000 || i == 1001 || i == 1002 || i == 1010 || i == 1016 || i == 1018 || i == 1019 || i == 1024 || i == 1030 || i == 1033)); }
    /* 指令放行 */
    int zero = 0, one = 1, two = 2, k = 0; for (int i = 0; i < 60000; i++) { int r = conv_request(i, &one, 4, &e); if (r) { k++; C(r == (i == 20001 ? 1 : i == 20009 ? 9 : i)); C(!e); } else C(e == (conv_sms(i) || i == 125 ? E_GENERIC : E_UNSUPPORTED)); C(!r || conv_response(i, NULL, 0, b, &out, &z) != E_UNSUPPORTED); } C(k == 38);
    C(conv_request(23, &zero, 4, &e) == 23); C(!conv_request(23, &two, 4, &e) && e == 6); C(!conv_request(23, NULL, 0, &e) && e == 6);
    char io[0x38] = {0}; int cmds[] = {0xb0, 0xb2, 0xc0, 0xf2, 0xd6, 0xdc, 0x20, 0x24, 0x2c, 0}; for (int i = 0; i < 10; i++) { memcpy(io, &cmds[i], 4); C((conv_request(28, io, 0x38, &e) == 28) == (i < 4)); }
    memcpy(io, cmds, 4); const char *pin = "x"; memcpy(io + 0x28, &pin, 8); C(!conv_request(28, io, 0x38, &e)); C(!conv_request(28, io, 0x30, &e)); C(!conv_request(11, NULL, 0, &e));
    /* 簡訊：傳送 */
    { char big[515]; memset(big, 'A', 514); big[514] = 0; char ok[511]; memset(ok, '1', 510); ok[510] = 0;
    static const int sr[] = {25, 26, 20025, 20026}; const char *pd = "01000481ABCD0000";
    for (int i = 0; i < 4; i++) { int w = sr[i] % 20000; const char *a[2] = {NULL, pd};
        C(conv_request(sr[i], a, 16, &e) == w && !e); a[0] = ""; C(conv_request(sr[i], a, 16, &e) == w && !e); a[0] = "07ABCDEF00000019"; C(conv_request(sr[i], a, 16, &e) == w && !e);
        a[0] = "zz"; C(!conv_request(sr[i], a, 16, &e) && e == E_GENERIC); a[0] = "07ABCDEF0000001907ABCDEFAB"; C(!conv_request(sr[i], a, 16, &e)); a[0] = NULL;
        const char *bp[] = {NULL, "", "1", "123", "12 4", "12g4", big}; for (int j = 0; j < 7; j++) { a[1] = bp[j]; C(!conv_request(sr[i], a, 16, &e) && e == E_GENERIC); }
        a[1] = ok; C(conv_request(sr[i], a, 16, &e) == w); C(!conv_request(sr[i], a, 8, &e)); C(!conv_request(sr[i], NULL, 0, &e) && e);
        char rr[0x18]; memset(rr, 0x55, sizeof rr); int mr = 77; const char *ap = "0001"; memcpy(rr, &mr, 4); memcpy(rr + 8, &ap, 8);
        C(!conv_response(sr[i], rr, 0x18, b, &out, &z) && z == 0x18 && I(out, 0) == 77 && S(out, 8) == ap && I(out, 0x10) == -1 && I(out, 0x14) == 0);
        C(!conv_response(sr[i], NULL, 0, b, &out, &z) && z == 0x18 && !I(out, 0) && !S(out, 8)); C(!conv_response(sr[i], rr, 4, b, &out, &z) && z == 0x18 && !S(out, 8)); }
    uint8_t hx[4]; C(conv_hex("0aFf", 4, hx, 4) == 2 && hx[0] == 10 && hx[1] == 255); C(!conv_hex("0011223344", 10, hx, 4)); C(!conv_hex(NULL, 4, hx, 4));
    /* 確認、空間、簡訊中心 */
    int ak[2] = {1, 0}; C(conv_request(37, ak, 8, &e) == 37); C(!conv_request(37, ak, 4, &e)); ak[0] = 2; C(!conv_request(37, ak, 8, &e)); C(conv_request(102, &zero, 4, &e) == 102); C(!conv_request(102, &two, 4, &e)); C(conv_request(100, NULL, 0, &e) == 100);
    C(!conv_response(37, NULL, 0, b, &out, &z) && !out && !z); C(!conv_response(102, NULL, 0, b, &out, &z) && !out && !z);
    char sc[30] = "\"+000\",145"; C(!conv_response(100, sc, strlen(sc), b, &out, &z) && !strcmp(out, sc) && z == strlen(sc) + 1); C(conv_response(100, NULL, 0, b, &out, &z)); C(conv_response(100, sc, 0, b, &out, &z));
    static const int nw[] = {63, 64, 101, 106, 90, 91, 113, 20113}; for (int i = 0; i < 8; i++) C(!conv_request(nw[i], ak, 8, &e) && e == 6);      /* 不寫卡、不刪、不改簡訊中心 */
    /* 收到 */
    for (int i = 1003; i < 1005; i++) { const char *m = "0791AB01"; C(conv_unsol(i, m, 8, b, &out, &z) && z == 8 && !memcmp(out, m, 8)); C(conv_unsol(i, m, 9, b, &out, &z) && z == 8); C(!conv_unsol(i, m, 7, b, &out, &z)); C(!conv_unsol(i, "07zz", 4, b, &out, &z)); C(!conv_unsol(i, "", 1, b, &out, &z)); C(!conv_unsol(i, big, 514, b, &out, &z)); }
    C(conv_unsol(1005, &two, 4, b, &out, &z) && z == 4 && I(out, 0) == 2); C(!conv_unsol(1005, &two, 3, b, &out, &z)); }
    /* 亂數資料：不可越界（ASan） */
    srand(7); for (int i = 0; i < 200000; i++) { size_t l = (size_t)(rand() % 160); int *r = malloc(l + 1); for (size_t j = 0; j < l / 4; j++) r[j] = rand() - rand(); conv_response(19, r, l, b, &out, &z); conv_unsol(1009, r, l, b, &out, &z); char *x = (char *)r; for (size_t j = 0; j < l; j++) x[j] = (char)("0123456789/:,+-\0"[rand() % 16]); conv_unsol(1008, x, l, b, &out, &z); free(r); }
    static const char *w[] = {"", "0", "14", "ffff", "-1", "zz", "99999999999999999999", NULL, "3", "2"}; for (int i = 0; i < 200000; i++) { int l = rand() % 20; const char **q = malloc((size_t)l * 8 + 1); for (int j = 0; j < l; j++) q[j] = w[rand() % 10]; conv_response(20, q, (size_t)l * 8, b, &out, &z); conv_response(21, q, (size_t)l * 8, b, &out, &z); free(q); }
    {   /* 上網 */
    const char *a[19] = {"0", "0", "internet", "", "", "0", "2", "0", "17", "0", "0", "0", NULL, NULL, "1", "3", "1", "", ""}; struct conv_net q; const void *o; size_t k; int er;
    const char *rg[11] = {"1", "1", "2", "14"}; void *bb = calloc(1, CONV_MAX); C(!conv_response(21, rg, 88, bb, &o, &k));
    C(conv_request(27, a, 152, &er) == 27 && conv_args(27, a, 152, &q, &o, &k) && k == 56 && o == (void *)q.s);
    C(!strcmp(q.s[0], "16") && !strcmp(q.s[1], "0") && !strcmp(q.s[2], "internet") && !*q.s[3] && !*q.s[4] && !strcmp(q.s[5], "0") && !strcmp(q.s[6], "IPV4V6"));
    a[6] = "0"; a[5] = "3"; C(conv_args(27, a, 152, &q, &o, &k) && !strcmp(q.s[6], "IP") && !strcmp(q.s[5], "3")); a[6] = "1"; a[5] = "-1"; C(conv_args(27, a, 152, &q, &o, &k) && !strcmp(q.s[6], "IPV6") && !strcmp(q.s[5], "0"));
    rg[0] = "5"; C(!conv_response(21, rg, 88, bb, &o, &k)); C(conv_args(27, a, 152, &q, &o, &k) && !strcmp(q.s[6], "IP")); rg[0] = "1"; rg[3] = "0"; C(!conv_response(21, rg, 88, bb, &o, &k));      /* 漫遊用另一欄 */
    static const char *const T[4] = {"0", "4", "5", "16"}; for (int i = 1; i < 4; i++) { char t[8]; snprintf(t, 8, "%d", i); a[15] = t; C(conv_args(27, a, 152, &q, &o, &k) && !strcmp(q.s[0], T[i])); }
    for (int i = 0; i < 9; i++) if (i < 1 || i > 3) { char t[8]; snprintf(t, 8, "%d", i); a[15] = t; C(!conv_request(27, a, 152, &er) && er == 6); }
    a[15] = "3"; a[6] = "3"; C(!conv_request(27, a, 152, &er)); a[6] = NULL; C(conv_request(27, a, 152, &er) == 27); C(!conv_request(27, a, 56, &er) && !conv_request(27, NULL, 0, &er)); a[1] = a[2] = a[3] = a[4] = a[5] = NULL; C(conv_args(27, a, 152, &q, &o, &k) && !*q.s[2]);
    { static const char *const V[][2] = {{"4098", "2"}, {"2048", "2048"}, {"2", "2"}, {"0", "0"}, {"4097", "4097"}, {"40980", "40980"}, {"", ""}}; for (int i = 0; i < 7; i++) { a[1] = V[i][0]; C(conv_args(27, a, 152, &q, &o, &k) && !strcmp(q.s[1], V[i][1])); } a[1] = NULL; }
    const char *w[2] = {"1", "2"}; C(conv_request(41, w, 16, &er) == 41 && conv_args(41, w, 16, &q, &o, &k) && k == 16 && !strcmp(q.s[0], "1") && !strcmp(q.s[1], "1")); w[1] = "1"; C(conv_args(41, w, 16, &q, &o, &k) && !strcmp(q.s[1], "0")); w[0] = "x"; C(!conv_request(41, w, 16, &er)); w[0] = NULL; C(!conv_request(41, w, 16, &er)); C(!conv_request(41, w, 8, &er));
    C(conv_request(57, NULL, 0, &er) == 57);
    struct { int st, re, cid, ac; const char *ty, *ifn, *ad, *dn, *gw, *pc; } R[17]; memset(R, 0, sizeof R); C(sizeof R[0] == O_CALL);
    R[0].cid = 1; R[0].ac = 2; R[0].re = -1; R[0].ty = "IPV4V6"; R[0].ifn = "rmnet_data0"; R[0].ad = "10.1.2.3 2001:db8::5"; R[0].dn = "0.0.0.0 1.1.1.1 :: 2001:db8::1"; R[0].gw = "10.1.2.4 fe80::1"; R[0].pc = "";
    R[1].cid = 2; R[1].st = 33; R[1].ac = 9; for (int i = 2; i < 17; i++) { R[i].ac = 1; R[i].ifn = "rmnet_data7"; R[i].ad = "2001:db8::5/64"; }
    size_t sp = conv_space(27, 64); C(sp == N_CALL + CALL_TEXT && conv_space(1010, 0) == CONV_MAX && conv_space(1010, 17 * 64) == CONV_MAX && conv_space(20, 1024) == CONV_MAX);
    char *c = calloc(1, sp); C(!conv_response(27, R, 64, c, &o, &k) && k == N_CALL && o == c && conv_active(o, k) == 1);
    C(I(o, 0) == 0 && I(o, 4) == -1 && I(o, 8) == 1 && I(o, 12) == 2 && !strcmp(S(o, 0x10), "IPV4V6") && !strcmp(S(o, 0x18), "rmnet_data0") && !strcmp(S(o, 0x20), "10.1.2.3/29 2001:db8::5/64") && !strcmp(S(o, 0x28), "1.1.1.1 2001:db8::1") && !strcmp(S(o, 0x30), "10.1.2.4 fe80::1") && !*S(o, 0x38) && I(o, 0x48) == 1500 && I(o, 0x4c) == 1500 && I(o, 0x50) == 0);
    free(c); C(conv_response(27, R, 128, bb, &o, &k)); C(conv_response(27, R, 60, bb, &o, &k)); C(conv_response(27, NULL, 64, bb, &o, &k) && conv_response(27, NULL, 0, bb, &o, &k));
    c = calloc(1, conv_space(1010, 16 * 64)); C(conv_unsol(1010, R, 16 * 64, c, &o, &k) == 1 && k == 16 * (size_t)N_CALL && conv_active(o, k) == 15);
    { const char *z = (const char *)o + N_CALL; C(I(z, 0) == 33 && I(z, 12) == 0 && S(z, 0x10) && *S(z, 0x10) && !*S(z, 0x18) && !*S(z, 0x20)); z = (const char *)o + 15 * (size_t)N_CALL; C(!strcmp(S(z, 0x10), "IPV6") && !strcmp(S(z, 0x20), "2001:db8::5/64") && !strcmp(S(z, 0x18), "rmnet_data7")); } free(c);
    C(!conv_unsol(1010, R, sizeof R, bb, &o, &k)); C(conv_unsol(1010, NULL, 0, bb, &o, &k) == 1 && !o && !k); C(!conv_response(57, NULL, 0, bb, &o, &k) && !o && !k);
    for (int L = 0; L <= 300; L++) { char *lng = malloc((size_t)L + 1); for (int i = 0; i < L; i++) lng[i] = i % 4 == 3 ? ' ' : i % 2 ? ':' : '1'; lng[L] = 0; R[0].ad = R[0].dn = R[0].gw = R[0].pc = R[0].ifn = lng; c = calloc(1, sp); C(!conv_response(27, R, 64, c, &o, &k) && strlen(S(o, 0x20)) < 300 && strlen(S(o, 0x18)) < 16); free(c); free(lng); }
    { static const char *const V[][3] = {{"100.64.7.18", "100.64.7.17", "100.64.7.18/30"}, {"100.64.7.20", "100.64.7.21", "100.64.7.20/29"}, {"10.1.2.15", "10.1.2.16", "10.1.2.15/27"}, {"10.0.0.1", "10.255.255.254", "10.0.0.1/8"}, {"10.1.2.3", "11.1.2.4", "10.1.2.3"}, {"10.1.2.3", "10.1.2.3", "10.1.2.3"}, {"10.1.2.3", "", "10.1.2.3"}, {"10.1.2.3", NULL, "10.1.2.3"}, {"10.1.2.3", "0.0.0.0", "10.1.2.3"}, {"10.1.2.3", "fe80::1", "10.1.2.3"}, {"10.1.2.3/24", "10.1.2.4", "10.1.2.3/24"}, {"10.1.2.3", "10.1.2.400", "10.1.2.3"}, {"10.1.2.3", "fe80::1 10.1.2.4", "10.1.2.3/29"}, {"2001:db8::5", "10.1.2.4", "2001:db8::5/64"}};
      memset(R, 0, sizeof R); for (size_t i = 0; i < sizeof V / sizeof V[0]; i++) { R[0].ad = V[i][0]; R[0].gw = V[i][1]; c = calloc(1, sp); C(!conv_response(27, R, 64, c, &o, &k) && !strcmp(S(o, 0x20), V[i][2])); free(c); }
      for (int i = 0; i < 20000; i++) { unsigned x = 0x0a000000u | ((unsigned)rand() & 0xffffff), g = (x & ~1023u) | ((unsigned)rand() & 1023); char p1[20], p2[20]; snprintf(p1, 20, "10.%u.%u.%u", x >> 16 & 255, x >> 8 & 255, x & 255); snprintf(p2, 20, "10.%u.%u.%u", g >> 16 & 255, g >> 8 & 255, g & 255); R[0].ad = p1; R[0].gw = p2; c = calloc(1, sp); if (conv_response(27, R, 64, c, &o, &k)) C(0); const char *h = strchr(S(o, 0x20), '/'); if (x == g) C(!h); else { C(h != NULL); if (h) { unsigned m = ~0u >> atoi(h + 1); C((x | m) == (g | m) && (x & m) && (g & m) && (x & m) != m && (g & m) != m); } } free(c); } }
    free(bb); }
    {   /* 通話聲音指令 */
    uint8_t o[8]; unsigned ok = 0;
    for (int i = 0; i < 6; i++) { uint8_t q[6] = {8, 5, 0, 6, (uint8_t)i, (uint8_t)(i * 77)}; C(conv_sound(q, 6, o) && o[4] == i && o[1] == 5 && o[5] == 0); }
    { uint8_t q[7] = {8, 3, 0, 6, 2, 4}; C(conv_sound(q, 6, o) && o[4] == 2 && o[5] == 4); C(!conv_sound(q, 5, o) && !conv_sound(q, 7, o) && !conv_sound(NULL, 6, o)); }
    for (int f = 0; f < 256; f++) for (int j = 0; j < 256; j++) for (unsigned l = 0; l < 9; l++) { uint8_t q[9] = {(uint8_t)f, (uint8_t)j, 0, (uint8_t)l, 1, 1}; int r = conv_sound(q, l, o); if (r) ok++; if (r && !(f == 8 && (j == 3 || j == 5 || j == 10 || j == 11 || j == 13))) C(0); } C(ok == 5); }
    {   /* 附近基地台 */
    struct ce { int t, reg, ts, pad; uint64_t tm; int v[12]; } c[33]; C(sizeof c[0] == O_CELL); memset(c, 0, sizeof c); const void *o; size_t k; int er; char *bb = calloc(1, conv_space(109, sizeof c[0] * 32) + 16);
    const char *op[3] = {"TW Mobile", "TWM", "46697"}; char tmp[CONV_MAX]; C(!conv_response(22, op, 24, tmp, &o, &k));
    c[0] = (struct ce){3, 1, 3, 0, 5, {466, 97, 12345678, 321, 11001, 20, 107, 11, INT_MAX, INT_MAX, 5, 0}}; c[1] = (struct ce){3, 0, 3, 0, 5, {INT_MAX, INT_MAX, INT_MAX, 88, INT_MAX, 99, -120, -14, INT_MAX, INT_MAX, INT_MAX, 0}};
    c[2] = (struct ce){4, 0, 3, 0, 5, {466, 1, 700, 7654321, 300, 12, 3}}; c[3] = (struct ce){1, 1, 3, 0, 5, {310, 410, 800, 4321, 15, 2}}; c[4].t = 2; c[5].t = 5; c[6].t = 77;
    C(conv_request(109, NULL, 0, &er) == 109 && !er); C(conv_space(109, 0) == CONV_MAX && conv_space(109, 72) == CONV_MAX && conv_space(109, 72 * 32) == 32 * N_CELL && conv_space(109, 72 * 33) == CONV_MAX);
    C(!conv_response(109, c, 7 * 72, bb, &o, &k) && k == 4 * N_CELL && o == bb);
    const char *d = bb; C(I(d, 0) == 3 && I(d, 4) == 1 && I(d, 8) == 1 && !strcmp(d + 0x10, "466") && !strcmp(d + 0x14, "97") && I(d, 0x18) == 12345678 && I(d, 0x1c) == 321 && I(d, 0x20) == 11001 && I(d, 0x24) == INT_MAX && !strcmp(d + 0x28, "TWM") && !strcmp(d + 0x228, "TW Mobile") && I(d, 0x428) == INT_MAX);
    C(I(d, 0x42c) == 20 && I(d, 0x430) == 107 && I(d, 0x434) == 11 && I(d, 0x438) == INT_MAX && I(d, 0x43c) == INT_MAX && I(d, 0x440) == 5);
    d += N_CELL; C(I(d, 0) == 3 && !I(d, 4) && !I(d, 8) && !d[0x10] && !d[0x14] && I(d, 0x18) == INT_MAX && I(d, 0x1c) == 88 && I(d, 0x20) == INT_MAX && !d[0x28] && !d[0x228] && I(d, 0x428) == INT_MAX && I(d, 0x42c) == 99 && I(d, 0x430) == 120 && I(d, 0x434) == 14 && I(d, 0x440) == INT_MAX);
    d += N_CELL; C(I(d, 0) == 4 && !strcmp(d + 0x10, "466") && !strcmp(d + 0x14, "01") && I(d, 0x18) == 700 && I(d, 0x1c) == 7654321 && I(d, 0x20) == 300 && !d[0x28] && !d[0x228] && I(d, 0x428) == 12 && I(d, 0x42c) == 3 && I(d, 0x430) == 255 && I(d, 0x434) == 255);
    d += N_CELL; C(I(d, 0) == 1 && I(d, 4) == 1 && !strcmp(d + 0x10, "310") && !strcmp(d + 0x14, "410") && I(d, 0x18) == 800 && I(d, 0x1c) == 4321 && I(d, 0x20) == INT_MAX && !d[0x25] && !d[0x225] && I(d, 0x428) == 15 && I(d, 0x42c) == 2 && I(d, 0x430) == INT_MAX);
    C(!conv_response(109, NULL, 0, bb, &o, &k) && !o && !k); C(!conv_response(109, c + 4, 3 * 72, bb, &o, &k) && !o && !k); C(conv_response(109, c, 71, bb, &o, &k) == E_GENERIC && conv_response(109, c, sizeof c, bb, &o, &k) == E_GENERIC && conv_response(109, NULL, 72, bb, &o, &k) == E_GENERIC);
    for (int i = 0; i < 32; i++) c[i] = c[0]; C(!conv_response(109, c, 32 * 72, bb, &o, &k) && k == 32 * N_CELL && I((char *)bb + 31 * N_CELL, 0x18) == 12345678);
    unsigned x = 7; for (int i = 0; i < 3000; i++) { unsigned char *p = (unsigned char *)c; for (size_t j = 0; j < 5 * 72; j++) p[j] = (unsigned char)((x = x * 1103515245 + 12345) >> 16); for (int j = 0; j < 5; j++) c[j].t = j; C(!conv_response(109, c, 5 * 72, bb, &o, &k) && k == 3 * N_CELL); for (int j = 0; j < 3; j++) { const char *e = bb + j * N_CELL; C(strnlen(e + 0x10, 4) < 4 && strnlen(e + 0x14, 4) < 4); } }
    free(bb); }
    {   /* VoLTE：網路支援、SIM 驗證 */
    const char *rg[11] = {"1", "2af9", "00d3b217", "14"}; const void *o; size_t k; int er; char *bb = calloc(1, CONV_MAX);
    conv_vops = NULL; C(!conv_response(21, rg, 88, bb, &o, &k) && !bb[0x438] && !bb[0x439]);
    conv_vops = vp; for (int i = 0; i < 4; i++) { vv[0] = i & 1; vv[1] = i >> 1; static const char *const RT[] = {"14", "19", "3", "2", "0"}, *const RG[] = {"1", "5", "0", "2", "3"};
        for (int a = 0; a < 5; a++) for (int q = 0; q < 5; q++) { rg[0] = RG[q]; rg[3] = RT[a]; memset(bb, 0, CONV_MAX); C(!conv_response(21, rg, 88, bb, &o, &k) && k == N_DATA); int on = a < 2 && q < 2; C(bb[0x438] == (on ? vv[0] : 0) && bb[0x439] == (on ? vv[1] : 0)); for (int z = 0x43a; z < CONV_MAX; z++) C(!bb[z]); } }
    vv[0] = -1; vv[1] = 2; rg[0] = "1"; rg[3] = "14"; memset(bb, 0, CONV_MAX); C(!conv_response(21, rg, 88, bb, &o, &k) && !bb[0x438] && !bb[0x439]);
    struct { int t, p; const char *d, *a; } au = {129, 0, "EAAAAAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAA==", "A0000000871004"}; C(sizeof au == 0x18 && strlen(au.d) == 48);
    C(conv_request(125, &au, 0x18, &er) == 125 && !er); C(!conv_request(125, &au, 0x10, &er) && er == E_GENERIC); C(!conv_request(125, NULL, 0, &er) && er == E_GENERIC); au.a = NULL; C(!conv_request(125, &au, 0x18, &er)); au.a = "A0"; au.d = "short"; C(!conv_request(125, &au, 0x18, &er)); au.d = NULL; C(!conv_request(125, &au, 0x18, &er)); { char lg[60]; memset(lg, 'A', 59); lg[59] = 0; au.d = lg; C(!conv_request(125, &au, 0x18, &er)); }
    static const char *const H[][2] = {{"db0811", "2wgR"}, {"DB08", "2wg="}, {"db", "2w=="}, {"dc0e00112233", "3A4AESIz"}, {"2wgR", "2wgR"}, {"db0", "db0"}, {"", ""}, {NULL, NULL}};
    for (int i = 0; i < 8; i++) { struct { int a, b; const char *s; } r = {0x90, 0, H[i][0]}; memset(bb, 0, CONV_MAX); C(!conv_response(125, &r, 16, bb, &o, &k) && k == 16 && I(o, 0) == 0x90 && !I(o, 4)); const char *g = S(o, 8); C(H[i][1] ? g && !strcmp(g, H[i][1]) : !g); }
    { char big[600]; for (int L = 0; L <= 560; L++) { memset(big, 'a', (size_t)L); big[L] = 0; struct { int a, b; const char *s; } r = {0x98, 0x62, big}; memset(bb, 0, CONV_MAX); C(!conv_response(125, &r, 16, bb, &o, &k) && I(o, 4) == 0x62); C(L && L % 2 == 0 && L <= 512 ? strlen(S(o, 8)) == (size_t)(L / 2 + 2) / 3 * 4 : S(o, 8) == big); } }
    C(conv_response(125, bb, 8, bb, &o, &k) == E_GENERIC && conv_response(125, NULL, 0, bb, &o, &k) == E_GENERIC); conv_vops = NULL; free(bb); }
    {   /* 3G／CDMA 通話 */
    const void *o; size_t k; int er; struct { const char *a; int c, x; void *u, *d; } di = {"0912345678", 1, 0x5555, (void *)1, NULL}; struct { int t, dom, n, x; void *e; } cd = {0, 0x5a5a, 0, 0, NULL}; struct conv_net q; di.d = &cd;
    C(sizeof di == 0x20 && conv_request(10, &di, 0x18, &er) == 10 && !er && conv_request(20010, &di, 0x20, &er) == 10 && !er); C(!conv_request(10, &di, 0x20, &er) && er == 6 && !conv_request(20010, &di, 0x18, &er) && !conv_request(10, NULL, 0, &er));
    cd.t = 3; C(!conv_request(20010, &di, 0x20, &er) && er == 6); cd.t = 0; di.d = NULL; C(conv_request(20010, &di, 0x20, &er) == 10);
    C(conv_args(20010, &di, 0x20, &q, &o, &k) && k == 0x18 && !strcmp(S(o, 0), "0912345678") && I(o, 8) == 1 && !I(o, 12) && !S(o, 16)); C(conv_args(10, &di, 0x18, &q, &o, &k) && k == 0x18 && !S(o, 16));
    static const char *const good[] = {"1", "+886912345678", "*31#0912", "112", "123,456;7", "p5w5"}, *const nog[] = {"", "12 34", "a@b", "12%s", "12\n"}; for (int i = 0; i < 6; i++) { di.a = good[i]; C(conv_request(10, &di, 0x18, &er) == 10 && !er); } for (int i = 0; i < 5; i++) { di.a = nog[i]; C(!conv_request(10, &di, 0x18, &er) && er == 2); }
    char lg2[90]; memset(lg2, '1', 89); lg2[81] = 0; di.a = lg2; C(!conv_request(10, &di, 0x18, &er)); lg2[80] = 0; C(conv_request(10, &di, 0x18, &er) == 10); di.a = NULL; C(!conv_request(10, &di, 0x18, &er)); di.a = "1"; di.c = 3; C(!conv_request(10, &di, 0x18, &er)); di.c = -1; C(!conv_request(10, &di, 0x18, &er));
    char em[0x30]; memset(em, 0x5a, 0x30); memcpy(em, &(const char *){"000/1"}, 8); C(conv_request(205, em, 0x30, &er) == 10001 && !er && conv_args(205, em, 0x30, &q, &o, &k) && k == 0x18 && !I(o, 8) && !S(o, 16)); C(!conv_request(205, em, 0x18, &er));
    for (int i = 0; i < 20200; i++) { int c1 = i == 10 || i == 20010 || i == 205, c2 = (i >= 12 && i <= 17) || i == 40 || i == 52 || i == 72 || i == 84; C(conv_call(i) == (c1 ? 1 : c2 ? 2 : 0)); }
    static const int nd[] = {13, 14, 15, 16, 17, 18, 40, 50, 72, 79, 83, 84, 95, 99, 104, 108}; for (unsigned i = 0; i < 16; i++) C(conv_request(nd[i], NULL, 0, &er) == nd[i] && !er); C(conv_request(9, NULL, 0, &er) == 9 && conv_request(20009, NULL, 0, &er) == 9);
    int v1[2] = {2, 0}; C(conv_request(12, v1, 4, &er) == 12 && conv_request(52, v1, 4, &er) == 52); v1[0] = 0; C(!conv_request(12, v1, 4, &er) && er == 6 && conv_request(82, v1, 4, &er) == 82 && conv_request(88, v1, 8, &er) == 88 && !conv_request(88, v1, 4, &er)); C(!conv_request(12, NULL, 0, &er));
    C(conv_request(49, "5", 8, &er) == 49 && conv_request(24, "#", 8, &er) == 24 && !conv_request(49, "x", 8, &er) && !conv_request(49, "", 8, &er) && !conv_request(24, NULL, 0, &er));
    const char *bd[3] = {"123", NULL, "95"}; C(conv_request(85, bd, 24, &er) == 85 && conv_args(85, bd, 24, &q, &o, &k) && k == 24 && !strcmp(S(o, 0), "123") && !strcmp(S(o, 8), "0") && !strcmp(S(o, 16), "95")); bd[0] = NULL; C(!conv_request(85, bd, 24, &er));
    static const int cl[] = {77, 78, 86, 94, 96, 97, 53, 54, 36, 10001, 10020}; for (unsigned i = 0; i < 11; i++) C(!conv_request(cl[i], v1, 8, &er) && er == 6);      /* 會改設定的一律不放行 */
    char sm[0x174]; memset(sm, 0, sizeof sm); sm[0x70] = 40; sm[0x1c] = 10; C(conv_request(87, sm, 0x174, &er) == 87 && conv_request(20087, sm, 0x174, &er) == 87 && conv_request(20148, sm, 0x174, &er) == 10020 && !conv_request(87, sm, 0x170, &er)); C(conv_unsol(1020, sm, 0x174, b, &o, &k) && o == sm && k == 0x174 && !conv_unsol(1020, sm, 0x100, b, &o, &k));
    sm[0x1c] = 37; C(!conv_request(87, sm, 0x174, &er) && !conv_unsol(1020, sm, 0x174, b, &o, &k)); sm[0x1c] = 1; sm[0x71] = 1; C(!conv_request(87, sm, 0x174, &er) && !conv_unsol(1020, sm, 0x174, b, &o, &k)); sm[0x71] = 0; sm[0x49] = 40; C(!conv_request(87, sm, 0x174, &er));
    /* 通話清單 */
    struct oc { int st, ix, toa; char mp, mt, als, vo, z, pr, z2[6]; const char *nu; int np, p1; const char *na; int nn; char ctc, z3[3]; void *uu; void *de; } c[17]; struct od { int t, dom, n, x; const char **e; } od = {0, 1, 2, 0, NULL}; const char *ex[2] = {"a=1", "b=2"}; od.e = ex; const void *pp[17]; C(sizeof(struct oc) == 0x48 && sizeof(struct od) == 0x18);
    memset(c, 0, sizeof c); for (int i = 0; i < 17; i++) { c[i].st = i % 6; c[i].ix = (i + 1) | 0x300; c[i].toa = 145; c[i].mt = 1; c[i].mp = i & 1; c[i].als = 1; c[i].vo = 1; c[i].z = 9; c[i].pr = i == 2; c[i].nu = "+886900000000"; c[i].np = i % 4; c[i].na = i ? "x" : NULL; c[i].nn = 2; c[i].ctc = 7; c[i].uu = (void *)5; c[i].de = i == 1 ? NULL : &od; pp[i] = &c[i]; }
    void *cb = calloc(1, conv_space(9, 128)); C(conv_space(9, 0) == conv_space(20009, 64) && conv_space(9, 0) >= CONV_MAX);
    for (int nq = 0; nq < 2; nq++) for (int cn = 0; cn <= 16; cn++) { memset(cb, 0, conv_space(9, 0)); C(!conv_response(nq ? 20009 : 9, cn ? pp : NULL, (size_t)cn * 8, cb, &o, &k) && k == (size_t)cn * 8 && (cn ? o != NULL : o == NULL));
        for (int i = 0; i < cn; i++) { const char *p = S(o, (size_t)i * 8), *x = S(p, 0x50); C(I(p, 0) == i % 6 && I(p, 4) == i + 1 && I(p, 8) == 145 && p[0xc] == (i & 1) && p[0xd] == 1 && p[0xe] == 1 && p[0xf] == 1 && p[0x10] == (i == 2) && !strcmp(S(p, 0x18), "+886900000000") && I(p, 0x20) == i % 4 && (i ? S(p, 0x28) != NULL : !S(p, 0x28)) && I(p, 0x30) == 2 && !S(p, 0x38) && !I(p, 0x40)); C(i == 1 ? !x : x && I(x, 0) == 0 && I(x, 8) == 2 && !strcmp(((const char **)S(x, 0x10))[1], "b=2")); } }
    C(conv_response(9, pp, 17 * 8, cb, &o, &k) == 2 && conv_response(9, pp, 7, cb, &o, &k) == 2 && conv_response(9, NULL, 8, cb, &o, &k) == 2); c[0].st = 6; C(conv_response(9, pp, 8, cb, &o, &k) == 2); c[0].st = 0; od.n = 99; memset(cb, 0, conv_space(9, 0)); C(!conv_response(9, pp, 8, cb, &o, &k) && !S(S(o, 0), 0x50)); od.n = 1; od.e = NULL; memset(cb, 0, conv_space(9, 0)); C(!conv_response(9, pp, 8, cb, &o, &k) && !S(S(o, 0), 0x50)); pp[0] = NULL; C(conv_response(9, pp, 8, cb, &o, &k) == 2); free(cb);
    /* 其他回答和主動消息 */
    static const int vd[] = {10, 20010, 205, 12, 13, 14, 15, 16, 17, 24, 40, 49, 50, 52, 72, 82, 84, 85, 88, 99}; for (unsigned i = 0; i < 20; i++) C(!conv_response(vd[i], v1, 8, b, &o, &k) && !o && !k);
    struct { int c; const char *s; } fc = {16, "0,0,0"}; C(!conv_response(18, &fc, 16, b, &o, &k) && k == 16 && I(o, 0) == 16 && !conv_response(18, &fc, 4, b, &o, &k) && k == 4 && conv_response(18, &fc, 8, b, &o, &k) && conv_response(18, NULL, 0, b, &o, &k));
    static const int iv[] = {79, 83, 104, 108}; for (int i = 0; i < 4; i++) C(!conv_response(iv[i], v1, 8, b, &o, &k) && k == 4 && conv_response(iv[i], NULL, 0, b, &o, &k)); C(!conv_response(95, pp, 40, b, &o, &k) && k == 40 && conv_response(95, pp, 32, b, &o, &k));
    struct { int m, x; const char *a; int e, y; } sr = {9, 0, "ack", 0x5555, 0x5555}; C(!conv_response(87, &sr, 24, b, &o, &k) && k == 24 && I(o, 0) == 9 && !strcmp(S(o, 8), "ack") && I(o, 16) == -1 && !conv_response(20148, NULL, 0, b, &o, &k) && k == 24);
    static const int no0[] = {1001, 1024, 1030, 1033}; for (int i = 0; i < 4; i++) C(conv_unsol(no0[i], v1, 8, b, &o, &k) && !o && !k); C(conv_unsol(1018, NULL, 0, b, &o, &k) && !o && !k && conv_unsol(1018, v1, 4, b, &o, &k) && k == 4 && conv_unsol(1018, v1, 8, b, &o, &k) && !k);
    static const int i4[] = {1026, 1029, 1031, 1032, 1035}; for (int i = 0; i < 5; i++) C(conv_unsol(i4[i], v1, 8, b, &o, &k) && k == 4 && !conv_unsol(i4[i], NULL, 0, b, &o, &k)); C(conv_unsol(1025, sm, 0x28, b, &o, &k) && k == 0x28 && !conv_unsol(1025, sm, 0x20, b, &o, &k));
    char ir[0x3c4]; memset(ir, 0, sizeof ir); ir[0] = 10; C(conv_unsol(1027, ir, 0x3c4, b, &o, &k) && k == 0x3c4); ir[0] = 11; C(!conv_unsol(1027, ir, 0x3c4, b, &o, &k)); C(!conv_unsol(1021, sm, 0x174, b, &o, &k) && !conv_unsol(1039, v1, 4, b, &o, &k));
    /* CDMA 註冊、訊號 */
    const char *cv[15] = {"1", "0", "0", "6", "321", "777600", "-1555200", "1", "13568", "12", "1", "1", "0", "0", "0"}; memset(b, 0, CONV_MAX); static const char *const cr[] = {"4", "5", "6", "7", "8", "12", "13"};
    for (int i = 0; i < 7; i++) { cv[3] = cr[i]; C(!conv_response(20, cv, 120, b, &o, &k) && k == 0x460 && I(o, 0) == 1 && I(o, 8) == 1 && I(o, 0x20) == 2 && I(o, 0x28) == 12 && I(o, 0x2c) == 13568 && I(o, 0x30) == 321 && I(o, 0x34) == -1555200 && I(o, 0x38) == 777600); }
    cv[4] = "-1"; cv[5] = "99999999"; cv[6] = NULL; cv[8] = "x"; C(!conv_response(20, cv, 120, b, &o, &k) && I(o, 0x30) == NONE && I(o, 0x38) == NONE && I(o, 0x34) == NONE && I(o, 0x2c) == NONE); C(!conv_response(20, cv, 40, b, &o, &k)); cv[3] = "14"; C(!conv_response(20, cv, 120, b, &o, &k) && I(o, 0x20) == 3);
    int32_t br[7]; int cg[14] = {99, 99, 80, 60, 88, 60, 5, 99, NONE, NONE, NONE, NONE, 0, 0}; C(conv_bars(cg, 56, br) && br[0] == 3 && br[1] == 2 && !br[2] && !br[3] && !br[5]); cg[2] = -1; cg[4] = -1; C(conv_bars(cg, 56, br) && !br[0] && !br[1]); cg[0] = 20; cg[2] = 70; C(conv_bars(cg, 56, br) && !br[0] && br[2] == 4);
    unsigned x = 3; for (int i = 0; i < 4000; i++) { union { char c[0x48]; long l; } y; for (size_t j = 0; j < 0x40; j++) y.c[j] = (char)((x = x * 1103515245 + 12345) >> 16); memset(y.c + 0x40, 0, 8); const void *yp = &y; char *z1 = calloc(1, conv_space(9, 0)); int e1 = conv_response(9, &yp, 8, z1, &o, &k); int st; memcpy(&st, y.c, 4); C(e1 == (st < 0 || st > 5 ? 2 : 0)); free(z1); } }
    free(b); printf("conv: %d checks, %d failures\n", n, bad); return !!bad;
}

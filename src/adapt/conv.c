/* SPDX-License-Identifier: GPL-2.0-only */
#include "conv.h"
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void wi(void *b, size_t o, int32_t v) { memcpy((char *)b + o, &v, 4); }
static int32_t ri(const void *b, size_t o) { int32_t v; memcpy(&v, (const char *)b + o, 4); return v; }
static void wp(void *b, size_t o, const void *p) { memcpy((char *)b + o, &p, sizeof p); }
static const char *rp(const void *b, size_t o) { const char *p; memcpy(&p, (const char *)b + o, sizeof p); return p; }
static void ws(void *b, size_t o, const char *s, size_t cap) { size_t n = s ? strnlen(s, cap - 1) : 0; if (n) memcpy((char *)b + o, s, n); ((char *)b)[o + n] = 0; }

static pthread_mutex_t om = PTHREAD_MUTEX_INITIALIZER;
static char op_long[64], op_short[64], op_num[8];
void conv_operator(const char *l, const char *s, const char *n) {
    pthread_mutex_lock(&om);
    size_t k = n ? strlen(n) : 0; int ok = k == 5 || k == 6;
    for (size_t i = 0; ok && i < k; i++) ok = n[i] >= '0' && n[i] <= '9';
    ws(op_num, 0, ok ? n : "", sizeof op_num); ws(op_long, 0, ok ? l : "", sizeof op_long); ws(op_short, 0, ok ? s : "", sizeof op_short);
    pthread_mutex_unlock(&om);
}

/* ---------- 簡訊 ---------- */
size_t conv_hex(const char *s, size_t n, uint8_t *b, size_t cap) {
    if (!s || !n || n % 2 || n / 2 > cap) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i]; int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (v < 0) return 0;
        b[i / 2] = (uint8_t)(i % 2 ? b[i / 2] << 4 | v : v);
    }
    return n / 2;
}
int conv_sms(int req) { return req == 25 || req == 20025 ? 25 : req == 26 || req == 20026 ? 26 : 0; }

/* ---------- 通話（3G、CDMA） ---------- */
int conv_call(int r) {
    switch (r) {
    case 10: case 20010: case 205: return 1;
    case 12: case 13: case 14: case 15: case 16: case 17: case 40: case 52: case 72: case 84: return 2;
    }
    return 0;
}
int conv_cdma_sms(int r) { return r == 87 || r == 20087 ? 87 : r == 20148 ? 10020 : 0; }
static int dtmf(const char *s) { return s && *s && strchr("0123456789*#ABCDabcd", *s) != NULL; }
/* 目前通話：原廠每通 0x48，外殼 0x58；細節（類型、文字）位置也不同。放在 b：指標、內容、細節 */
static int vcalls(const void *r, size_t len, char *b, size_t *n) {
    size_t k = len / sizeof(char *); if (len % sizeof(char *) || k > VCALL_MAX || (k && !r)) return E_GENERIC;
    for (size_t i = 0; i < k; i++) {
        const char *s = rp(r, i * sizeof(char *)); char *d = b + VCALL_MAX * sizeof(char *) + i * N_VCALL, *x = b + VCALL_MAX * (sizeof(char *) + N_VCALL) + i * N_VDET;
        if (!s || ri(s, 0) < 0 || ri(s, 0) > 5) return E_GENERIC;
        wi(d, 0, ri(s, 0)); wi(d, 4, ri(s, 4) & 0xff); wi(d, 8, ri(s, 8));                 /* 狀態、編號（原廠把別的值放在高位元）、號碼類型 */
        memcpy(d + 0xc, s + 0xc, 4); d[0x10] = s[0x11];                                    /* 多方、來電、線路、語音；加密 */
        wp(d, 0x18, rp(s, 0x18)); wi(d, 0x20, ri(s, 0x20)); wp(d, 0x28, rp(s, 0x28)); wi(d, 0x30, ri(s, 0x30));      /* 號碼、名稱；UUS（0x38）和音質（0x40）留 0 */
        const char *o = rp(s, 0x40); int c = o ? ri(o, 8) : 0, ok = o && c >= 0 && c <= 32 && (!c || rp(o, 0x10));
        if (ok) { wi(x, 0, ri(o, 0)); wi(x, 8, c); wp(x, 0x10, rp(o, 0x10)); wp(d, 0x50, x); }
        wp(b, i * sizeof(char *), d);
    }
    *n = len; return 0;
}

/* ---------- 上網 ---------- */
static volatile int last_reg, last_rat;      /* 上網註冊狀態、網路類型：原廠要先知道是哪一種網路 */
int (*conv_mtu)(const char *); int (*conv_vops)(int);
static const char *str(const void *d, size_t i) { const char *s = rp(d, i * sizeof s); return s ? s : ""; }
int conv_args(int req, const void *d, size_t len, struct conv_net *q, const void **out, size_t *n) {
    static const char *const ip[] = {"IP", "IPV6", "IPV4V6"}; *out = d; *n = len;
    if (req == 41) { int w = atoi(str(d, 1)); q->s[0] = str(d, 0); q->s[1] = w == 2 ? "1" : "0"; *out = q->s; *n = 2 * sizeof(char *); return 1; }      /* 新：1 一般、2 關機、3 換手；舊：0 一般、1 關無線電 */
    if (conv_call(req) == 1) {      /* 撥號：號碼、要不要隱藏號碼。UUS 和三星的附加資料不帶（外殼沒填「網域」，是亂數），沒帶就是一般語音 */
        memset(&q->d, 0, sizeof q->d); q->d.num = rp(d, 0); q->d.clir = req == 205 ? 0 : ri(d, 8); *out = &q->d; *n = 0x18; return 1; }
    if (req == 85) { for (size_t i = 0; i < 3; i++) q->s[i] = i && !*str(d, i) ? "0" : str(d, i); *out = q->s; *n = 3 * sizeof(char *); return 1; }
    if (req != 27) return 1;
    int net = atoi(str(d, 15)), rat = last_rat, p = atoi(str(d, last_reg == 5 ? 7 : 6)), a = atoi(str(d, 5));
    if (rat <= 0) rat = net == 3 ? 14 : net == 2 ? 3 : net == 1 ? 2 : 0;
    if (net < 1 || net > 3 || !rat || p < 0 || p > 2) return 0;                       /* 1 GSM、2 WCDMA、3 LTE；CDMA 和 Wi-Fi 通話還沒做 */
    snprintf(q->tech, sizeof q->tech, "%d", (rat & 0xff) + 2);
    q->s[0] = q->tech; q->s[1] = atoi(str(d, 1)) == 4098 ? "2" : str(d, 1);      /* VoLTE 專用連線：新系統是 4096＋2，原廠只認 2，不認得就不會向網路要伺服器位址（P-CSCF） */
    q->s[2] = str(d, 2); q->s[3] = str(d, 3); q->s[4] = str(d, 4); q->s[5] = a == 1 ? "1" : a == 2 ? "2" : a == 3 ? "3" : "0"; q->s[6] = ip[p];
    *out = q->s; *n = sizeof q->s; return 1;
}
static int is_net(int id) { return id == 27 || id == 57 || id == 1010; }
size_t conv_space(int id, size_t len) { size_t k = len / O_CALL; if (id == 9 || id == 20009) return VCALL_MAX * (sizeof(char *) + N_VCALL + N_VDET); if (id == 109) { k = len / O_CELL; return k <= CELL_MAX && k * N_CELL > CONV_MAX ? k * N_CELL : (size_t)CONV_MAX; } return is_net(id) && k && k <= CALL_MAX ? k * (N_CALL + CALL_TEXT) : (size_t)CONV_MAX; }
int conv_active(const void *o, size_t n) { int k = 0; for (size_t i = 0; o && i < n / N_CALL; i++) { const char *b = (const char *)o + i * N_CALL; k += !ri(b, 0) && ri(b, 0xc) > 0; } return k; }
/* 第一個 IPv4 位址；沒有就是 0 */
static uint32_t v4(const char *s, size_t n) {
    char t[257]; if (!s) return 0; n = strnlen(s, n < 256 ? n : 256); memcpy(t, s, n); t[n] = 0;
    for (char *p, *w = strtok_r(t, " ", &p); w; w = strtok_r(NULL, " ", &p)) { unsigned a, b, c, d; char x; if (sscanf(w, "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &x) == 4 && (a | b | c | d) < 256 && a) return a << 24 | b << 16 | c << 8 | d; }
    return 0;
}
/* 原廠只給位址和閘道，沒給子網路大小；不補的話系統當成 /32，加不了對外路由。找出同時包住兩者的最小子網路 */
static int v4_bits(uint32_t a, uint32_t g) {
    if (!a || !g || a == g) return 0;
    for (int p = 30; p >= 8; p--) { uint32_t m = ~0u >> p; if ((a | m) == (g | m) && (a & m) && (g & m) && (a & m) != m && (g & m) != m) return p; }
    return 0;
}
/* 用空白隔開的位址：去掉空的 0.0.0.0 和 ::；IPv6 補上 /64，不然系統會當成單一位址 */
static void addrs(char *o, size_t cap, const char *s, int prefix, const char *gw) {
    size_t k = 0; o[0] = 0; if (!s) return; const char *e = s + strnlen(s, 256);
    while (s < e) {
        while (s < e && *s == ' ') s++;
        const char *t = s; while (s < e && *s != ' ') s++;
        size_t l = (size_t)(s - t); if (!l || (l == 7 && !memcmp(t, "0.0.0.0", 7)) || (l == 2 && !memcmp(t, "::", 2))) continue;
        int six = prefix && memchr(t, ':', l) && !memchr(t, '/', l); if (k + l + 5 > cap) return;
        if (k) o[k++] = ' ';
        memcpy(o + k, t, l); k += l; if (six) { memcpy(o + k, "/64", 3); k += 3; }
        int q = prefix && !six && !memchr(t, '/', l) ? v4_bits(v4(t, l), v4(gw, 256)) : 0; if (q) { o[k++] = '/'; if (q > 9) o[k++] = (char)('0' + q / 10); o[k++] = (char)('0' + q % 10); }
        o[k] = 0;
    }
}
static int calls(const void *r, size_t len, char *b, size_t *n) {      /* 兩邊前面 0x40 的位置相同 */
    size_t k = len / O_CALL; if (len % O_CALL || k > CALL_MAX || (k && !r)) return E_GENERIC;
    for (size_t i = 0; i < k; i++) {
        const char *s = (const char *)r + i * O_CALL; char *d = b + i * N_CALL, *t = b + k * N_CALL + i * CALL_TEXT; const char *y = rp(s, 0x10);
        memcpy(d, s, 0x10); if (ri(s, 0xc) < 0 || ri(s, 0xc) > 2) wi(d, 0xc, 0);
        for (size_t j = 0; j < 4; j++) { addrs(t + j * 300, 300, rp(s, 0x20 + j * 8), j == 0, rp(s, 0x30)); wp(d, 0x20 + j * 8, t + j * 300); }
        int v4 = strchr(t, '.') && !strchr(t, ':'), v6 = strchr(t, ':') && !strchr(t, '.');
        wp(d, 0x10, y && !strcmp(y, "IPV6") ? "IPV6" : y && !strcmp(y, "IPV4V6") ? "IPV4V6" : y && !strcmp(y, "IP") ? "IP" : v6 ? "IPV6" : v4 ? "IP" : "IPV4V6");      /* 空的會讓外殼當掉 */
        ws(t, 1200, rp(s, 0x18), 16); wp(d, 0x18, t + 1200);
        int m = conv_mtu && t[1200] ? conv_mtu(t + 1200) : 0; if (m < 1280 || m > 1500) m = 1500;
        wi(d, 0x48, m); wi(d, 0x4c, m);      /* 0x50 會被外殼塞進 MTU 的高 16 位元，一定要是 0 */
    }
    *n = k * N_CALL; return 0;
}

/* ---------- 指令 ---------- */
int conv_request(int req, const void *data, size_t len, int *err) {
    *err = E_OK;
    switch (req) {
    case 1: case 20001:                          /* SIM 卡狀態（20001 是三星介面，格式較長） */
        return 1;
    case 9: case 20009:                          /* 目前通話 */
        return 9;
    case 10: case 20010: case 205: {             /* 撥號、緊急電話。三星介面的附加資料只收「一般語音」 */
        if (!data || len != (req == 10 ? 0x18u : req == 20010 ? 0x20u : 0x30u)) break;
        const char *s = rp(data, 0), *x = req == 20010 ? rp(data, 0x18) : NULL; size_t k = s ? strnlen(s, 81) : 0;
        *err = E_GENERIC; if (!k || k > 80 || strspn(s, "0123456789*#+,;pPwWABCDabcdN/") != k || (req != 205 && (ri(data, 8) < 0 || ri(data, 8) > 2))) return 0;
        if (x && ri(x, 0)) break;                /* 視訊等 */
        *err = E_OK; return req == 205 ? 10001 : 10; }
    case 13: case 14: case 15: case 16: case 17: case 18: case 40: case 50: case 72:      /* 掛斷、切換、會議、拒接、掛斷原因、接聽、停止按鍵音、轉接 */
    case 79: case 83: case 95: case 99: case 104: case 108:                               /* 只讀：CDMA 漫遊、加密、用戶資料、來源、語音網路類型；99 離開緊急回撥 */
        return req;
    case 12: case 52:                            /* 掛斷、分離：第幾通 */
        if (data && len >= 4 && ri(data, 0) > 0 && ri(data, 0) < 256) return req;
        break;
    case 82:                                     /* CDMA 語音加密 */
        if (data && len >= 4 && (ri(data, 0) == 0 || ri(data, 0) == 1)) return req;
        break;
    case 24: case 49:                            /* 按鍵音：一個字 */
        if (dtmf(data)) return req;
        break;
    case 84: return req;                         /* CDMA 閃斷：可以沒有內容 */
    case 85:                                     /* CDMA 連續按鍵音：內容、長度、間隔 */
        if (data && len == 3 * sizeof(char *) && dtmf(rp(data, 0))) return req;
        break;
    case 87: case 20087: case 20148:             /* CDMA 簡訊：兩邊格式相同；內容長度不可超過 255 */
        if (data && len == N_CDMASMS && ri(data, 0x70) >= 0 && ri(data, 0x70) <= 255 && ((const uint8_t *)data)[0x1c] <= 36 && ((const uint8_t *)data)[0x49] <= 36) return conv_cdma_sms(req);
        break;
    case 88:                                     /* 收到 CDMA 簡訊後的確認 */
        if (data && len >= 8 && (ri(data, 0) == 0 || ri(data, 0) == 1)) return req;
        break;
    case 19: case 20: case 21: case 22:          /* 訊號、通話註冊、上網註冊、電信名稱 */
    case 45: case 51: case 74:                   /* 選網方式、數據機版本、網路類型 */
    case 98:                                     /* 裝置識別 */
        return req;
    case 11:                                     /* SIM 識別碼：一個 AID 字串 */
        if (data && len >= sizeof(char *)) return req;
        break;
    case 23: case 61: case 76:                   /* 無線電開關、螢幕狀態、位置更新：一個 0／1 */
        if (data && len >= 4 && (ri(data, 0) == 0 || ri(data, 0) == 1)) return req;
        break;
    case 25: case 26: case 20025: case 20026: {  /* 傳簡訊：簡訊中心（可以空白，原廠會用 SIM 卡的）、內容 */
        uint8_t t[SMS_MAX]; if (!data) break;
        *err = E_GENERIC; if (len != 2 * sizeof(char *)) return 0;
        const char *c = rp(data, 0), *p = rp(data, sizeof(char *));
        if (!p || !conv_hex(p, strlen(p), t, sizeof t) || (c && *c && !conv_hex(c, strlen(c), t, 12))) return 0;
        *err = E_OK; return conv_sms(req); }
    case 37:                                     /* 收到簡訊後的確認：成功與否、原因 */
        if (data && len >= 8 && (ri(data, 0) == 0 || ri(data, 0) == 1)) return req;
        break;
    case 27:                                     /* 建立上網連線：外殼固定 19 個字串 */
        if (data && len == 19 * sizeof(char *)) { struct conv_net q; const void *o; size_t k; if (conv_args(27, data, len, &q, &o, &k)) return req; }
        break;
    case 41:                                     /* 中斷上網連線：連線編號、原因 */
        if (data && len == 2 * sizeof(char *) && *str(data, 0) >= '0' && *str(data, 0) <= '9') return req;
        break;
    case 109: return req;                        /* 附近基地台：VoLTE 登入時要附上目前的基地台 */
    case 57: return req;                         /* 上網連線清單 */
    case 100: return req;                        /* 讀簡訊中心號碼 */
    case 102:                                    /* 手機還有沒有空間收簡訊 */
        if (data && len >= 4 && (ri(data, 0) == 0 || ri(data, 0) == 1)) return req;
        break;
    case 125:                                    /* SIM 卡驗證（VoLTE 登入用）：類型、Base64 的挑戰值、AID。原廠只收 48 個字的 AKA */
        if (data && len == 0x18 && rp(data, 8) && strnlen(rp(data, 8), 49) == 48 && rp(data, 0x10)) return req;
        *err = E_GENERIC; return 0;
    case 28: {                                   /* 讀 SIM 檔案：只准讀，不准寫、不准帶 PIN2 */
        if (!data || len != 0x38) break;
        int c = ri(data, 0);
        if ((c == 0xb0 || c == 0xb2 || c == 0xc0 || c == 0xf2) && !(rp(data, 0x28) && *rp(data, 0x28))) return req;
        break; }
    }
    *err = E_UNSUPPORTED;
    return 0;
}

/* ---------- 回答 ---------- */
static int num(const char *const *s, size_t n, size_t i, int base, int32_t def) {
    if (i >= n || !s[i] || !*s[i]) return def;
    char *e; errno = 0; long long v = strtoll(s[i], &e, base);
    return e == s[i] || *e || errno || v > INT_MAX || v < INT_MIN ? def : (int32_t)v;
}
static int32_t range(int32_t v, int32_t max) { return v < 0 || v > max ? NONE : v; }
/* 基地台識別：RIL_CellIdentity_v16，類型在 c，內容從 c+8 開始 */
static void cell(char *b, size_t c, int rat, int32_t lac, int32_t cid, int32_t pci, int32_t psc) {
    enum { GSM = 1, LTE = 3, WCDMA = 4 };
    int t = rat == 1 || rat == 2 || rat == 16 ? GSM : rat == 14 || rat == 19 ? LTE : rat == 3 || (rat >= 9 && rat <= 11) || rat == 15 ? WCDMA : 0;
    wi(b, c, t); if (!t) return;
    size_t u = c + 8, l = u + (t == GSM ? 0x215 : 0x218), s = u + (t == GSM ? 0x15 : 0x18);
    pthread_mutex_lock(&om);
    ws(b, l, op_long, 64); ws(b, s, op_short, 64);
    if (*op_num) { char m[4] = {op_num[0], op_num[1], op_num[2], 0}; ws(b, u, m, 4); ws(b, u + 4, op_num + 3, 4); }
    pthread_mutex_unlock(&om);
    if (t == LTE) { wi(b, u + 8, range(cid, 0xfffffff)); wi(b, u + 0xc, range(pci, 503)); wi(b, u + 0x10, range(lac, 0xfffd)); wi(b, u + 0x14, NONE); wi(b, u + 0x418, NONE); }
    else if (t == WCDMA) { wi(b, u + 8, range(lac, 0xfffd)); wi(b, u + 0xc, range(cid, 0xfffffff)); wi(b, u + 0x10, range(psc, 511)); wi(b, u + 0x14, NONE); }
    else { wi(b, u + 8, range(lac, 0xfffd)); wi(b, u + 0xc, range(cid, 0xffff)); wi(b, u + 0x10, NONE); b[u + 0x14] = (char)0xff; }
}
/* 附近基地台清單：原廠每筆 0x48，外殼 0x468。只處理 2G、3G、4G，其他或看不懂的跳過 */
static int cells(const void *r, size_t len, char *b, size_t *n) {
    size_t k = len / O_CELL, m = 0; if (len % O_CELL || k > CELL_MAX || (k && !r)) return E_GENERIC;
    for (size_t i = 0; i < k; i++) {
        const char *s = (const char *)r + i * O_CELL; char *d = b + m * N_CELL; int t = ri(s, 0), reg = ri(s, 4) == 1, mcc = ri(s, 0x18), mnc = ri(s, 0x1c);
        if (t != 1 && t != 3 && t != 4) continue;
        memset(d, 0, N_CELL);
        if (t == 3) cell(d, 8, 14, ri(s, 0x28), ri(s, 0x20), ri(s, 0x24), -1); else cell(d, 8, t == 1 ? 2 : 3, ri(s, 0x20), ri(s, 0x24), -1, t == 4 ? ri(s, 0x28) : -1);
        int own = mcc >= 0 && mcc <= 999 && mnc >= 0 && mnc <= 999, same = 0;
        if (own) { char *q = d + 0x10; char o[4]; memcpy(o, q, 4); o[3] = 0; same = *o && atoi(o) == mcc && atoi(q + 4) == mnc; if (!same) { snprintf(q, 4, "%03d", mcc); snprintf(q + 4, 4, "%02d", mnc); } }
        if (!own) memset(d + 0x10, 0, 8);
        if (!same) { size_t x = 0x10 + (t == 1 ? 0x15 : 0x18); memset(d + x, 0, 0x400); }      /* 不是目前的電信商，不可掛上目前的名稱 */
        wi(d, 0, t); wi(d, 4, reg); wi(d, 8, reg);                                             /* 類型、已註冊、連線狀態（1＝主要） */
        if (t == 3) {
            int ss = ri(s, 0x2c), p = ri(s, 0x30), q = ri(s, 0x34); if (p < 0 && p >= -140) p = -p; if (q < 0 && q >= -20) q = -q;      /* 系統要正數 */
            wi(d, 0x42c, ss >= 0 && ss <= 31 ? ss : 99); wi(d, 0x430, p >= 44 && p <= 140 ? p : NONE); wi(d, 0x434, q >= 3 && q <= 20 ? q : NONE);
            wi(d, 0x438, ri(s, 0x38)); wi(d, 0x43c, range(ri(s, 0x3c), 15)); wi(d, 0x440, range(ri(s, 0x40), 1282));
        } else { size_t x = t == 1 ? 0x28 : 0x2c; int ss = ri(s, x), e = ri(s, x + 4); wi(d, 0x428, ss >= 0 && ss <= 31 ? ss : 99); wi(d, 0x42c, e >= 0 && e <= 7 ? e : 99); wi(d, 0x430, t == 1 ? NONE : 255); wi(d, 0x434, t == 1 ? 0 : 255); }
        m++;
    }
    *n = m * N_CELL; return 0;
}
static int voice(const void *r, size_t len, char *b) {
    const char *const *s = r; size_t n = len / sizeof *s; if (!r || len % sizeof *s || n < 4) return E_GENERIC;
    int rat = num(s, n, 3, 10, 0);
    wi(b, 0, num(s, n, 0, 10, 4)); wi(b, 4, rat); wi(b, 8, num(s, n, 7, 10, 0)); wi(b, 0xc, num(s, n, 10, 10, 0));
    wi(b, 0x10, num(s, n, 11, 10, 0)); wi(b, 0x14, num(s, n, 12, 10, 0)); wi(b, 0x18, num(s, n, 13, 10, 0));
    cell(b, 0x20, rat, num(s, n, 1, 16, -1), num(s, n, 2, 16, -1), -1, num(s, n, 14, 16, -1));
    if ((rat >= 4 && rat <= 8) || rat == 12 || rat == 13) {      /* CDMA：網路、系統、基地台編號、經度、緯度（單位是 1/4 秒） */
        int32_t lon = num(s, n, 6, 10, NONE), lat = num(s, n, 5, 10, NONE);
        wi(b, 0x20, 2); wi(b, 0x28, range(num(s, n, 9, 10, -1), 65535)); wi(b, 0x2c, range(num(s, n, 8, 10, -1), 32767)); wi(b, 0x30, range(num(s, n, 4, 10, -1), 65535));
        wi(b, 0x34, lon < -2592000 || lon > 2592000 ? NONE : lon); wi(b, 0x38, lat < -1296000 || lat > 1296000 ? NONE : lat);
    }
    return 0;
}
static int data(const void *r, size_t len, char *b) {
    const char *const *s = r; size_t n = len / sizeof *s; if (!r || len % sizeof *s || n < 4) return E_GENERIC;
    int rat = num(s, n, 3, 10, 0), lte = rat == 14 || rat == 19;
    int32_t lac = num(s, n, 1, 16, -1), cid = num(s, n, 2, 16, -1), tac = num(s, n, 6, 16, -1), eci = num(s, n, 8, 16, -1);
    last_reg = num(s, n, 0, 10, 4); last_rat = rat;
    wi(b, 0, last_reg); wi(b, 4, rat); wi(b, 8, num(s, n, 4, 10, 0)); wi(b, 0xc, num(s, n, 5, 10, 1));
    cell(b, 0x10, rat, lte && tac >= 0 ? tac : lac, lte && eci >= 0 ? eci : cid, num(s, n, 7, 16, -1), -1);
    if (lte && (last_reg == 1 || last_reg == 5) && conv_vops) { b[0x438] = conv_vops(0) == 1; b[0x439] = conv_vops(1) == 1; }      /* 沒有這個，三星的 VoLTE 程式不會去註冊 */
    return 0;
}
/* SIM 驗證的回答：原廠給十六進位，系統要 Base64 */
static void auth(const void *r, char *b) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const char *s = rp(r, 8); uint8_t t[256]; memcpy(b, r, 8); wp(b, 8, s); if (!s) return;
    size_t k = conv_hex(s, strnlen(s, 513), t, sizeof t); if (!k) return;
    char *o = b + 0x10, *q = o;
    for (size_t i = 0; i < k; i += 3) { uint32_t v = (uint32_t)t[i] << 16 | (i + 1 < k ? t[i + 1] << 8 : 0) | (i + 2 < k ? t[i + 2] : 0); *q++ = T[v >> 18]; *q++ = T[v >> 12 & 63]; *q++ = i + 1 < k ? T[v >> 6 & 63] : '='; *q++ = i + 2 < k ? T[v & 63] : '='; }
    *q = 0; wp(b, 8, o); memset(t, 0, sizeof t);
}
static int lte_ok(const void *r, size_t len) { return len >= 0x30 && ri(r, 0x20) >= 44 && ri(r, 0x20) <= 140; }
int conv_bars(const void *r, size_t len, int32_t bar[7]) {      /* 依序：CDMA、EVDO、GSM、WCDMA、TDSCDMA、LTE、NR */
    memset(bar, 0, 28); if (!r || len < 0x1c) return 0;
    int v = (ri(r, 4) >> 8) & 0xffff, a = ri(r, 0) & 0xff, l, c = ri(r, 8), h = ri(r, 0x10);       /* 原廠：錯誤率 | 格數 << 8；格數最高 4 位元是 4G，最低 4 位元是 2G／3G */
    if (lte_ok(r, len)) { l = (v >> 12) & 15; bar[5] = l > 4 ? 4 : l; return 1; }
    if ((l = v & 15)) l = l > 4 ? 4 : l; else l = a > 31 || a <= 2 ? 0 : a >= 12 ? 4 : a >= 8 ? 3 : a >= 5 ? 2 : 1;                /* 2G／3G：用強度換算（Android 的標準） */
    bar[2] = bar[3] = l;
    if (a > 31 && c > 0 && c < 125) bar[0] = c <= 75 ? 4 : c <= 85 ? 3 : c <= 95 ? 2 : c <= 100 ? 1 : 0;       /* CDMA、EVDO：dBm 的正數，Android 的標準 */
    if (a > 31 && h > 0 && h < 125) bar[1] = h <= 65 ? 4 : h <= 75 ? 3 : h <= 90 ? 2 : h <= 105 ? 1 : 0;
    return 1;
}
static int sig(const void *r, size_t len, char *b) {
    if (!r || len < 0x1c) return E_GENERIC;
    static const int32_t off[33] = {99, 99, 0, -1, -1, -1, -1, -1, 99, NONE, NONE, NONE, NONE, NONE, NONE, NONE, 99, 99, 255, 255, -NONE, -NONE, NONE, -NONE, -NONE, NONE};
    for (int i = 0; i < 33; i++) wi(b, (size_t)i * 4, off[i]);
    int lte = lte_ok(r, len), gw = ri(r, 0) & 0xff, ber = ri(r, 4) & 0xff;       /* 高位元是三星的格數 */
    wi(b, 0, lte || gw > 31 ? 99 : gw); wi(b, 4, lte || ber > 7 ? 99 : ber);                                             /* 2G／3G：強度、錯誤率 */
    for (size_t i = 0; i < 5; i++) wi(b, 0xc + i * 4, ri(r, 8 + i * 4));                /* CDMA、EVDO */
    if (len >= 0x30) for (size_t i = 0; i < 5; i++) wi(b, 0x20 + i * 4, ri(r, 0x1c + i * 4));   /* 4G：強度、RSRP、RSRQ、RSSNR、CQI；外殼會自己轉正負 */
    if (lte && ri(b, 0x28) < 0 && ri(b, 0x28) >= -20) wi(b, 0x28, -ri(b, 0x28));         /* RSRQ 原廠有時給正數、有時給負數 */
    if (len >= 0x34 && ri(r, 0x30) >= 0) wi(b, 0x34, ri(r, 0x30));                      /* 4G 時間提前量 */
    return 0;
}
static int sim(const void *r, size_t len, char *b, int seh) {
    if (!r || len < O_SIM) return E_GENERIC;
    int n = ri(r, 0x14); if (n < 0 || n > 8) return E_GENERIC;
    memcpy(b, r, 0x18);
    for (size_t i = 8; i < 0x14; i += 4) if (ri(b, i) >= n || ri(b, i) < 0) wi(b, i, -1);
    size_t st = seh ? 0x48 : 0x30;
    for (size_t i = 0; i < (size_t)n; i++) {
        const char *a = (const char *)r + 0x18 + i * 0x40; char *d = b + 0x18 + i * st;
        memcpy(d, a, 0x2c);                                          /* 類型、狀態、AID、名稱、PIN 狀態：位置相同 */
        if (seh) memcpy(d + 0x30, a + 0x2c, 0x14);                   /* PIN／PUK 剩餘次數 */
    }
    size_t t = seh ? 0x258 : 0x198;
    wi(b, t, 0); wp(b, t + 8, ""); wp(b, t + 0x10, ""); wp(b, t + 0x18, "");   /* 實體卡槽 0；ATR、ICCID、EID 原廠沒給 */
    return 0;
}
int conv_off(int req, int mode, const void **r, size_t *len) {
    static const char *const reg[15] = {"0", "", "", "0", "", "4", "", "", "", "", "", "", "", "", ""}, *const op[3] = {"", "", ""};
    static const int32_t sel[2] = {0, 1};
    switch (req) {
    case 20: *r = reg; *len = sizeof reg; return 1;
    case 21: *r = reg; *len = 11 * sizeof *reg; return 1;
    case 22: *r = op; *len = sizeof op; return 1;
    case 45: *r = &sel[mode == 1]; *len = 4; return 1;
    }
    return 0;
}
int conv_response(int req, const void *r, size_t len, void *buf, const void **out, size_t *n) {
    char *b = buf; int e; memset(b, 0, CONV_MAX); *out = b; *n = 0;
    switch (req) {
    case 1: e = sim(r, len, b, 0); *n = N_SIM; return e;
    case 20001: e = sim(r, len, b, 1); *n = N_SEHSIM; return e;
    case 19: e = sig(r, len, b); *n = N_SIGNAL; return e;
    case 20: e = voice(r, len, b); *n = N_VOICE; return e;
    case 21: e = data(r, len, b); *n = N_DATA; return e;
    case 22: { const char *const *s = r; if (!r || len < 3 * sizeof *s) return E_GENERIC; conv_operator(s[0], s[1], s[2]); *out = r; *n = 3 * sizeof *s; return 0; }
    case 28: if (!r || len != 0x10) return E_GENERIC; break;
    case 125: if (!r || len != 0x10) return E_GENERIC; auth(r, b); *n = 0x10; return 0;
    case 98: if (!r || len < 4 * sizeof(char *)) return E_GENERIC; *out = r; *n = 4 * sizeof(char *); return 0;
    case 45: case 74: if (!r || len < 4) return E_GENERIC; *out = r; *n = 4; return 0;
    case 11: case 51: if (!r || !len) return E_GENERIC; break;
    case 25: case 26: case 20025: case 20026:    /* 外殼只收 24 bytes。已經送出就要回成功，不然系統會再送一次；錯誤碼原廠沒填，用 -1 */
        if (r && len == 0x18) { wi(b, 0, ri(r, 0)); wp(b, 8, rp(r, 8)); } wi(b, 0x10, -1); *n = 0x18; return 0;
    case 100: { size_t k = r ? strnlen(r, len < 64 ? len : 64) : 0; if (!k) return E_GENERIC; memcpy(b, r, k); *n = k + 1; return 0; }
    case 27: if (len != O_CALL) return E_GENERIC; return calls(r, len, b, n);
    case 109: e = cells(r, len, b, n); if (!*n) *out = NULL; return e;
    case 57: e = calls(r, len, b, n); if (!*n) *out = NULL; return e;
    case 9: case 20009: e = vcalls(r, len, b, n); if (!*n) *out = NULL; return e;
    case 18: if (!r || (len != 4 && len != 0x10)) return E_GENERIC; break;      /* 掛斷原因 */
    case 79: case 83: case 104: case 108: if (!r || len < 4) return E_GENERIC; *out = r; *n = 4; return 0;
    case 95: if (!r || len != 5 * sizeof(char *)) return E_GENERIC; break;
    case 87: case 20087: case 20148: if (r && len == 0x18) { wi(b, 0, ri(r, 0)); wp(b, 8, rp(r, 8)); } wi(b, 0x10, -1); *n = 0x18; return 0;
    case 10: case 20010: case 205: case 12: case 13: case 14: case 15: case 16: case 17: case 24: case 40: case 49: case 50: case 52: case 72: case 82: case 84: case 85: case 88: case 99:
    case 23: case 37: case 41: case 61: case 76: case 102: *out = NULL; *n = 0; return 0;
    default: return E_UNSUPPORTED;
    }
    *out = r; *n = len; return 0;
}
int conv_unsol(int id, const void *d, size_t len, void *buf, const void **out, size_t *n) {
    char *b = buf; *out = NULL; *n = 0;
    switch (id) {
    case 1003: case 1004: {                          /* 新簡訊、送達回報：十六進位字串，長度不含結尾的 0（外殼要偶數） */
        uint8_t t[SMS_MAX]; size_t k = d ? strnlen(d, len) : 0; if (!conv_hex(d, k, t, sizeof t)) return 0; *out = d; *n = k; return 1; }
    case 1005: if (!d || len < 4) return 0; *out = d; *n = 4; return 1;      /* 簡訊存進 SIM 卡：位置 */
    case 1010: if (calls(d, len, b, n)) return 0; *out = *n ? b : NULL; return 1;      /* 上網連線有變化 */
    case 1016: return 1;                             /* SIM 卡簡訊滿了 */
    case 1001: case 1024: case 1030: case 1033: return 1;      /* 通話有變化、進出緊急回撥、重送靜音 */
    case 1018: if (d && len == 4) { *out = d; *n = 4; } return 1;      /* 來電響鈴；CDMA 會附鈴聲種類 */
    case 1020: if (!d || len != N_CDMASMS || ri(d, 0x70) < 0 || ri(d, 0x70) > 255 || ((const uint8_t *)d)[0x1c] > 36 || ((const uint8_t *)d)[0x49] > 36) return 0; *out = d; *n = len; return 1;      /* CDMA 簡訊 */
    case 1025: if (!d || len != 0x28) return 0; *out = d; *n = len; return 1;      /* CDMA 插播 */
    case 1027: if (!d || len != N_INFOREC || *(const uint8_t *)d > 10) return 0; *out = d; *n = len; return 1;
    case 1026: case 1029: case 1031: case 1032: case 1035: if (!d || len < 4) return 0; *out = d; *n = 4; return 1;      /* 開通狀態、回鈴音、用戶來源、PRL、語音網路類型 */
    case 1000: case 1002: case 1019: return 1;       /* 無線電、網路、SIM 有變化：系統會自己再問 */
    case 1009: memset(b, 0, CONV_MAX); if (sig(d, len, b)) return 0; *out = b; *n = N_SIGNAL; return 1;
    case 1008: {                                     /* 網路時間：只留「日期,時間±時區,日光節約」，後面三星加的電信代號會被當成時區名稱 */
        if (!d || !len) return 0;
        size_t k = strnlen(d, len < 64 ? len : 64), c = 0, i = 0; memset(b, 0, CONV_MAX);
        for (; i < k; i++) { char x = ((const char *)d)[i]; if (x == ',' && ++c == 3) break; b[i] = x; }
        if (c < 1 || i < 17) return 0;
        *out = b; *n = i + 1; return 1; }
    }
    return 0;
}

int conv_sound(const uint8_t *in, unsigned n, uint8_t *o) {
    if (!in || n < 5 || n > 6 || in[0] != 8 || (in[2] << 8 | in[3]) != (int)n) return 0;
    memset(o, 0, 8); memcpy(o, in, n);
    switch (in[1]) {
    case 3: return n == 6 && in[4] <= 3 && in[5] <= 20;                 /* 音量：種類、大小 */
    case 5: if (n != 6 || in[4] > 14) return 0; o[5] = 0; return 1;     /* 路徑：音效程式沒填第二個值，是亂數，一律當 0 */
    case 10: case 11: return n == 5 && in[4] <= 1;                      /* 時脈、靜音 */
    case 13: return n == 6 && in[4] <= 1;                               /* 雙麥克風 */
    }
    return 0;
}

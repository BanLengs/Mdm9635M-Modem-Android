/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS：Android 7 高通 libsec-ril.so 的資料 → 新外殼 libril_sem.so（420ac25c…）要的資料。
 * 位置都來自反組譯：舊格式看原廠 libril.so，新格式看 libril_sem.so 的 get…Response()。 */
#pragma once
#include <stddef.h>
#include <stdint.h>
enum { E_OK = 0, E_NOT_AVAILABLE = 1, E_GENERIC = 2, E_UNSUPPORTED = 6 };
enum { O_SIM = 0x218, N_SIM = 0x1b8, N_SEHSIM = 0x278, N_SIGNAL = 0x84, N_VOICE = 0x460, N_DATA = 0x470, CONV_MAX = 0x480, SMS_MAX = 255, O_CALL = 0x40, N_CALL = 831240, CALL_TEXT = 1280, CALL_MAX = 16, O_CELL = 0x48, N_CELL = 0x468, CELL_MAX = 32, O_VCALL = 0x48, N_VCALL = 0x58, N_VDET = 0x18, VCALL_MAX = 16, N_CDMASMS = 0x174, N_INFOREC = 0x3c4 };
#define NONE 0x7fffffff
/* 十六進位字串 → 位元組。回傳長度；不是偶數個十六進位字元、是空的或放不下就回 0 */
size_t conv_hex(const char *s, size_t n, uint8_t *b, size_t cap);
/* 傳送簡訊的指令（一般、三星、一次多則）：回傳 25／26，其他回 0 */
int conv_sms(int req);
/* 3G／CDMA 通話：撥號（10、20010、緊急 205）回傳 1；控制目前通話（掛斷、接聽、切換…）回傳 2；其他 0 */
int conv_call(int req);
/* CDMA 簡訊：20087／87 → 87，20148 → 10020（連續多則）；其他 0 */
int conv_cdma_sms(int req);
/* 指令：怎麼處理。回傳送給原廠的指令編號；0＝不送，*err 是直接回答的結果 */
int conv_request(int req, const void *data, size_t len, int *err);
/* 上網：把外殼的 19 個字串改成原廠的 7 個（27），或改寫中斷原因（41）。其他指令不動。1＝可以送 */
struct conv_net { const char *s[7]; char tech[8]; struct { const char *num; int32_t clir, x; const void *uus; } d; };
int conv_args(int req, const void *data, size_t len, struct conv_net *q, const void **out, size_t *n);
/* 轉換要用的空間（一定要先清成 0）。上網連線外殼一筆要 831240 bytes，只填前面 0x54 */
size_t conv_space(int id, size_t len);
extern int (*conv_mtu)(const char *ifname);
/* 網路有沒有支援 VoLTE：0 VoLTE、1 用 VoLTE 打緊急電話。1＝有 */
int conv_sound(const uint8_t *in, unsigned n, uint8_t *o);      /* 音效指令：檢查，o 要 8 bytes；0＝不准 */
extern int (*conv_vops)(int what);
/* 轉換後的上網連線清單裡，有幾筆是通的 */
int conv_active(const void *o, size_t n);
/* 原廠的回答：轉到 buf（conv_space 那麼大、8 的倍數對齊、清成 0）。回傳 0＝用 *out / *n；其他＝改回這個錯誤 */
int conv_response(int req, const void *r, size_t len, void *buf, const void **out, size_t *n);
/* 原廠主動送來的消息：1＝轉送 *out / *n，0＝丟掉 */
int conv_unsol(int id, const void *d, size_t len, void *buf, const void **out, size_t *n);
/* 訊號 → 三星狀態列用的格數（主動消息 11091）。1＝有資料 */
int conv_bars(const void *r, size_t len, int32_t bar[7]);
/* 無線電關著（飛航模式）時原廠對這幾題一律回錯誤 1，One UI 會把整次查詢作廢，連 Wi-Fi 通話的註冊也清掉。
 * 改成正常回答「沒有註冊、沒有電信名稱」；選網方式用上次的值。1＝有代答，用 *r / *len（舊格式） */
int conv_off(int req, int mode, const void **r, size_t *len);
void conv_operator(const char *lng, const char *shrt, const char *num);   /* 記住電信名稱，填基地台資料用 */

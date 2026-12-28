/* SPDX-License-Identifier: GPL-2.0-only */
/* UranusOS 通話聲音助手（G9250，radio 身分，不用 root）
 * 高通數據機要由「CSD」服務（QMI 0x14）通知，才會開始送出通話聲音。這裡照原廠順序呼叫原廠的 libcsd-client（32 位元，請從自己的韌體取出）。
 * 只收轉接程式（uid 1001）送來的指令：每則 2 個 int32＝{指令, 值}。 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <stdarg.h>
#include <errno.h>
#include <dlfcn.h>
#include <poll.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/syscall.h>
#include <android/log.h>
#ifndef PEER
#define PEER 1001
#define LIBDIR "/vendor/lib/uranus_snd"
#define QMUX "/dev/socket/qmux_radio/qmux_connect_socket"
#define NAME "uranus_callsound"
#define DELAY 20
#endif
#define VSID 0x10C01000u      /* 原廠的通話編號，一般通話和 VoLTE 相同 */
#define VOLTE_TX 0xC8         /* VoLTE 時送話裝置代號要加這個 */
static void out(const char *f, ...) { char b[200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); __android_log_write(4, "uranus_callsound", b); if (isatty(1) || getenv("T_OUT")) { puts(b); fflush(stdout); } }
/* 原廠程式會關掉 QMUX，改走核心的 IPC router；但那條通道要 root 程式先載入規則，否則永遠卡住。
 * 這兩個函式會蓋過程式庫用到的同名函式：不准開 IPC router（AF 27），也不准關掉 QMUX，這樣就走 qmuxd，不用 root。 */
#define EXPORT __attribute__((visibility("default")))
static volatile int skipped, kept;
EXPORT int socket(int d, int t, int p) { if (d == 27) { skipped++; errno = EAFNOSUPPORT; return -1; } return (int)syscall(SYS_socket, d, t, p); }
EXPORT int qmi_cci_qmux_xport_unregister(int id) { (void)id; kept++; return 0; }
/* init 的參數是「外接 I2S 數據機」，原廠傳 0。沒傳會拿到亂數，聲音就變成 8000 Hz，麥克風送不出去 */
static int (*init_)(int), (*config)(int, int), (*enable)(int, int, uint32_t), (*disable)(void), (*start)(uint32_t, int), (*stop)(uint32_t, int), (*volume)(uint32_t, int, int), (*mute)(uint32_t, int, int);
static int load(const char *dir) {
    static const char *const L[] = {"libmdmdetect", "libidl", "libdiag", "libqmiservices", "libdsutils", "libqmi_client_qmux", "libqmi_encdec", "libsmemlog", "libqmi_cci", "libqmi_common_so", "libssaudio-client", "libcsd-client"};
    void *h = NULL; char p[256]; for (unsigned i = 0; i < sizeof L / sizeof *L; i++) { snprintf(p, sizeof p, "%s/%s.so", dir, L[i]); h = dlopen(p, RTLD_NOW | RTLD_GLOBAL); if (!h) { out("cannot load: %s", dlerror()); return 0; } }
#define S(v, n) do { *(void **)&v = dlsym(h, n); if (!v) { out("missing %s", n); return 0; } } while (0)
    S(init_, "csd_client_init"); S(config, "csd_client_enable_device_config"); S(enable, "csd_client_enable_device"); S(disable, "csd_client_disable_device"); S(start, "csd_client_start_voice"); S(stop, "csd_client_stop_voice"); S(volume, "csd_client_volume"); S(mute, "csd_client_mic_mute");
    return 1;
}
/* 音效程式的路徑代號 → 原廠的收話／送話裝置（取自原廠 libaudio-ril） */
static int device(int path, int *rx, int *tx) {
    switch (path) { case 0: *rx = 7; *tx = 0x22; break;      /* 聽筒 */
    case 1: *rx = 0xA; *tx = 8; break;               /* 有麥克風的耳機 */
    case 2: *rx = 0xF; *tx = 0x23; break;                    /* 擴音 */
    case 3: *rx = 0x30; *tx = 0x31; break;                   /* 藍牙 8k */
    case 5: *rx = 0xA; *tx = 0x1A4 - 0x190; break;            /* 沒麥克風的耳機；加上 VOLTE_TX 是原廠的 0xDC */
    default: return 0; }
    *tx += VOLTE_TX; return 1;
}
static int path = -1, up, vol = -1, ready, talking;
static void begin(void) { if (!ready) { ready = 1; out("connecting to the modem's sound service: %d", init_(0)); } }
static int set_device(void) { int rx, tx; if (!device(path, &rx, &tx)) return -1; int a = config(rx, tx), b = enable(rx, tx, 0x10010); out("device rx %d tx %d -> %d %d", rx, tx, a, b); return b; }
static void handle(int c, int v) {
    begin(); int rx, tx;
    switch (c) {
    case 1: if (!device(v, &rx, &tx)) { out("path %d is not supported", v); return; } if (v == path && up) return; path = v; if (up) { int r = disable(); out("device off -> %d", r); set_device(); } return;
    case 2: if (up || path < 0) return; up = 1; if (set_device() < 0) { int r = 0; for (int i = 0; i < 6 && (usleep(300000), r = set_device()) < 0; i++) {} }      /* 剛連上時服務可能還沒好 */
        { int r = start(VSID, 1); talking = r >= 0; out("voice start -> %d", r); } if (vol >= 0) out("volume %d -> %d", vol, volume(0xFFFFFFFFu, vol, 20)); return;
    case 3: if (v < 0) return; vol = v * 20 > 100 ? 100 : v * 20; if (up) out("volume %d -> %d", vol, volume(0xFFFFFFFFu, vol, 20)); return;
    case 4: if (up) { int a = stop(VSID, 1), b = disable(); out("voice stop -> %d %d", a, b); } up = talking = 0; path = -1; return;
    case 5: if (up) out("mute %d -> %d", !!v, mute(0xFFFFFFFFu, !!v, 20)); return;
    }
}
int main(int argc, char **v) {
    if (!load(argc > 1 ? v[1] : LIBDIR)) return 1;
    if (argc > 2) { int r = argc > 3 ? init_(0) : 0; if (argc > 3) sleep(4); out("ipc router skipped %d times, qmux kept %d times, init %d", skipped, kept, r); out(skipped && (argc < 4 || kept >= 4) ? "CHECK OK" : "CHECK FAILED"); _exit(0); }
    struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; strcpy(a.sun_path + 1, NAME); int on = 1, s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0 || setsockopt(s, SOL_SOCKET, SO_PASSCRED, &on, sizeof on) || bind(s, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(NAME)))) { out("socket: %s", strerror(errno)); return 1; }
    for (int i = 0; access(QMUX, F_OK) && i < 120; i++) sleep(1);
    out("waiting for calls"); time_t t0 = time(NULL);
    for (;;) {
        struct pollfd p = {s, POLLIN, 0}; int r = poll(&p, 1, ready ? -1 : 1000); if (r <= 0) { if (!ready && time(NULL) - t0 >= DELAY) begin(); continue; }
        int32_t m[3]; char cb[CMSG_SPACE(sizeof(struct ucred))]; struct iovec io = {m, sizeof m}; struct msghdr h; memset(&h, 0, sizeof h); h.msg_iov = &io; h.msg_iovlen = 1; h.msg_control = cb; h.msg_controllen = sizeof cb;
        ssize_t n = recvmsg(s, &h, MSG_CMSG_CLOEXEC); struct cmsghdr *c = CMSG_FIRSTHDR(&h); struct ucred u; if (n != 8 || !c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS) continue;
        memcpy(&u, CMSG_DATA(c), sizeof u); if (u.uid != PEER) { out("command from uid %d refused", (int)u.uid); continue; }
        if (m[0] >= 1 && m[0] <= 5) handle(m[0], m[1]);
    }
}

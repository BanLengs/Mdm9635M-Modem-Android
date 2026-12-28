/* SPDX-License-Identifier: GPL-2.0-only */
/* 通話聲音：系統的音效程式（libsecril-client）連到 VND_Multiclient，原廠 RIL 只開 Multiclient，所以由這裡接手。
 * 只准音效服務連線，只放行音量、路徑、時脈、靜音、雙麥克風（conv_sound 會檢查），再交給聲音助手。
 * 要求：[長度 大端][59][編號][長度][內容]；回答：[長度 大端][0][編號][結果][長度] */
#ifndef SND_UID
#define SND_UID 1041
#define SND_NAME "VND_Multiclient"
#define SND_HELPER "uranus_callsound"
#endif
struct snd { int fd; unsigned gen, have; uint8_t in[256]; };
static struct snd sc[4]; static pthread_mutex_t sm = PTHREAD_MUTEX_INITIALIZER; static volatile int snd_path, snd_clock;
static void snd_drop(struct snd *c) { if (c->fd >= 0) close(c->fd); c->fd = -1; c->have = 0; c->gen++; }
static int snd_write(struct snd *c, const int32_t *v, unsigned n) {      /* 呼叫前要鎖 sm */
    uint8_t b[64]; uint32_t l = htonl(n * 4); memcpy(b, &l, 4); memcpy(b + 4, v, n * 4); if (c->fd < 0) return 0;
    if (send(c->fd, b, 4 + n * 4, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)(4 + n * 4)) return 1;
    shutdown(c->fd, SHUT_RDWR); return 0;                                  /* 由讀取的執行緒關閉 */
}
static void snd_answer(int i, unsigned gen, int32_t id, int e) { int32_t v[4] = {0, id, e, 0}; pthread_mutex_lock(&sm); if (sc[i].gen == gen) snd_write(&sc[i], v, 4); pthread_mutex_unlock(&sm); }
/* 高通數據機不吃原廠 RIL 的音量／路徑指令，要由聲音助手（callsound.c）通知 */
static int snd_helper(int c, int v) {
    struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; memcpy(a.sun_path + 1, SND_HELPER, strlen(SND_HELPER)); int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0); if (s < 0) return 0;
    int32_t m[2] = {c, v}; ssize_t n = sendto(s, m, 8, MSG_NOSIGNAL | MSG_DONTWAIT, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(SND_HELPER))); int e = errno; close(s);
    out("sound helper: command %d, value %d%s%s", c, v, n == 8 ? "" : " failed: ", n == 8 ? "" : strerror(e)); return n == 8;
}
static void snd_go(void) { if (snd_path && !snd_clock) { snd_clock = 1; snd_helper(2, 0); } }
static void snd_end(void) { if (snd_path || snd_clock) snd_helper(4, 0); snd_path = snd_clock = 0; }
static void snd_command(int i, unsigned gen, int32_t id, const uint8_t *d, unsigned n) {
    uint8_t c[8]; if (!live) { snd_answer(i, gen, id, E_NOT_AVAILABLE); return; }
    if (!conv_sound(d, n, c)) { out("sound command %d refused, %u bytes, value %d", n > 1 ? d[1] : -1, n, n > 4 ? d[4] : -1); snd_answer(i, gen, id, E_GENERIC); return; }
    int ok = 1; switch (c[1]) {
    case 5: ok = snd_helper(1, c[4]); if (ok) snd_path = 1; break;
    case 3: ok = snd_helper(3, c[5]); snd_go(); break;      /* 音效程式開好通話聲音後才送音量和雙麥克風，這時才開始 */
    case 13: snd_go(); break;
    case 10: if (c[4]) snd_go(); else snd_end(); break;
    case 11: ok = snd_helper(5, c[4]); break;
    }
    snd_answer(i, gen, id, ok ? 0 : E_GENERIC);
}
static void *snd_loop(void *x) {
    (void)x; struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; memcpy(a.sun_path + 1, SND_NAME, strlen(SND_NAME)); socklen_t al = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(SND_NAME));
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (s < 0 || bind(s, (struct sockaddr *)&a, al) || listen(s, 4)) { out("call sound socket: %s", strerror(errno)); if (s >= 0) close(s); return NULL; }
    out("waiting for the sound service");
    for (;;) {
        struct pollfd p[5]; p[0].fd = s; p[0].events = POLLIN; for (int i = 0; i < 4; i++) { p[i + 1].fd = sc[i].fd; p[i + 1].events = POLLIN; p[i + 1].revents = 0; } p[0].revents = 0;
        if (poll(p, 5, -1) < 0) { if (errno == EINTR) continue; sleep(1); continue; }
        for (int i = 0; i < 4; i++) if (p[i + 1].revents) {
            struct snd *c = &sc[i]; ssize_t r = recv(c->fd, c->in + c->have, sizeof c->in - c->have, MSG_DONTWAIT); int bad = !r || (r < 0 && errno != EAGAIN && errno != EINTR); if (r > 0) c->have += (unsigned)r;
            while (!bad && c->have >= 4) {
                uint32_t l; memcpy(&l, c->in, 4); l = ntohl(l); if (l < 12 || l > sizeof c->in - 4) { bad = 1; break; } if (c->have < 4 + l) break;
                int32_t h[3]; memcpy(h, c->in + 4, 12); if (h[0] != 59 || h[2] < 0 || (uint32_t)h[2] > l - 12) { bad = 1; break; }
                uint8_t d[256]; memcpy(d, c->in + 16, (size_t)h[2]); c->have -= 4 + l; memmove(c->in, c->in + 4 + l, c->have);
                snd_command(i, c->gen, h[1], d, (unsigned)h[2]);
            }
            if (bad) { pthread_mutex_lock(&sm); snd_drop(c); pthread_mutex_unlock(&sm); int more = 0; for (int q = 0; q < 4; q++) more |= sc[q].fd >= 0; if (!more) snd_end(); out("sound service left"); }
        }
        if (p[0].revents) {
            int f = accept4(s, NULL, NULL, SOCK_CLOEXEC); if (f < 0) { if (errno != EAGAIN && errno != EINTR) sleep(1); continue; }
            struct ucred u; socklen_t ul = sizeof u; int i = 0; if (getsockopt(f, SOL_SOCKET, SO_PEERCRED, &u, &ul) || u.uid != SND_UID) { out("sound connection refused, uid %d", (int)u.uid); close(f); continue; }
            pthread_mutex_lock(&sm); while (i < 4 && sc[i].fd >= 0) i++; if (i < 4) { sc[i].fd = f; sc[i].have = 0; } pthread_mutex_unlock(&sm); if (i == 4) close(f); out(i < 4 ? "sound service connected" : "too many sound connections");
        }
    }
}
static void snd_start(void) { for (int i = 0; i < 4; i++) sc[i].fd = -1; pthread_t t; pthread_create(&t, NULL, snd_loop, NULL); }

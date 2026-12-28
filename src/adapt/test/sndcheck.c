/* SPDX-License-Identifier: GPL-2.0-only */
/* 手機上：用真正的 libsecril-client 連到 sound.inc，確認指令有正確交給聲音助手（這裡用假的助手接收） */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <poll.h>
#include <stddef.h>
#include "../conv.h"
#define SND_UID getuid()
#define SND_NAME "TST_Multiclient"      /* 手機上的 uranus_rild 已占用 VND_ 的名稱，所以用只改名字的程式庫複本測 */
#define SND_HELPER "uranus_sndcheck"
#ifndef E_GENERIC
#define E_GENERIC 2
#define E_NOT_AVAILABLE 1
#endif
static volatile int live = 1; static void out(const char *f, ...) { (void)f; }
static int n, bad, hs;
#define C(e) do { n++; if (!(e)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #e); } } while (0)
#include "../sound.inc"
static int next(int c, int v) { int32_t m[3]; ssize_t r = recv(hs, m, sizeof m, 0); if (r != 8 || m[0] != c || m[1] != v) { printf("got %zd: %d %d, want %d %d\n", r, r == 8 ? m[0] : -1, r == 8 ? m[1] : -1, c, v); return 0; } return 1; }
static int none(void) { int32_t m[3]; usleep(60000); return recv(hs, m, sizeof m, MSG_DONTWAIT) < 0; }
int main(int argc, char **v) {
    void *h = dlopen(v[argc - 1], RTLD_NOW); if (!h) { printf("LOAD %s\n", dlerror()); return 1; }
#define F(r, nm, ...) r (*nm)(__VA_ARGS__) = (r (*)(__VA_ARGS__))dlsym(h, #nm); if (!nm) { printf("missing %s\n", #nm); return 1; }
    F(void *, OpenClient_RILD, void) F(int, Connect_RILD, void *) F(int, isConnected_RILD, void *) F(int, Disconnect_RILD, void *) F(int, SetCallVolume, void *, int, int) F(int, SetCallAudioPath, void *, int, int) F(int, SetCallClockSync, void *, int) F(int, SetTwoMicControl, void *, int, int) F(int, SetMute, void *, int)
    struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; strcpy(a.sun_path + 1, SND_HELPER); hs = socket(AF_UNIX, SOCK_DGRAM, 0); struct timeval tv = {2, 0}; setsockopt(hs, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); C(!bind(hs, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(SND_HELPER))));
    snd_start(); usleep(200000); void *c = OpenClient_RILD(); C(c); C(!Connect_RILD(c)); usleep(200000); C(isConnected_RILD(c));
    for (int call = 0; call < 3; call++) {      /* 三通電話 */
        C(!SetCallAudioPath(c, 0, 0)); C(next(1, 0)); C(none()); C(!SetCallVolume(c, 0, 3)); C(next(3, 3)); C(next(2, 0)); C(!SetTwoMicControl(c, 0, 1)); C(none());
        C(!SetCallAudioPath(c, 2, 0)); C(next(1, 2)); C(!SetMute(c, 1)); C(next(5, 1)); C(!SetMute(c, 0)); C(next(5, 0)); C(!SetCallClockSync(c, 0)); C(next(4, 0)); C(none()); }
    C(!SetCallAudioPath(c, 0, 0)); C(next(1, 0)); C(!SetTwoMicControl(c, 0, 1)); C(next(2, 0));      /* 只有雙麥克風指令也會開始 */
    for (int i = 0; i < 100; i++) { C(!SetCallVolume(c, 0, i % 6)); C(next(3, i % 6)); usleep(3000); }      /* 超過 32 次：回答有釋放編號才會過 */
    live = 0; for (int i = 0; i < 40; i++) { SetCallVolume(c, 0, 2); usleep(3000); } C(none()); live = 1;
    C(!Disconnect_RILD(c)); C(next(4, 0)); C(none());                                              /* 音效程式斷線＝掛斷 */
    printf("real sound client (%zu bit): %d checks, %d failures\n", sizeof(void *) * 8, n, bad); fflush(stdout); _exit(!!bad); }

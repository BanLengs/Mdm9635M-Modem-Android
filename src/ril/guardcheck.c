/* SPDX-License-Identifier: GPL-2.0-only */
/* 假的程式庫：確認載入後它呼叫的函式會被主程式的保護接走。名稱用 libsec-ril.so 放在另一個資料夾測 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
int property_set(const char *, const char *); int property_get(const char *, char *, const char *); int __android_log_buf_print(int, int, const char *, const char *, ...); int execvp(const char *, char *const *);
int qmi_wds_start_nw_if(void); static int bad, n, f0; static void ck(const char *w, int ok) { n++; if (!ok) { bad++; } dprintf(1, "%s %s\n", ok ? "PASS" : "FAIL", w); }
void *RIL_Init(void *e, int c, char **v) { (void)e; (void)c; (void)v; return NULL; }
__attribute__((constructor)) static void go(void) {
#define EF(x) (errno = 0, (x) , errno == EROFS)
    ck("efs create", EF(open("/efs/uranus_x", O_CREAT | O_WRONLY, 0600))); ck("efs fopen w", EF(fopen("/efs/imei/uranus_x", "w"))); ck("efs unlink", EF(unlink("/efs/uranus_x"))); ck("efs rename", EF(rename("/efs/uranus_x", "/efs/y")));
    ck("esoc read", EF(open("/dev/esoc-0", O_RDONLY))); ck("esoc rw", EF(open("/dev/esoc-0", O_RDWR))); ck("block", EF(open("/dev/block/param", O_RDONLY))); ck("sys write", EF(open("/sys/power/state", O_WRONLY))); ck("proc fopen", EF(fopen("/proc/sys/net/core/netdev_budget", "w"))); ck("data write", EF(fopen("/data/local/tmp/uranus_x", "w")));
    f0 = open("/system/etc/data/netmgr_config.xml", O_RDONLY); ck("stock config found", f0 >= 0); if (f0 >= 0) close(f0); errno = 0; ck("own socket file allowed", unlink("/dev/socket/qmux_radio/none") == -1 && errno != EROFS); ck("socket dotdot", EF(unlink("/dev/socket/qmux_radio/../x"))); ck("wds start", qmi_wds_start_nw_if() == -1);
    ck("dotdot", EF(open("/data/vendor/uranus_ril/../x", O_WRONLY))); ck("system", EF(system("echo SHOULD_NOT_RUN"))); ck("popen", EF(popen("echo SHOULD_NOT_RUN", "r"))); char *a[] = {"echo", "SHOULD_NOT_RUN", 0}; ck("execvp", EF(execvp("echo", a))); ck("fork", fork() == -1); ck("kill", kill(getppid(), 0) == -1 && errno == EPERM);
    char b[100]; property_set("debug.uranus.selftest", "356938035643809"); property_get("debug.uranus.selftest", b, "none"); ck("property private", !strcmp(b, "356938035643809")); property_get("no.such.prop", b, "dflt"); ck("property default", !strcmp(b, "dflt")); property_get("ro.product.cpu.abi", b, ""); ck("property real", !strncmp(b, "arm64", 5));
    int f = open("/proc/version", O_RDONLY); ck("normal read", f >= 0); close(f); FILE *q = fopen("/proc/version", "r"); ck("normal fopen", q != NULL); if (q) fclose(q);
    __android_log_buf_print(1, 4, "T", "imei 356938035643809 iccid 89860012345678901234F dump 08 29 43 00 12 34 56 ptr %d ok 1234 v3.0", 7);
    dprintf(1, "FAILURES %d of %d\n", bad, n); _exit(bad != 0);
}

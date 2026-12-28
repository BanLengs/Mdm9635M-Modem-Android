/* SPDX-License-Identifier: GPL-2.0-only */
// UranusOS: loads the call sound DSP firmware once after boot (SM-G9250, WM1840).
// The sound service writes the DSP tuning before the voice PCM is open, but the kernel only creates
// those controls when the firmware is loaded, so the first call after boot had no tuning.
// Opens the voice PCM for a moment with AIF2 looped through DSP3 and DSP4. No microphone, no speaker.
// Needs group audio, no root. Exit: 0 ready, 1 failed (everything put back), 2 voice PCM is in use.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sound/asound.h>
#ifdef __ANDROID__
#include <android/log.h>
#define L(...) __android_log_print(ANDROID_LOG_INFO, "uranus_audiowarm", __VA_ARGS__)
#else
#define L(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif
#ifdef TEST
int t_open(const char *, int); int t_ioctl(int, unsigned long, void *); int t_close(int);
#define open(p, f) t_open(p, f)
#define ioctl(f, r, a) t_ioctl(f, (unsigned long)(r), a)
#define close(f) t_close(f)
#endif
static int ctl = -1;
static const char *WANT[] = {"DSP3 XM f003:0", "DSP3 XM f003:1", "DSP4 XM f011:0", "DSP4 XM f011:1"};
// order matters: firmware can only change while the DSP is off, so it is set first and put back last
static struct { const char *name, *val; unsigned old; int saved; } SET[] = {
    {"DSP3 Firmware", "TX_WB", 0, 0}, {"DSP4 Firmware", "RX_WB", 0, 0},
    {"DSP3L Input 1", "AIF2RX1", 0, 0}, {"DSP4 Aux 1", "AIF2RX1", 0, 0},
    {"AIF2TX1 Input 1", "DSP3.1", 0, 0}, {"AIF2TX2 Input 1", "DSP4.1", 0, 0}};
#define N(a) (sizeof(a) / sizeof(*a))

static void name(struct snd_ctl_elem_id *id, const char *n) {
    memset(id, 0, sizeof *id); id->iface = SNDRV_CTL_ELEM_IFACE_MIXER; snprintf((char *)id->name, sizeof id->name, "%s", n);
}
static int exists(const char *n) { struct snd_ctl_elem_info i; memset(&i, 0, sizeof i); name(&i.id, n); return ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &i) == 0; }
static int ready(void) { for (unsigned k = 0; k < N(WANT); k++) if (!exists(WANT[k])) return 0; return 1; }
static int item(const char *n, const char *v) {            // number of an enum text, -1 = none
    struct snd_ctl_elem_info i; unsigned c = 1;
    for (unsigned k = 0; k < c; k++) {
        memset(&i, 0, sizeof i); name(&i.id, n); i.value.enumerated.item = k;
        if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &i) || i.type != SNDRV_CTL_ELEM_TYPE_ENUMERATED) return -1;
        c = i.value.enumerated.items; if (!strcmp(i.value.enumerated.name, v)) return (int)k;
    }
    return -1;
}
static int get(const char *n, unsigned *v) { struct snd_ctl_elem_value e; memset(&e, 0, sizeof e); name(&e.id, n); if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_READ, &e)) return -1; *v = e.value.enumerated.item[0]; return 0; }
static int put(const char *n, unsigned v) { struct snd_ctl_elem_value e; memset(&e, 0, sizeof e); name(&e.id, n); e.value.enumerated.item[0] = v; return ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &e) < 0 ? -1 : 0; }

static void one(struct snd_pcm_hw_params *p, int k, unsigned v) { struct snd_interval *i = &p->intervals[k - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; i->min = i->max = v; i->integer = 1; }
static void bit(struct snd_pcm_hw_params *p, int k, unsigned v) { struct snd_mask *m = &p->masks[k - SNDRV_PCM_HW_PARAM_FIRST_MASK]; memset(m, 0, sizeof *m); m->bits[v >> 5] = 1u << (v & 31); }
static int pcm(const char *dev) {                          // same format as a wide band call
    int fd = open(dev, O_RDWR | O_NONBLOCK | O_CLOEXEC); if (fd < 0) return -errno;
    struct snd_pcm_hw_params p; memset(&p, 0, sizeof p);
    for (unsigned k = 0; k < N(p.masks); k++) memset(&p.masks[k], 0xff, sizeof p.masks[k]);
    for (unsigned k = 0; k < N(p.intervals); k++) p.intervals[k].max = ~0u;
    p.rmask = ~0u; p.info = ~0u;
    bit(&p, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED); bit(&p, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
    one(&p, SNDRV_PCM_HW_PARAM_CHANNELS, 2); one(&p, SNDRV_PCM_HW_PARAM_RATE, 16000);
    p.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min = 2048; one(&p, SNDRV_PCM_HW_PARAM_PERIODS, 6);
    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p)) { int e = errno; close(fd); return -e; }
    return fd;
}
static int back(void) {
    int bad = 0;
    for (int k = N(SET) - 1; k >= 0; k--) if (SET[k].saved) {
        int r = -1; for (int t = 0; r && t < 20; t++) { r = put(SET[k].name, SET[k].old); if (r) usleep(50000); }
        if (r) { L("could not put back %s", SET[k].name); bad = 1; }
    }
    return bad;
}
int main(void) {
    int out = -1, in = -1, ok = 0, want[N(SET)];
    ctl = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC); if (ctl < 0) { L("no mixer: %s", strerror(errno)); return 1; }
    if (ready()) { L("already loaded"); close(ctl); return 0; }
    for (unsigned k = 0; k < N(SET); k++) if ((want[k] = item(SET[k].name, SET[k].val)) < 0 || get(SET[k].name, &SET[k].old)) { L("no %s = %s on this phone, nothing changed", SET[k].name, SET[k].val); close(ctl); return 1; }
    // the voice PCM first: when a call is using it nothing is touched
    if ((out = pcm("/dev/snd/pcmC0D1p")) < 0 || (in = pcm("/dev/snd/pcmC0D1c")) < 0) {
        int e = out < 0 ? -out : -in; L("voice PCM: %s, nothing changed", strerror(e)); if (out >= 0) close(out); close(ctl); return e == EBUSY || e == EAGAIN ? 2 : 1;
    }
    ok = 1;
    for (unsigned k = 0; ok && k < N(SET); k++) { SET[k].saved = 1; if (put(SET[k].name, want[k])) { L("cannot set %s: %s", SET[k].name, strerror(errno)); ok = 0; } }
    if (ok && (ioctl(out, SNDRV_PCM_IOCTL_PREPARE, NULL) || ioctl(in, SNDRV_PCM_IOCTL_PREPARE, NULL))) { L("prepare: %s", strerror(errno)); ok = 0; }
    if (ok) { ok = 0; for (int t = 0; t < 40 && !(ok = ready()); t++) usleep(50000); }
    close(in); close(out);
    if (back()) ok = 0;
    L(ok ? "call sound tuning is ready" : "failed"); close(ctl);
    return ok ? 0 : 1;
}

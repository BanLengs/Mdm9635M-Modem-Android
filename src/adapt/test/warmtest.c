/* SPDX-License-Identifier: GPL-2.0-only */
// fake mixer + voice PCM: DSP tuning controls appear only after PREPARE while the loop is routed
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sound/asound.h>
static const char *E_[6][4] = {{"MBC","TX_NB","TX_WB"},{"MBC","RX_NB","RX_WB"},{"None","IN1L","AIF2RX1"},{"None","ASRC1IN2L","AIF2RX1"},{"None","ASRC1IN1L","DSP3.1"},{"None","ASRC1IN1R","DSP4.1"}};
static const char *NM[6] = {"DSP3 Firmware","DSP4 Firmware","DSP3L Input 1","DSP4 Aux 1","AIF2TX1 Input 1","AIF2TX2 Input 1"};
static unsigned V[6] = {0,0,1,1,1,1}; static int prep[8], loaded, opened, writes; static const char *M;
#define IS(x) (!strcmp(M, x))
static int routed(void) { return V[2]==2 && V[3]==2 && V[4]==2 && V[5]==2; }
static int running(void) { return prep[5] && prep[6] && routed() && (opened & 3) == 3; }
int t_open(const char *p, int f) { (void)f; if (strstr(p, "control")) return 4; if (IS("busy")) { errno = EBUSY; return -1; } int c = p[strlen(p)-1]=='c'; if (IS("nocap") && c) { errno = EINVAL; return -1; } opened |= 1<<c; return c ? 6 : 5; }
int t_close(int f) { if (f>=5) { opened &= ~(1<<(f-5)); prep[f]=0; } return 0; }
static int idx(const unsigned char *n) { for (int i=0;i<6;i++) if (!strcmp((char*)n,NM[i])) return i; return -1; }
int t_ioctl(int f, unsigned long r, void *a) {
    if (r == SNDRV_CTL_IOCTL_ELEM_INFO) { struct snd_ctl_elem_info *i=a; int k=idx(i->id.name);
        if (k<0) { if (loaded && strstr((char*)i->id.name," XM ")) return 0; errno=ENOENT; return -1; }
        if (IS("missing") && k==3) { errno=ENOENT; return -1; }
        i->type=SNDRV_CTL_ELEM_TYPE_ENUMERATED; unsigned q=i->value.enumerated.item; i->value.enumerated.items=3; strcpy(i->value.enumerated.name,E_[k][q]); return 0; }
    struct snd_ctl_elem_value *e=a;
    if (r == SNDRV_CTL_IOCTL_ELEM_READ) { e->value.enumerated.item[0]=V[idx(e->id.name)]; return 0; }
    if (r == SNDRV_CTL_IOCTL_ELEM_WRITE) { int k=idx(e->id.name); writes++; if (k<2 && running()) { errno=EBUSY; return -1; } if (IS("setfail") && k==4 && e->value.enumerated.item[0]==2) { errno=EIO; return -1; } V[k]=e->value.enumerated.item[0]; return 1; }
    if (r == SNDRV_PCM_IOCTL_HW_PARAMS) { struct snd_pcm_hw_params *p=a; return p->intervals[SNDRV_PCM_HW_PARAM_RATE-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min==16000 ? 0 : -1; }
    if (r == SNDRV_PCM_IOCTL_PREPARE) { if (IS("prepfail")) { errno=EIO; return -1; } prep[f]=1; if (running() && V[0]==2 && V[1]==2 && !IS("noload")) loaded=1; return 0; }
    abort();
}
__attribute__((constructor)) static void c(void) { M=getenv("M"); if (IS("have")) loaded=1; }
__attribute__((destructor)) static void d(void) { static unsigned o[6]={0,0,1,1,1,1}; printf("%s restored=%d closed=%d loaded=%d writes=%d\n", M, !memcmp(o,V,sizeof o), !opened, loaded, writes); }

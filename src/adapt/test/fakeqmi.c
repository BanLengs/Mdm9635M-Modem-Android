/* SPDX-License-Identifier: GPL-2.0-only */
/* pretend stock libraries for voicedomain.c; behaviour from env M, every request is written to stderr */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static int dom=0,n0,tries; static int M(const char*s){const char*e=getenv("M");return e&&!strcmp(e,s);}
void*nas_get_service_object_internal_v01(int a,int b,int c){return a==1&&b==0x52&&c==6&&!M("noobj")?(void*)&dom:0;}
int qmi_client_init_instance(void*o,unsigned i,void*a,void*b,void*p,uint32_t t,void**h){(void)a;(void)b;(void)p;(void)t; if(o!=&dom||i!=0xffff)abort(); tries++; if(M("late")&&tries<3)return -9; if(M("down"))return -9; if(getenv("START"))dom=atoi(getenv("START")); *h=&n0; return 0;}
int qmi_client_send_raw_msg_sync(void*h,unsigned m,void*q,unsigned l,void*r,unsigned rs,unsigned*rl,unsigned t){(void)t; if(h!=&n0||rs<100)abort(); uint8_t*o=r,*b=q; fprintf(stderr,"%x:",m); for(unsigned i=0;i<l;i++)fprintf(stderr,"%02x",b[i]); fputc(' ',stderr);
 uint8_t ok[]={2,4,0,0,0,0,0},no[]={2,4,0,1,0,48,0}; if(M("timeout"))return -2;
 if(m==0x33){ if(M("reject")){memcpy(o,no,7);*rl=7;return 0;} if(!M("ignored"))dom=b[7]; memcpy(o,ok,7);*rl=7;return 0;}
 if(m!=0x34)abort(); memcpy(o,ok,7); uint8_t d[]={0x10,1,0,0,0x1f,4,0,9,0,0,0,0x20,4,0,dom,0,0,0}; unsigned k=sizeof d; if(M("nofield"))k=11; if(M("odd"))d[15]=1; if(M("cut"))k-=2; if(M("empty")){*rl=0;return 0;} memcpy(o+7,d,k); *rl=7+k; return 0;}
int qmi_client_release(void*h){ if(h!=&n0)abort(); fputs("rel",stderr); return 0;}

/* SPDX-License-Identifier: GPL-2.0-only */
/* 替代 libperipheral_client：沒有 pm-service，數據機由 mdm_helper 管。回報成功，讓 RIL 不去碰 /dev/esoc-0 */
#include <stddef.h>
static int token;
int pm_client_register(void *cb, void *cd, const char *dev, const char *cl, int *st, void **h) { (void)cb; (void)cd; (void)dev; (void)cl; if (st) *st = 0; if (h) *h = &token; return 0; }
int pm_client_unregister(void *h) { (void)h; return 0; }
int pm_client_connect(void *h) { (void)h; return 0; }
int pm_client_disconnect(void *h) { (void)h; return 0; }
int pm_client_event_acknowledge(void *h, int e) { (void)h; (void)e; return 0; }

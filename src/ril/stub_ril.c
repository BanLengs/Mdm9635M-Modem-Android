/* SPDX-License-Identifier: GPL-2.0-only */
/* 替代原廠 libril：載入測試只需要這幾個名稱（SAP 功能，不會用到） */
#include <stddef.h>
#include <stdint.h>
struct pb { void *a, *b; size_t c, d; const char *e; };
struct pb pb_istream_from_buffer(void *b, size_t n) { (void)b; (void)n; struct pb s = {0}; return s; }
struct pb pb_ostream_from_buffer(void *b, size_t n) { (void)b; (void)n; struct pb s = {0}; return s; }
int pb_decode(void *s, const void *f, void *d) { (void)s; (void)f; (void)d; return 0; }
int pb_encode(void *s, const void *f, const void *d) { (void)s; (void)f; (void)d; return 0; }
void RIL_onUnsolicitedResponse(int c, const void *d, size_t n) { (void)c; (void)d; (void)n; }
void RIL_onRequestComplete(void *t, int e, void *d, size_t n) { (void)t; (void)e; (void)d; (void)n; }

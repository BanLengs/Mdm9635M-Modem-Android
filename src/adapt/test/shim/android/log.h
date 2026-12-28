/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdio.h>
#define ANDROID_LOG_INFO 4
static inline int __android_log_write(int p, const char *t, const char *b) { (void)p; (void)t; (void)b; return 1; }

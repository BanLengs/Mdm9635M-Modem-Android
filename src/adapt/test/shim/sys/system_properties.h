/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#define PROP_VALUE_MAX 92
static inline int __system_property_get(const char *k, char *v) { (void)k; v[0] = 0; return 0; }

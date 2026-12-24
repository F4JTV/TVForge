/*
 * Minimal GNU Radio compatibility layer for TVForge.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_ATTRIBUTES_H
#define TVFORGE_GR_COMPAT_ATTRIBUTES_H
#define __GR_ATTR_EXPORT
#define __GR_ATTR_IMPORT
#define __GR_ATTR_ALIGNED(x) alignas(x)
#endif

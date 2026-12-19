/*
 * Copyright (C) 2026 Zhang Cw
 *
 * This file is part of pacman-gui.
 *
 * pacman-gui is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * pacman-gui is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with pacman-gui.  If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

#ifndef SDLGUI_THEME_DATA_H
#define SDLGUI_THEME_DATA_H

#include <stddef.h>

typedef struct {
    const char *key;
    unsigned builtin;
    size_t palette_index;
    int legacy_index;   /* 0.0.1 的专用槽位，-1 表示没有 */
}theme_color_rule_t;

typedef enum {
    THEME_SIZE,
    THEME_NONNEGATIVE_SIZE,
    THEME_RADIUS,
    THEME_TIME
}theme_number_kind_t;

typedef struct {
    const char *key;
    const char *legacy_key;
    const char *related_key;   /* 旧版缺项时优先借用同类控件的显式配置 */
    double fallback;
    theme_number_kind_t kind;
}theme_number_rule_t;

extern const char *const theme_versions[];
extern const char theme_builtin_slice_name[];
extern const unsigned builtin_text_colors[3];
extern const unsigned builtin_text_size[3];
extern const char *const builtin_font_names[3];
extern const theme_color_rule_t theme_color_rules[];
extern const theme_number_rule_t theme_number_rules[];

#endif

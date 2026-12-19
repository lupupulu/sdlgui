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

#include "theme_data.h"

/* 首项是当前配置版本，后续版本只用于兼容读取。 */
const char *const theme_versions[]={"0.0.3","0.0.2","0.0.1",NULL};

/* 内置主题参考 Windows 95，使用银灰表面、深蓝选中项和直角控件。 */
const char theme_builtin_slice_name[]="light";
const unsigned builtin_text_colors[]={0x000000FF,0x404040FF,0x000000FF};
const unsigned builtin_text_size[]={18,14,13};
const char *const builtin_font_names[]={"sans-serif","sans-serif","sans-serif"};

const theme_color_rule_t theme_color_rules[]={
    {.key="color.0",.builtin=0xC0C0C0FF,.palette_index=0,.legacy_index=-1},
    {.key="color.1",.builtin=0xFFFFFFFF,.palette_index=1,.legacy_index=-1},
    {.key="color.2",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="color.3",.builtin=0x808080FF,.palette_index=3,.legacy_index=-1},
    {.key="divider",.builtin=0x808080FF,.palette_index=3,.legacy_index=-1},
    {.key="button.normal",.builtin=0xC0C0C0FF,.palette_index=0,.legacy_index=2},
    {.key="button.confirm",.builtin=0xA0A0A0FF,.palette_index=2,.legacy_index=3},
    {.key="button.highlight",.builtin=0xDFDFDFFF,.palette_index=1,.legacy_index=4},
    {.key="button.border",.builtin=0x000000FF,.palette_index=3,.legacy_index=-1},
    {.key="input.focus_border",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="checkbox.off",.builtin=0x808080FF,.palette_index=3,.legacy_index=-1},
    {.key="checkbox.on",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="checkbox.check",.builtin=0xFFFFFFFF,.palette_index=1,.legacy_index=-1},
    {.key="switch.off",.builtin=0x808080FF,.palette_index=3,.legacy_index=5},
    {.key="switch.on",.builtin=0x000080FF,.palette_index=2,.legacy_index=6},
    {.key="progress.track",.builtin=0xFFFFFFFF,.palette_index=0,.legacy_index=-1},
    {.key="progress.fill",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="slider.normal",.builtin=0x808080FF,.palette_index=3,.legacy_index=7},
    {.key="slider.highlight",.builtin=0x000080FF,.palette_index=2,.legacy_index=8},
    {.key="selector.track",.builtin=0x808080FF,.palette_index=0,.legacy_index=-1},
    {.key="selector.selected",.builtin=0xC0C0C0FF,.palette_index=2,.legacy_index=-1},
    {.key="sidebar.hover",.builtin=0xDFDFDFFF,.palette_index=1,.legacy_index=-1},
    {.key="sidebar.selected",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="sidebar.selected_text",.builtin=0xFFFFFFFF,.palette_index=1,.legacy_index=-1},
    {.key="message.background",.builtin=0x000080FF,.palette_index=2,.legacy_index=-1},
    {.key="message.text",.builtin=0xFFFFFFFF,.palette_index=1,.legacy_index=-1},
    {0}
};

const theme_number_rule_t theme_number_rules[]={
    {.key="item_height",.legacy_key="item_height",.fallback=40.0,.kind=THEME_SIZE},
    {.key="button.height",.related_key="item_height",.legacy_key="button_height",.fallback=32.0,.kind=THEME_SIZE},
    {.key="button.animation_time",.legacy_key="button_animation_time",.fallback=150.0,.kind=THEME_TIME},
    {.key="button.rrect",.legacy_key="rect_round_corner",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="switch.height",.legacy_key=NULL,.fallback=20.0,.kind=THEME_SIZE},
    {.key="switch.width",.legacy_key="switch_width",.fallback=44.0,.kind=THEME_SIZE},
    {.key="switch.icon_height",.legacy_key="switch_icon_height",.fallback=20.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="switch.animation_time",.legacy_key="switch_animation_time",.fallback=150.0,.kind=THEME_TIME},
    {.key="switch.rrect",.related_key="button.rrect",.legacy_key=NULL,.fallback=0.0,.kind=THEME_RADIUS},
    {.key="checkbox.size",.related_key="switch.height",.legacy_key=NULL,.fallback=16.0,.kind=THEME_SIZE},
    {.key="checkbox.rrect",.related_key="button.rrect",.legacy_key=NULL,.fallback=0.0,.kind=THEME_RADIUS},
    {.key="checkbox.animation_time",.legacy_key=NULL,.fallback=180.0,.kind=THEME_TIME},
    {.key="selector.item_width",.legacy_key="selector_item_width",.fallback=80.0,.kind=THEME_SIZE},
    {.key="selector.rrect",.related_key="button.rrect",.legacy_key=NULL,.fallback=0.0,.kind=THEME_RADIUS},
    {.key="tab.animation_time",.legacy_key=NULL,.fallback=240.0,.kind=THEME_TIME},
    {.key="sidebar.width",.legacy_key=NULL,.fallback=192.0,.kind=THEME_SIZE},
    {.key="sidebar.animation_time",.legacy_key=NULL,.fallback=180.0,.kind=THEME_TIME},
    {.key="message.max_width_offset",.legacy_key=NULL,.fallback=0.9,.kind=THEME_SIZE},
    {.key="message.animation_time",.legacy_key=NULL,.fallback=100.0,.kind=THEME_TIME},
    {.key="message.rrect",.related_key="button.rrect",.legacy_key=NULL,.fallback=0.0,.kind=THEME_RADIUS},
    {.key="message.last_time",.legacy_key=NULL,.fallback=1000.0,.kind=THEME_TIME},
    {.key="progress.animation_time",.legacy_key=NULL,.fallback=1400.0,.kind=THEME_TIME},
    {.key="progress.height",.related_key="slider.width",.legacy_key=NULL,.fallback=8.0,.kind=THEME_SIZE},
    {.key="progress.rrect",.related_key="slider.rrect",.legacy_key=NULL,.fallback=0.0,.kind=THEME_RADIUS},
    {.key="slider.width",.legacy_key="slider_width",.fallback=6.0,.kind=THEME_SIZE},
    {.key="slider.least_height",.related_key="button.height",.legacy_key="slider_least_height",.fallback=32.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="slider.animation_time",.legacy_key="slider_animation_time",.fallback=200.0,.kind=THEME_TIME},
    {.key="slider.vertical.animation_time",.legacy_key=NULL,.fallback=0.0,.kind=THEME_TIME},
    {.key="slider.rrect",.related_key="button.rrect",.legacy_key="rect_round_corner",.fallback=0.0,.kind=THEME_RADIUS},
    {0}
};

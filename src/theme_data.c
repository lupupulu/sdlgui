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

#include <stdint.h>
#include "theme_data.h"

/* 首项是当前配置版本，后续版本只用于兼容读取。 */
const char *const theme_versions[]={"0.0.4",NULL};

/* 内置主题参考 Windows 95，使用银灰表面、深蓝选中项和直角控件。 */
const char theme_builtin_slice_name[]="light";
const uint32_t builtin_text_colors[]={0x000000FF,0x404040FF,0x000000FF,0x404040FF};
const uint16_t builtin_text_size[]={18,14,13,11};
const char *const builtin_font_names[]={"sans-serif","sans-serif","sans-serif","sans-serif"};

const theme_color_rule_t theme_color_rules[]={
    {.key="color.0",.builtin=0xC0C0C0FF,.palette_index=0},
    {.key="color.1",.builtin=0xFFFFFFFF,.palette_index=1},
    {.key="color.2",.builtin=0x000080FF,.palette_index=2},
    {.key="color.3",.builtin=0x808080FF,.palette_index=3},
    {.key="divider",.builtin=0x808080FF,.palette_index=3},
    {.key="button.normal",.builtin=0xC0C0C0FF,.palette_index=0},
    {.key="button.confirm",.builtin=0xA0A0A0FF,.palette_index=2},
    {.key="button.highlight",.builtin=0xDFDFDFFF,.palette_index=1},
    {.key="button.border",.builtin=0x000000FF,.palette_index=3},
    {.key="input.focus_border",.builtin=0x000080FF,.palette_index=2},
    {.key="html.link",.builtin=0x000080FF,.palette_index=2},
    {.key="html.code",.builtin=0xC0C0C0FF,.palette_index=0},
    {.key="table.header",.builtin=0xC0C0C0FF,.palette_index=0},
    {.key="table.text",.builtin=0x000000FF,.palette_index=0},
    {.key="table.border",.builtin=0x808080FF,.palette_index=3},
    {.key="table.accent",.builtin=0x000080FF,.palette_index=2},
    {.key="checkbox.off",.builtin=0x808080FF,.palette_index=3},
    {.key="checkbox.on",.builtin=0x000080FF,.palette_index=2},
    {.key="checkbox.check",.builtin=0xFFFFFFFF,.palette_index=1},
    {.key="switch.off",.builtin=0x808080FF,.palette_index=3},
    {.key="control_bar.track",.builtin=0x808080FF,.palette_index=3},
    {.key="switch.on",.builtin=0x000080FF,.palette_index=2},
    {.key="control_bar.fill",.builtin=0x000080FF,.palette_index=2},
    {.key="progress.track",.builtin=0xFFFFFFFF,.palette_index=0},
    {.key="progress.fill",.builtin=0x000080FF,.palette_index=2},
    {.key="slider.normal",.builtin=0x808080FF,.palette_index=3},
    {.key="slider.highlight",.builtin=0x000080FF,.palette_index=2},
    {.key="selector.track",.builtin=0x808080FF,.palette_index=0},
    {.key="selector.selected",.builtin=0xC0C0C0FF,.palette_index=2},
    {.key="file_input.highlight",.builtin=0xDFDFDFFF,.palette_index=1},
    {.key="button_icon.highlight",.builtin=0xDFDFDFFF,.palette_index=1},
    {.key="sidebar.hover",.builtin=0xDFDFDFFF,.palette_index=1},
    {.key="sidebar.selected",.builtin=0x000080FF,.palette_index=2},
    {.key="sidebar.selected_text",.builtin=0xFFFFFFFF,.palette_index=1},
    {.key="message.background",.builtin=0x000080FF,.palette_index=2},
    {.key="message.text",.builtin=0xFFFFFFFF,.palette_index=1},
    {.key="menu.background",.builtin=0xFFFFFFFF,.palette_index=1},
    {.key="menu.highlight",.builtin=0x000080FF,.palette_index=2},
    {.key="menu.text",.builtin=0x000000FF,.palette_index=0},
    {.key="menu.border",.builtin=0x808080FF,.palette_index=3},
    {.key="controller_point.outer",.builtin=0x000000FF,.palette_index=0},
    {.key="controller_point.inner",.builtin=0x000000FF,.palette_index=0},
    {.key="controller_point.confirm",.builtin=0x000080FF,.palette_index=2},
    {0}
};

const theme_number_rule_t theme_number_rules[]={
    {.key="html.gap",.fallback=8.0,.kind=THEME_SIZE},
    {.key="table.rrect",.related_key="button.rrect",.fallback=8.0,.kind=THEME_RADIUS},
    {.key="table.toolbar_height",.related_key="button.height",.fallback=32.0,.kind=THEME_SIZE},
    {.key="table.caret_blink_time",.fallback=500.0,.kind=THEME_TIME},
    {.key="item.height",.fallback=40.0,.kind=THEME_SIZE},
    {.key="item.bar.gap",.fallback=1.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="button.height",.related_key="item.height",.fallback=32.0,.kind=THEME_SIZE},
    {.key="button.animation_time",.fallback=150.0,.kind=THEME_TIME},
    {.key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="menu.height_per_item",.fallback=20.0,.kind=THEME_SIZE},
    {.key="menu.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="control_bar.height",.fallback=4.0,.kind=THEME_SIZE},
    {.key="control_bar.icon_height",.fallback=20.0,.kind=THEME_SIZE},
    {.key="control_bar.input_width",.fallback=84.0,.kind=THEME_SIZE},
    {.key="control_bar.gap",.fallback=10.0,.kind=THEME_SIZE},
    {.key="control_bar.label_gap",.fallback=6.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="control_bar.interval",.fallback=32.0,.kind=THEME_SIZE},
    {.key="switch.height",.fallback=20.0,.kind=THEME_SIZE},
    {.key="switch.width",.fallback=44.0,.kind=THEME_SIZE},
    {.key="switch.icon_height",.fallback=20.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="switch.animation_time",.fallback=150.0,.kind=THEME_TIME},
    {.key="switch.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="checkbox.size",.related_key="switch.height",.fallback=16.0,.kind=THEME_SIZE},
    {.key="checkbox.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="checkbox.animation_time",.fallback=180.0,.kind=THEME_TIME},
    {.key="checkbox_text.gap",.fallback=8.0,.kind=THEME_SIZE},
    {.key="selector.item_width",.fallback=80.0,.kind=THEME_SIZE},
    {.key="selector.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="input.height",.related_key="item.height",.fallback=40.0,.kind=THEME_SIZE},
    {.key="file_input.gap",.fallback=6.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="button_icon.rrect",.fallback=5.0,.kind=THEME_RADIUS},
    {.key="sidebar.width",.fallback=192.0,.kind=THEME_SIZE},
    {.key="sidebar.animation_time",.fallback=180.0,.kind=THEME_TIME},
    {.key="message.max_width_offset",.fallback=0.9,.kind=THEME_SIZE},
    {.key="message.animation_time",.fallback=100.0,.kind=THEME_TIME},
    {.key="message.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="message.last_time",.fallback=1000.0,.kind=THEME_TIME},
    {.key="progress.animation_time",.fallback=1400.0,.kind=THEME_TIME},
    {.key="progress.height",.related_key="slider.width",.fallback=8.0,.kind=THEME_SIZE},
    {.key="progress.rrect",.related_key="slider.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {.key="controller_point.size",.fallback=32.0,.kind=THEME_SIZE},
    {.key="controller_point.speed",.fallback=600.0,.kind=THEME_SIZE},
    {.key="controller_point.scroll_speed",.fallback=10.0,.kind=THEME_SIZE},
    {.key="controller_point.animation_time",.fallback=150.0,.kind=THEME_TIME},
    {.key="confirm.default_width",.fallback=480.0,.kind=THEME_SIZE},
    {.key="confirm.default_height",.fallback=640.0,.kind=THEME_SIZE},
    {.key="confirm.min_width",.fallback=320.0,.kind=THEME_SIZE},
    {.key="confirm.min_height",.fallback=240.0,.kind=THEME_SIZE},
    {.key="message_box.width",.fallback=240.0,.kind=THEME_SIZE},
    {.key="message_box.max_width_offset",.fallback=0.85,.kind=THEME_SIZE},
    {.key="slider.width",.fallback=6.0,.kind=THEME_SIZE},
    {.key="slider.least_height",.related_key="button.height",.fallback=32.0,.kind=THEME_NONNEGATIVE_SIZE},
    {.key="slider.animation_time",.fallback=200.0,.kind=THEME_TIME},
    {.key="slider.vertical.animation_time",.fallback=0.0,.kind=THEME_TIME},
    {.key="slider.rrect",.related_key="button.rrect",.fallback=0.0,.kind=THEME_RADIUS},
    {0}
};

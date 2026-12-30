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

#ifndef SDLGUI_THEME_H
#define SDLGUI_THEME_H

#include <stdint.h>
#include <stddef.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "sdlgui_fwd.h"

/* 文本级别：用于 fonts、text_size 和当前切片的 text 数组。 */
typedef enum {
    TEXT_TITLE=0,
    TEXT_SUBTITLE,
    TEXT_CONTEXT,
    TEXT_DESCRIPTION
}theme_text_t;

/* 生命周期函数，供 sdlgui_init() / sdlgui_quit() 调用。
 * theme_init() 预热内置字体和占位图标。 */
int theme_init(void);
int theme_load_default_font(void);
void theme_quit(void);
void theme_window_clear(void);

/* 读取主题配置和切片；失败时保留当前主题。需在 theme_init() 之后调用。 */
void theme_set(const char *path,const char *file);
void theme_apply_preferences(const char *name,int cover);
/* 当前外部主题的主配置文件路径；使用内置主题时为 NULL。
 * 加载失败会保留原主题，路径随原主题保持不变。
 * 返回的指针借用主题状态，更换主题或 theme_quit() 后失效。 */
const char *theme_get_config_path(void);

/* 按切片名切换当前配色；成功返回 1，找不到返回 0。 */
int theme_select_slice(const char *name);
/* 根据 SDL_GetSystemTheme() 选择 dark/light；固定切片时不切换，未知或缺少对应切片时回退到默认切片。 */
int theme_select_system(void);

/* 按点分键名查询。颜色来自当前切片，尺寸（px）和时长（ms）来自主配置。
 * 受支持的旧版主题按兼容规则补全控件颜色和尺寸，当前版本缺失的键返回 0。 */
uint32_t theme_get_color(const char *key);
/* 读取可选的切片颜色，缺少键时使用控件原先的颜色。 */
uint32_t theme_color_or(const char *key,uint32_t fallback);
/* 读取切片中颜色数组的第 index 项，数组不足时沿用最后一项；
 * 找不到或格式错误时返回 fallback。 */
uint32_t theme_get_color_at(const char *key,size_t index,uint32_t fallback);
float theme_get_size(const char *key);
uint64_t theme_get_time(const char *key);
uint32_t theme_get_text_color(theme_text_t index);
/* 取得字体族名，名称在更换主题或退出前有效。 */
const char *theme_get_font(theme_text_t index);
float theme_get_text_size(theme_text_t index);

typedef enum {
    FONT_WEIGHT_THIN=100,
    FONT_WEIGHT_EXTRA_LIGHT=200,
    FONT_WEIGHT_LIGHT=300,
    FONT_WEIGHT_NORMAL=400,
    FONT_WEIGHT_MEDIUM=500,
    FONT_WEIGHT_SEMIBOLD=600,
    FONT_WEIGHT_BOLD=700,
    FONT_WEIGHT_EXTRA_BOLD=800,
    FONT_WEIGHT_BLACK=900
}font_weight_t;

typedef struct {
    const char *family; /* 借用，NULL 表示内嵌字体 */
    float ptsize;
    int weight; /* 0 表示沿用名称中的字重，默认 400 */
    TTF_FontStyleFlags style;
}font_desc_t;

/* 三个入口均支持 "字体族 : style = Bold Italic"，额外样式按位叠加。
 * 返回值归缓存所有，调用方不要关闭字体或修改样式。 */
TTF_Font *theme_obtain_font(const char *name,float ptsize);
TTF_Font *theme_obtain_font_ex(const char *name,float ptsize,TTF_FontStyleFlags style);
TTF_Font *theme_obtain_font_desc(const font_desc_t *desc);
/* 按 theme_obtain_font() 相同的名称和样式规则解析实际字体文件。
 * 成功返回 malloc 路径，index/matched 同 sdlgui_font_lookup()；找不到返回 NULL。 */
char *theme_find_font(const char *name,int *index,TTF_FontStyleFlags *matched);

/* 按图标文件和逻辑边长取图标。file 可以是绝对路径、相对路径或图标名：
 * 冒号开头的名称只在应用的配置和数据图标目录查找，用户目录优先。
 * 图标名相对主题的 icon_path 查找，无扩展名时优先 .svg 再试 .png。
 * 纹理按请求尺寸栅格化并缓存，找不到时回退到内嵌 lost。
 * 返回的 SDL_Texture 归缓存所有，调用方不要销毁。 */
SDL_Texture *theme_obtain_icon(const char *file,float size);


#endif

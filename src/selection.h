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

#ifndef SDLGUI_SELECTION_H
#define SDLGUI_SELECTION_H

#include <stdint.h>
#include <stddef.h>
#include "sdlgui_common.h"

struct layout_input_t;

struct SDL_FRect;

/* 选区控件的类型 ID。 */
enum {
    SELECTION_OVERLAY=0x1102
};
extern const layout_type_t selection_overlay_type[];

/* 只保存手势状态。字节位置由输入框或排版后的文本提供。 */
typedef struct {
    uint64_t click_time;
    float x,y;
    unsigned last_left:1;
    unsigned tracking:1;
    unsigned dragged:1;
}selection_t;

typedef enum {
    SELECTION_NONE,SELECTION_BEGIN,SELECTION_EXTEND,SELECTION_WORD,SELECTION_CLICK
}selection_action_t;

selection_action_t selection_mouse(selection_t *state,int inside);
void selection_word(const char *text,size_t pos,size_t *start,size_t *end);
int selection_copy(const char *text,size_t start,size_t end);
void selection_draw(const struct SDL_FRect *rect,uint32_t color);

/* 菜单缓存分类：窗口按此保存文本框、输入框和仅粘贴三种菜单。 */
typedef enum {
    SELECTION_MENU_TEXT,
    SELECTION_MENU_INPUT,
    SELECTION_MENU_PASTE,
    SELECTION_MENU_COUNT
}selection_menu_t;

/* 跨布局、输入框和普通文本复用的选区状态接口。 */
void selection_frame_begin(void);
void selection_frame_end(void);
void selection_quit(void);
/* 覆盖当前帧的文本光标（例如菜单盖在文本框上时恢复默认箭头）。 */
void selection_cursor_suppress(void);
int selection_key_event(const SDL_Event *event);
void selection_text_clear(draft_text_t *text);
int selection_view_measure(draft_text_t *text);
void selection_view_draw(draft_text_t *text,float offset);
void selection_text_draw(draft_text_t *text,SDL_FRect box);
/* 判断指针是否落在当前选区把手或高亮竖线上；安卓按下时也用它避让整页滚动。 */
int selection_handle_at(float x,float y);
/* 每帧在鼠标遍历前识别一次右键按下沿，供文本/输入框选区打开菜单。 */
void selection_mouse_frame_begin(void);
int selection_right_click_pending(void);
void selection_right_click_consume(void);
void selection_menu_open_text(draft_text_t *text,float x,float y);
void selection_menu_open_input(struct layout_input_t *input,float x,float y);
int selection_menu_contains_point(float x,float y);
void selection_context_target_removed(const void *target);

#endif

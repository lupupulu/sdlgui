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

#ifndef SDLGUI_INTERNAL_H
#define SDLGUI_INTERNAL_H

#include <SDL3/SDL.h>
#include "layout.h"

void selection_frame_begin(void);
void selection_frame_end(void);
void selection_quit(void);
/* 覆盖当前帧的文本光标（例如菜单盖在文本框上时恢复默认箭头）。 */
void selection_cursor_suppress(void);
/* 丢弃输入框的悬停光标缓存，让菜单关闭后的下一帧重新设置编辑光标。 */
void input_cursor_suppress(void);
int selection_key_event(const SDL_Event *event);
void selection_text_clear(draft_text_t *text);
void selection_text_draw(draft_text_t *text,SDL_FRect box);
/* 每帧在鼠标遍历前识别一次右键按下沿，供文本/输入框选区打开菜单。 */
void selection_mouse_frame_begin(void);
int selection_right_click_pending(void);
void selection_right_click_consume(void);
void selection_menu_open_text(draft_text_t *text,float x,float y);
struct layout_input_t;
void selection_menu_open_input(struct layout_input_t *input,float x,float y);
int selection_menu_contains_point(float x,float y);
void selection_context_target_removed(const void *target);

/* 核心与 layout/input 模块共享的内部状态，不属于公开 API。 */
extern SDL_Renderer *renderer;
int sdlgui_is_embedded(void);
void sdlgui_sync_render_geometry(void);
void sdlgui_consume_wheel(void);
void widget_messages_update(void);

void theme_apply_preferences(const char *name,int cover);

/* 读取可选的切片颜色，缺少键时使用控件原先的颜色。 */
unsigned theme_color_or(const char *key,unsigned fallback);

#endif

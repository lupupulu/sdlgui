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

#include <stdint.h>
#include "sdlgui.h"
#include "CDS/darray.h"

void layout_align(sublayout_t *l);
int layout_clip_begin(float x,float y,float w,float h,SDL_Rect *old,int *had_clip);
void layout_clip_end(const SDL_Rect *old,int had_clip);
float draft_snap_pixel(float value);
void draft_text_init(draft_text_t *d,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,char *context,float wl,float hl,uint32_t color);

void selection_frame_begin(void);
void selection_frame_end(void);
void selection_quit(void);
/* 覆盖当前帧的文本光标（例如菜单盖在文本框上时恢复默认箭头）。 */
void selection_cursor_suppress(void);
/* 丢弃输入框的悬停光标缓存，让菜单关闭后的下一帧重新设置编辑光标。 */
void input_cursor_suppress(void);
/* 组合控件自绘输入框背景时复用选区绘制和其他输入事件。 */
int input_widget_event(void *p,layout_event_t ev,...);
void input_widget_draw_selection(widget_input_t *widget);
int selection_key_event(const SDL_Event *event);
void selection_text_clear(draft_text_t *text);
SDL_Surface *draft_text_sharpen(SDL_Surface *surface);
int selection_view_measure(draft_text_t *text);
void selection_view_draw(draft_text_t *text,float offset);
void selection_text_draw(draft_text_t *text,SDL_FRect box);
/* 每帧在鼠标遍历前识别一次右键按下沿，供文本/输入框选区打开菜单。 */
void selection_mouse_frame_begin(void);
int selection_right_click_pending(void);
void selection_right_click_consume(void);
void selection_menu_open_text(draft_text_t *text,float x,float y);
void selection_menu_open_input(layout_input_t *input,float x,float y);
int selection_menu_contains_point(float x,float y);
void selection_context_target_removed(const void *target);

typedef enum {
    SELECTION_MENU_TEXT,
    SELECTION_MENU_INPUT,
    SELECTION_MENU_PASTE,
    SELECTION_MENU_COUNT
}selection_menu_t;

/* 核心与 layout/input 模块共享的内部状态，不属于公开 API。 */
struct layout_window_t {
    layout_t l;
    layout_window_t *next;
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Window *owned_window;
    SDL_Renderer *owned_renderer;
    int embedded,rendering,closing;
    float ui_scale;
    int ui_scale_locked,logical_width,logical_height;
    int wide_width;
    layout_window_mode_t window_mode;
    layout_t *scroll_gesture_target;
    float mouse_pos[2],mouse_wheel[2];
    int mouse_buttons[5];
    int touch_active,touch_moved;
    float touch_start_x,touch_start_y,touch_last_y;

    layout_input_t *focused_input,*input_hover;
    struct SDL_Cursor *input_text_cursor;
    int input_last_left;
    layout_input_t *selected_input; /* 借用，选区可在输入框失焦后保留。 */
    struct draft_selection *focus;
    struct SDL_Cursor *hand,*ibeam,*hover;
    int visible,previous_down;
    int right_previous,right_click,right_consumed;
    widget_menu_t *selection_menus[SELECTION_MENU_COUNT];
    widget_menu_t *context_menu; /* 借用当前菜单，切换目标时只挂接其中一个。 */
    draft_text_t *context_text;
    layout_input_t *context_input;
    size_t context_start,context_end;

    SDL_Texture *builtin_lost_texture;
    darray_t(struct icon_pair) icon_cache;
};

extern layout_window_t *sdlgui_current;
/* 在已清零的派生布局上初始化按钮，成功后接管判定框。 */
int layout_button_init(layout_button_t *button,button_callback_func callback,void *data,bbox_t *bbox);
int layout_button_event(void *p,layout_event_t ev,...);
int layout_default_event(void *p,layout_event_t ev,...);
void theme_window_clear(void);
void sdlgui_window_cursor(struct SDL_Cursor *cursor);
int sdlgui_is_embedded(void);
void sdlgui_sync_render_geometry(void);
void sdlgui_consume_wheel(void);
void widget_messages_update(void);
void draft_draw_rrect_part_fill(draft_rrect_part_t *part);

void theme_apply_preferences(const char *name,int cover);

/* 读取可选的切片颜色，缺少键时使用控件原先的颜色。 */
uint32_t theme_color_or(const char *key,uint32_t fallback);

#endif

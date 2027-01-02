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
#include "sdlgui.h"

/* 富文本片段按阅读顺序连接，字节位置对应整篇纯文本。 */
typedef struct selection_span_t{
    struct selection_span_t *next;
    struct TTF_Text *metrics;
    SDL_FRect rect;
    size_t start,end;
}selection_span_t;

void selection_spans_draw(draft_text_t *text,SDL_FRect box,selection_span_t *spans);

struct icon_pair;
const char *sdlgui_app_theme_key(void);
char *sdlgui_app_icon_path(const char *file,int index);

/* 各模块的类型 ID 名称，供公开的 layout_type_name() 汇总。 */
const char *layout_type_name_base(layout_type_t type);
const char *layout_type_name_layout(layout_type_t type);
const char *layout_type_name_widget(layout_type_t type);
const char *layout_type_name_input(layout_type_t type);
const char *layout_type_name_selection(layout_type_t type);

/* 仅内部源文件包含，不随 make install 安装。
 * 窗口的内部运行状态：公开的 layout_window_t 只保留窗口、根布局和模式，
 * 输入、选区、菜单、图标和子窗口等模块状态集中在这里。 */
typedef struct sdlgui_window_state_t {
    SDL_Window *owned_window;
    SDL_Renderer *owned_renderer;
    void (*drop_callback)(const SDL_Event *,void *);
    void *drop_data;
    int embedded,rendering,closing;
    int no_decoration,title_pressed;
    int title_font_pixels;
    char *title_text;
    SDL_Texture *title_texture;
    float ui_scale;
    int ui_scale_locked,logical_width,logical_height;
    int wide_width;
    layout_t *mouse_owner; /* 借用，拖动时独占本窗口的鼠标更新。 */
    int mouse_last_left,mouse_left_pressed;
    layout_t *scroll_gesture_target;
    float mouse_pos[2],mouse_wheel[2];
    int mouse_buttons[5];
    uint64_t pointer_activity; /* 鼠标/触摸操作计数（含公开状态设置），供输入形态切换判断。 */
    int touch_active,touch_moved;
    float touch_start_x,touch_start_y,touch_last_y;
    int selection_handle_drag; /* 正在拖动选区把手，安卓触摸滚动需要避让。 */
    int mouse_captured; /* 本帧选区把手已接管鼠标，其他根布局子节点不再处理。 */
    layout_t *selection_overlay; /* 挂在根布局上的选区把手控件，借用根布局所有。 */
    uint64_t draw_frame; /* 根布局当前绘制帧号，用来判断选区目标本帧是否真的绘制。 */

    layout_input_t *focused_input,*input_hover;
    SDL_Cursor *input_text_cursor;
    int input_last_left,input_left_pressed;
    layout_input_t *selected_input; /* 借用，选区可在输入框失焦后保留。 */
    struct draft_selection *focus;
    SDL_Cursor *hand,*ibeam,*hover;
    int visible,previous_down;
    int right_previous,right_click,right_consumed;
    widget_menu_t *selection_menus[SELECTION_MENU_COUNT];
    widget_menu_t *context_menu; /* 借用当前菜单，切换目标时只挂接其中一个。 */
    draft_text_t *context_text;
    layout_input_t *context_input;
    size_t context_start,context_end;

    SDL_Texture *builtin_lost_texture;
    struct {
        struct icon_pair *arr;
        size_t size,real;
    } icon_cache;
    layout_subwindow_t **subwindows; /* 窗口内已启用的子窗口，末尾是最后打开的一层。 */
    size_t subwindow_count,subwindow_capacity;
    int back_pressed; /* Android 返回键已按过一次，等待第二次确认退出。 */
    uint64_t back_press_time;
} sdlgui_window_state_t;

void sdlgui_titlebar_enable(layout_window_t *w,int enable);
int sdlgui_titlebar_height(layout_window_t *w);
int sdlgui_titlebar_event(layout_window_t *w,const SDL_Event *event);
void sdlgui_titlebar_draw(layout_window_t *w);

void layout_mouse_release(void);
int layout_attach_batch(layout_t *parent,layout_t **children,size_t count);

#endif

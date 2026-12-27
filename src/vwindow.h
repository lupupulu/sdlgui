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

#ifndef SDLGUI_VWINDOW_H
#define SDLGUI_VWINDOW_H

#include <stdint.h>
#include "sdlgui.h"
#include "layout.h"

struct vwindow_confirm_t;
struct vwindow_message_box_t;

/* 虚拟窗口：与底层窗口或子窗口同址的存储，便于直接交给 layout_* 接口。
 * 窄模式的内嵌子窗口和宽模式的独立窗口由同一个对象表示。内容根布局最底层会
 * 创建全尺寸背景并记录在 background；内容宽高都小于父布局时绘制背景边框，
 * force_border 非零时始终绘制边框。 */
typedef struct vwindow_t{
    union{
        layout_window_t window;
        layout_subwindow_t subwindow;
    };
    layout_rect_t *background;
    unsigned force_border:1;
}vwindow_t;

/* 分配 siz 字节（至少 sizeof(vwindow_t)）并从 parent 节点找到所属窗口：
 * 窄模式在宿主根布局挂接并打开一个内嵌 subwindow，内容使用 w/h、align_pos
 * 和 align_size；宽模式创建一个标题为 title、尺寸由 w/h 取整、标志为 flags
 * 的独立窗口（content 对齐参数被忽略），min_width/min_height>0 时设置窗口最小尺寸。
 * 创建后不切换当前窗口，使用
 * vwindow_set_current() 或 sdlgui_window_set_current(vwindow_window()) 后再构建内容。
 * 内容根布局最底层会创建一个全尺寸背景并记录在 background；内容宽高都小于
 * 父布局时绘制背景边框，force_border 非零时始终绘制边框。
 * 返回对象归布局或窗口系统所有：独立窗口关闭后在帧末失效，内嵌子窗口关闭后
 * 仍保留在父布局中，可再次打开或随父布局销毁。 */
vwindow_t *vwindow_create(size_t siz,void *parent,const char *title,SDL_WindowFlags flags,
    int min_width,int min_height,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,
    float w,float h,align_pos_t align_pos,align_size_t align_size);
int vwindow_is_embedded(const vwindow_t *vwindow);
layout_window_t *vwindow_window(vwindow_t *vwindow);
layout_t *vwindow_root(vwindow_t *vwindow);
int vwindow_set_current(vwindow_t *vwindow);
void vwindow_set_dismiss(vwindow_t *vwindow,layout_subwindow_dismiss_t dismiss);
/* force 非零时强制绘制背景边框，传 0 恢复按内容与父布局的尺寸判断。 */
void vwindow_set_force_border(vwindow_t *vwindow,int force);
/* 关闭内嵌子窗口或请求关闭独立窗口；独立窗口在帧末回收。 */
void vwindow_close(vwindow_t *vwindow);

typedef void(*vwindow_confirm_callback_func)(struct vwindow_confirm_t*,int);

/* 文本确认窗口：从 parent 节点找到所属窗口和根布局；窄模式挂接并打开从下向上
 * 滑入的内嵌子窗口，宽模式创建默认尺寸和 SDLGUI_DEFAULT_WINDOW_FLAG 的独立窗口
 * 并强制使用宽样式；默认和最小尺寸读取主题的 confirm.default_width、
 * default_height、min_width、min_height，缺失时使用内置默认值。checkbox 为
 * NULL 时不创建复选框，非 NULL（包括空串）时创建复选框，非空字符串作为复选框标签。
 * 取消或确认按钮触发后回调 callback(窗口,confirm)，confirm 为 1 表示确认、0 表示
 * 取消，随后自动关闭窗口；回调为 NULL 时只关闭。 */
typedef struct vwindow_confirm_t{
    vwindow_t l;
    widget_textbox_t *textbox;
    widget_button_t *confirm,*cancel;
    widget_checkbox_t *checkbox;
    draft_texture_t *checkbox_text;
    vwindow_confirm_callback_func callback;
    void *data;
}vwindow_confirm_t;

vwindow_confirm_t *vwindow_confirm_create(void *parent,const char *title,
    const char *text,const char *checkbox,const char *cancel_text,const char *confirm_text,
    vwindow_confirm_callback_func callback,void *data);

typedef void(*vwindow_message_box_callback_func)(struct vwindow_message_box_t*,int);

/* 基础消息框：类似 Windows 消息框，显示一条可换行、可选择的文本和取消/确认
 * 按钮，没有复选框。窄模式从下向上滑入，宽度取宿主根宽度的 message_box.max_width_offset
 * 倍；宽模式创建宽度为 message_box.width 的不可调整大小独立窗口并强制使用宽样式，
 * 高度按文本自适应。按钮触发后先关闭窗口，再回调 callback(窗口,confirm)，confirm 为
 * 1 表示确认、0 表示取消。 */
typedef struct vwindow_message_box_t{
    vwindow_t l;
    layout_label_t *message;
    widget_button_t *confirm,*cancel;
    vwindow_message_box_callback_func callback;
    void *data;
}vwindow_message_box_t;

vwindow_message_box_t *vwindow_message_box_create(void *parent,const char *title,
    const char *message,const char *cancel_text,const char *confirm_text,
    vwindow_message_box_callback_func callback,void *data);

#endif

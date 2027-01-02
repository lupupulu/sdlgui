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

#ifndef SDLGUI_LAYOUT_H
#define SDLGUI_LAYOUT_H

#include "sdlgui_common.h"

typedef enum {
    LAYOUT_WINDOW_AUTO=-1,
    LAYOUT_WINDOW_NARROW,
    LAYOUT_WINDOW_WIDE
}layout_window_mode_t;

/* 布局类型 ID；LAYOUT_INPUT 在 input.h。 */
enum {
    LAYOUT_DEFAULT=1,
    LAYOUT_WINDOW=2,
    LAYOUT_RECT=3,
    LAYOUT_LABEL=4,
    LAYOUT_BUTTON=5,
    LAYOUT_LIST=6,
    LAYOUT_VLIST=7,
    LAYOUT_TAB=8,
    LAYOUT_SUBWINDOW=10,
    LAYOUT_PROHIBITION=11
};

struct sdlgui_window_state_t;

/* 窗口上下文：根布局 l、SDL 窗口和渲染器。state 指向窗口的内部运行状态，
 * 由 sdlgui_internal.h 定义，调用方不要直接访问。 */
typedef struct layout_window_t{
    layout_t l; /* 根布局，必须是第一个成员 */
    struct layout_window_t *next; /* 窗口链表中的下一个窗口 */
    SDL_Window *window; /* 当前窗口；嵌入模式借用宿主窗口 */
    SDL_Renderer *renderer; /* 当前渲染器；嵌入模式借用宿主渲染器 */
    int owned_storage; /* 非 0 时窗口系统在关闭后释放此存储 */
    layout_window_mode_t window_mode; /* 当前生效的宽窄模式 */
    layout_window_mode_t forced_window_mode; /* AUTO 自动按宽度判断，否则强制宽/窄 */
    int gamepad_disabled; /* 非 0 时该窗口禁用手柄支持，手柄光标隐藏并释放模拟按键 */
    struct sdlgui_window_state_t *state; /* 内部运行状态，调用方不要访问 */
}layout_window_t;
extern const layout_type_t layout_window_type[];
extern const layout_type_t layout_type[];

/* 逻辑宽度达到分界值即为宽模式。设置在下一次根布局更新时生效。 */
#define LAYOUT_DEFAULT_WIDE_WIDTH 808
layout_window_mode_t layout_window_mode(void);
void layout_set_wide_width(int width);
int layout_default_event(void *p,layout_event_t ev,...);

/* 深度优先查找第一个同名布局，虚拟列表只访问已创建的项。 */
layout_t *layout_find(layout_t *root,const char *name);
void layout_dump(layout_t *root);
void *layout_create_typed(const layout_type_t *type,size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size);

/* parent==NULL 时创建不挂接的孤儿布局；使用前需要 layout_attach()。
 * update/mouse 只处理该布局自身；子布局的遍历由 layout_update_sons()/layout_mouse()
 * 统一递归完成。event 传 NULL 时仅执行默认布局更新。 */
void *layout_create(size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size);
void layout_delete(layout_t *l);

int layout_attach(layout_t *child,layout_t *parent);
void layout_detach(layout_t *child);
/* 设置接管输入的直接子节点，传 NULL 恢复原有遍历状态。 */
int layout_set_overlay(layout_t *parent,layout_t *child);

void layout_update_sons(sublayout_t *l);   /* 调用子布局的 update，并递归更新子布局的子树 */
void layout_update(void *l); /* 更新对齐并推进本布局的动画 */
/* 非零值启动或重启 LAYOUT_EV_ANIMATE 事件，0 停止。 */
void layout_set_animation(layout_t *layout,int enabled);
void layout_mouse(void *l);  /* 调用子布局的 mouse，并递归遍历子布局的子树 */


/* 透明点击拦截层，命中后独占鼠标直到所有按键松开。 */
typedef struct layout_prohibition_t{
    layout_t l;
}layout_prohibition_t;
extern const layout_type_t layout_prohibition_type[];
/* 在指定区域拦截点击，优先于父布局及其其他子布局。 */
layout_prohibition_t *layout_prohibition_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size);
/* 覆盖整个父布局并随其缩放，禁用或删除拦截层可恢复点击。 */
layout_prohibition_t *layout_prohibition_create_fill(void *parent);

typedef struct layout_rect_t{
    layout_t l;
    uint32_t color;
    uint32_t border_color; /* alpha 为 0 时不绘制边框 */
}layout_rect_t; // 测试用矩形布局
extern const layout_type_t layout_rect_type[];
void layout_rect_draw(void *l);
layout_rect_t *layout_rect_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,uint32_t color);

typedef struct layout_label_t{
    layout_t l;
    draft_text_t text;        /* 内部文字，随 label 释放；text.context 是复制的文字 */
    unsigned fade_end:1;     /* 单行显示，超宽时右端渐隐 */
}layout_label_t;
extern const layout_type_t layout_label_type[];

/* 在 label 内显示一段会按 w 换行、按 h 裁剪的文字。
 * text_align 使用位置对齐，未指定的轴从标签左侧或顶部开始。
 * context 会被复制；字体和颜色沿用 draft_create_text() 的语义。 */
void layout_label_draw(void *l);
layout_label_t *layout_label_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    align_pos_t text_align,TTF_Font *font,const char *context,uint32_t color);

typedef struct layout_button_t{
    layout_t l;
    unsigned sublayout_resizable:1;
    unsigned left_last_state:1; // 鼠标左键上次状态
    unsigned hover_last:1;      // 上一帧鼠标是否在判定框内
    unsigned pressed_inside:1;  // 本次按下是否落在判定框内
    unsigned need_bounce:2;     // 是否等到鼠标回弹再触发 0:否 1:无论回弹时在哪，回弹即触发 2:只有在子布局内回弹才触发

    button_status_t status;

    bbox_t **bboxes;
    size_t bboxes_size;

    button_callback_func callback;
    void *data;
}layout_button_t;
extern const layout_type_t layout_button_type[];

/* 可变参数是若干 bbox 指针，以 NULL 结尾；所有权交给按钮，layout_button_clear() 会释放。 */
layout_button_t *layout_button_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,button_callback_func callback,void *data,...);
/* 创建判定框覆盖整个按钮区域的矩形按钮，无需调用方管理 bbox。 */
layout_button_t *layout_button_create_rect(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    button_callback_func callback,void *data);

void layout_button_clear(void *l);
void layout_button_mouse(void *l);
/* 在已清零的派生布局上初始化按钮，成功后接管判定框。 */
int layout_button_init(layout_button_t *button,button_callback_func callback,void *data,bbox_t *bbox);
int layout_button_event(void *p,layout_event_t ev,...);



typedef struct layout_list_t{
    layout_t l;

    unsigned direction:1;       // 延伸方向 0:竖向 1:横向
    unsigned can_be_slided:1;   // 内容超出视口时可滚动，由 list 自动计算

    /* list 自己持有的子布局，不进入 layout_t.sons。
     * 布局与 darray_t(layout_t*) 一致，源文件中直接交给 da_* 管理。 */
    struct {
        layout_t **arr;
        size_t size;
        size_t real;
    } sons;

    size_t i;     // 渲染开始点指向的布局
    float start;  // 渲染开始点相对该布局的偏移量

    /* 内容前/后留白（逻辑像素）。滚动到 0 时第一个 item 从
     * list 前部 + front_offset 开始；滚到末尾时最后一个 item 在
     * list 后部 - back_offset 结束。用于给悬浮 selector 让位，
     * 同时让内容滚动时可以从它底下经过。 */
    float front_offset;
    float back_offset;
}layout_list_t;
extern const layout_type_t layout_list_type[];

/* create 时传入的子布局会从原 parent 摘下并交给 list 管理；
 * layout_list_clear() 负责释放它们。direction=0 竖向排列，非 0 横向排列。 */
layout_list_t *layout_list_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,int direction,...);

/* 向 list 追加一个已经创建的布局；成功后布局归 list 所有。 */
int layout_list_add(layout_list_t *l,layout_t *item);

void layout_list_draw(void *l);
void layout_list_update(void *l);
void layout_list_clear(void *l);
void layout_list_mouse(void *l);

/* 按逻辑像素滑动列表：off>0 向内容末尾（下/右）移动。
 * can_be_slided=0 时不生效；越界会夹到有效范围。 */
void layout_list_slide(layout_list_t *l,float off);
/* 读取/设置列表的绝对滚动偏移，供滑块控件同步。 */
float layout_list_get_slide(const layout_list_t *l);
/* 内容在滚动方向上的总长度；没有子布局时返回 0。 */
float layout_list_get_content_height(const layout_list_t *l);
void layout_list_set_slide(layout_list_t *l,float offset);


/* 虚拟列表项生成函数：index 是逻辑索引，data 是创建时传入的用户数据。
 * 返回的布局所有权交给虚拟列表；返回 NULL 表示该项生成失败。 */
typedef layout_t *(*layout_vlist_item_func)(size_t index,void *data);
/* 每个逻辑项在排列方向上的长度；返回值 <=0 时按 1 处理。 */
typedef float (*layout_vlist_extent_func)(size_t index,void *data);

/* list 的虚拟化变体：逻辑上有 count 项，但只按需调用 create_item()
 * 生成可见项，并最多保存 max_generated 个已生成项目。滚动离开视口的
 * 项目会保留在缓存中，超过上限时淘汰最远的缓存项。
 * 未设置 extent_func 时所有项目沿排列方向的长度与第一项一致（生成时读取
 * 第一项尺寸），第一项需带有非零的排列方向尺寸；设置 extent_func 后按索引
 * 计算每项长度。 */
typedef struct layout_vlist_t{
    layout_t l;

    unsigned direction:1;       // 延伸方向 0:竖向 1:横向
    unsigned can_be_slided:1;   // 内容超出视口时可滚动

    size_t count;               // 逻辑项目总数
    size_t max_generated;       // 最多同时保存的生成项目数
    size_t generated;           // 当前保存的生成项目数
    float item_extent;          // 没有 extent_func 时每项的固定长度
    float slide;                // 当前绝对滚动偏移
    float front_offset;
    float back_offset;

    layout_vlist_item_func create_item;
    layout_vlist_extent_func extent_func; /* 可选：按索引计算项目长度 */
    float *offsets;             /* extent_func 非空时 count+1 个前缀和 */
    void *data;

    /* 已生成项目缓存，slots[0..generated-1] 有效。 */
    struct {
        layout_t *item;
        size_t index;
    } *slots;
}layout_vlist_t;
extern const layout_type_t layout_vlist_type[];

/* count 为逻辑项目总数，max_generated 为最多保存的生成项目数。
 * count>0 时会在构造时调用一次 create_item(0,data) 以确定项目长度。
 * direction=0 竖向排列，非 0 横向排列。 */
layout_vlist_t *layout_vlist_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    int direction,size_t count,layout_vlist_item_func create_item,void *data,size_t max_generated);

void layout_vlist_draw(void *l);
void layout_vlist_update(void *l);
void layout_vlist_clear(void *l);
void layout_vlist_mouse(void *l);

/* 与 layout_list_* 相同的滚动接口。 */
void layout_vlist_slide(layout_vlist_t *l,float off);
float layout_vlist_get_slide(const layout_vlist_t *l);
float layout_vlist_get_content_height(const layout_vlist_t *l);
void layout_vlist_set_slide(layout_vlist_t *l,float offset);
/* 当前保存的生成项目数，始终不超过 max_generated。 */
size_t layout_vlist_get_generated(const layout_vlist_t *l);
/* 调整最多保存的生成项目数；缩小时会立即淘汰超出上限的缓存项。 */
void layout_vlist_set_max_generated(layout_vlist_t *l,size_t max_generated);
/* 设置按索引计算项目长度的回调；成功后后续总数和长度都按回调计算。
 * 传 NULL 恢复使用创建时确定的固定长度。 */
int layout_vlist_set_extent_func(layout_vlist_t *l,layout_vlist_extent_func func);
/* 清空全部已生成项目，替换逻辑项目总数并重置滚动位置。
 * 用于内容整体替换，随后由下一次更新重新生成可见项目。 */
int layout_vlist_reset(layout_vlist_t *l,size_t count);



/* 可上下滚动的页面容器：
 * - l 是可视区域（tab 页本身）；
 * - to_draw 是“整页内容”布局，宽度等于页面宽度，高度是整页高度；
 *   子布局挂在 to_draw 下，所以 align 是相对整页计算的，不受当前滚动位置影响；
 * - now 是当前滚动偏移，front_offset/back_offset 是内容前后留白。
 * 子布局的 y 会随 to_draw.y 一起移动，绘制和鼠标命中都被 l 的视口裁剪。 */
typedef struct layout_tab_t{
    layout_t l;

    layout_t to_draw;

    float now;
    float front_offset;
    float back_offset;

    unsigned auto_height:1;  // 1: 按子布局下边界自动计算整页高度
    unsigned can_be_slided:1;
}layout_tab_t;
extern const layout_type_t layout_tab_type[];

/* content_height>0 时固定整页高度；<=0 时按子布局自动计算（至少为视口高度）。
 * 变参是若干 layout_t*，以 NULL 结尾；子布局归 tab 所有。 */
layout_tab_t *layout_tab_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,double content_height,...);

/* 追加一个页面子布局；它的 align 相对整页（to_draw）计算。成功后归 tab 所有。 */
int layout_tab_add(layout_tab_t *tab,layout_t *item);

void layout_tab_draw(void *l);
void layout_tab_update(void *l);
void layout_tab_clear(void *l);
void layout_tab_mouse(void *l);

/* 按逻辑像素滚动：off>0 向内容末尾（下）移动。 */
void layout_tab_slide(layout_tab_t *tab,float off);
float layout_tab_get_slide(const layout_tab_t *tab);
/* 整页总长度（含 front/back 留白），可直接交给滑块。 */
float layout_tab_get_content_height(const layout_tab_t *tab);
void layout_tab_set_slide(layout_tab_t *tab,float offset);
/* height>0 固定整页高度；height<=0 恢复自动高度。 */
void layout_tab_set_content_height(layout_tab_t *tab,float height);


/* ---- 子窗口：覆盖父布局并可带动画进入/退出 ---- */

typedef enum {
    LAYOUT_SUBWINDOW_ENTER_FADE=0, /* 渐显 */
    LAYOUT_SUBWINDOW_ENTER_LEFT,   /* 从父布局左侧滑入 */
    LAYOUT_SUBWINDOW_ENTER_RIGHT,  /* 从父布局右侧滑入 */
    LAYOUT_SUBWINDOW_ENTER_TOP,    /* 从父布局上方滑入 */
    LAYOUT_SUBWINDOW_ENTER_BOTTOM  /* 从父布局下方滑入 */
}layout_subwindow_enter_t;

typedef enum {
    LAYOUT_SUBWINDOW_DISMISS_NONE=0,   /* 点击背景不退出 */
    LAYOUT_SUBWINDOW_DISMISS_ALWAYS=1, /* 点击背景立即禁用该子窗口 */
    LAYOUT_SUBWINDOW_DISMISS_LAST=2    /* 仅当该子窗口是最后一层时退出 */
}layout_subwindow_dismiss_t;

typedef struct layout_subwindow_t{
    layout_rect_t l;        /* 与父布局同大的背景层，负责动画和绘制 */
    layout_t *content;      /* 实际内容，可自定位置和大小，归子窗口所有 */
    bbox_t *bbox;           /* 与父布局同大的点击判定框 */

    layout_subwindow_enter_t enter;
    layout_subwindow_dismiss_t dismiss;
    float progress;
    float from;
    uint64_t duration;
    unsigned opening:1;
    unsigned delete_on_close:1;
    unsigned left_last_state:1;
    unsigned pressed_inside:1;
}layout_subwindow_t;
extern const layout_type_t layout_subwindow_type[];

/* 创建时隐藏，content 使用 w/h 及 align_pos/align_size 定位在子窗口背景内。
 * enter 决定进入/退出动画，dismiss 决定点击内容外背景时的行为，duration 是
 * 进入/退出动画时长（毫秒，0 为立即完成）。默认关闭后可复用，临时窗口可设置
 * delete_on_close。 */
layout_subwindow_t *layout_subwindow_create(void *parent,layout_subwindow_enter_t enter,
    layout_subwindow_dismiss_t dismiss,uint64_t duration,
    float w,float h,align_pos_t align_pos,align_size_t align_size);
/* 在调用方提供的对齐存储中初始化子窗口，用于 vwindow 等固定地址封装。
 * storage 至少容纳 layout_subwindow_t；不接管存储，失败时不释放它。 */
layout_subwindow_t *layout_subwindow_create_in(void *storage,size_t size,void *parent,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,uint64_t duration,
    float w,float h,align_pos_t align_pos,align_size_t align_size);
layout_t *layout_subwindow_get_content(layout_subwindow_t *subwindow);
void layout_subwindow_set_dismiss(layout_subwindow_t *subwindow,layout_subwindow_dismiss_t dismiss);
void layout_subwindow_enable(layout_subwindow_t *subwindow);
void layout_subwindow_disable(layout_subwindow_t *subwindow);
/* 处理返回操作：关闭当前窗口最后打开的子窗口并返回 1，没有子窗口时返回 0。 */
int layout_subwindow_back(void);





/* 触摸/拖动滚动：找到 (x,y) 下最内层可滚动容器（list 或 tab）并滚动 delta
 * 逻辑像素（正数滚向内容末尾）。找到并处理返回 1。 */
int layout_scroll_at(float x,float y,float delta);
/* 一次拖动锁定开始位置下的滚动容器，后续增量只滚动该容器；
 * 容器被删除时锁定会自动解除。 */
void layout_scroll_begin(float x,float y);
int layout_scroll_drag(float delta);
void layout_scroll_end(void);

/* 根布局：layout_root_update 读取窗口逻辑尺寸，更新整棵布局树。 */
void layout_root_resize(int w,int h);
void layout_root_mouse(void);
void layout_root_update(void);
void layout_root_draw(void);
layout_t *layout_root_get(void);
float layout_root_width(void);
float layout_root_height(void);
/* 释放根布局的所有子布局；sdlgui_quit() 调用。 */
void layout_quit(void);

#endif

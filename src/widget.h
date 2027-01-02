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

#ifndef SDLGUI_WIDGET_H
#define SDLGUI_WIDGET_H

#include <stdint.h>
#include "layout.h"
#include "theme.h"

struct widget_menu_t;

/* 控件类型 ID；输入框控件的 ID 在 input.h 定义。 */
enum {
    WIDGET_BUTTON=0x1000,
    WIDGET_SWITCH=0x1001,
    WIDGET_SELECTOR=0x1002,
    WIDGET_SELECTOR_LABEL=0x1003,
    WIDGET_TABS=0x1004,
    WIDGET_SIDEBAR=0x1005,
    WIDGET_PROGRESS=0x1006,
    WIDGET_SLIDER=0x1007,
    WIDGET_ITEM_ICON=0x1008,
    WIDGET_ITEM=0x1009,
    WIDGET_ITEM_LIST=0x100a,
    WIDGET_MENU_ITEM=0x100b,
    WIDGET_MENU=0x100c,
    WIDGET_MESSAGE=0x100d,
    WIDGET_CHECKBOX=0x100e,
    WIDGET_TEXTBOX=0x1011,
    WIDGET_TABLE=0x1012,
    WIDGET_CONTROLLER_POINT=0x1013,
    WIDGET_CHECKBOX_TEXT=0x1014,
    WIDGET_BUTTON_ICON=0x1015,
    WIDGET_CONTROL_BAR=0x1018
};

typedef struct widget_button_t{
    layout_button_t l;
    button_callback_func callback;
    void *data;                      /* 用户回调数据，由调用方持有 */

    draft_rrect_t *background;
    draft_texture_t *label;
    uint32_t origin_color;
    uint32_t target_color;
    uint32_t base_color;
    uint32_t hover_color;
    uint32_t press_color;
    uint64_t duration;
    int trigger_hold;
    int pending_status;

    /* 重建按钮文字 draft 需要的样式；由 create 函数填好 */
    TTF_Font *font;
    float text_width;
    float text_height;
    uint32_t text_color;
}widget_button_t;
extern const layout_type_t widget_button_type[];

/* 按钮的尺寸、圆角、字体、常态/悬停/按下颜色、文字颜色和动画时长
 * 全部由调用方传入，不读取主题。文字里的 \icon 仍通过图标注册表解析。
 * 需要主题样式时用 widget_button_create()。 */
widget_button_t *widget_button_create_raw(void *parent,float w,float h,float r,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,const char *text,
    uint32_t color,uint32_t hover_color,uint32_t press_color,uint32_t text_color,
    uint64_t animation_time,
    button_callback_func callback,void *data);
/* 读取主题高度/圆角/字体/配色和动画时长，然后调用 widget_button_create_raw()。 */
widget_button_t *widget_button_create(void *parent,float width,align_pos_t align_pos,align_size_t align_size,const char *text,
    button_callback_func callback,void *data);
/* 与 widget_button_create() 相同，但字体和文字颜色使用 TEXT_SUBTITLE。 */
widget_button_t *widget_button_create_subtitle(void *parent,float width,align_pos_t align_pos,align_size_t align_size,const char *text,
    button_callback_func callback,void *data);
/* 重建按钮文字（支持 \icon 标记），成功返回 1。 */
int widget_button_set_text(widget_button_t *button,const char *text);

/* 居中显示单个纹理的方形按钮。 */
typedef struct widget_button_icon_t{
    layout_button_t l;
    button_callback_func callback;
    void *data;
    draft_rrect_t *background;
    draft_texture_t *label;
    uint32_t origin_color;
    uint32_t target_color;
    uint32_t border_color;
}widget_button_icon_t;
extern const layout_type_t widget_button_icon_type[];

/* 成功时接管 icon 草稿，纹理所有权遵循 owns_texture。失败时仍由调用方管理。
 * width 为按钮边长，图标保留原尺寸。仅点击触发时调用 callback。 */
widget_button_icon_t *widget_button_icon_create(void *parent,float width,align_pos_t align_pos,align_size_t align_size,
    draft_texture_t *icon,button_callback_func callback,void *data);

/* 选择成功后在按钮所在窗口的布局更新中调用。l 为按钮，path 为 UTF-8 路径，
 * 仅在回调期间有效，需要保留时请复制。取消、失败或按钮已删除时不调用。 */
typedef void (*widget_button_file_callback_func)(void *l,char *path);
/* 使用主题 folder 图标，点击打开系统文件单选对话框。 */
widget_button_icon_t *widget_button_icon_file_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback);
/* 使用主题 folder 图标，点击打开系统文件夹单选对话框。 */
widget_button_icon_t *widget_button_icon_folder_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback);
/* 使用主题 save 图标，选择保存路径后调用回调，文件写入由调用方负责。 */
widget_button_icon_t *widget_button_icon_save_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback);

/* 开关状态回调：on 是切换后的状态，0=关，1=开 */
typedef void (*widget_switch_callback_func)(int on,void *data);

typedef struct widget_switch_t{
    layout_button_t l;
    draft_rrect_t *track;
    draft_texture_t *knob;
    float progress;
    float start_progress;
    unsigned on:1;
    unsigned controllable:1;   /* 0 时忽略鼠标点击，widget_switch_set() 仍可设置 */
    uint32_t off_color;
    uint32_t on_color;
    float corner_radius;
    uint64_t animation_time;
    widget_switch_callback_func callback;
    void *data;
}widget_switch_t;
extern const layout_type_t widget_switch_type[];

/* 不读取主题的开关：轨道宽高、圆角半径、旋钮高度、关/开轨道颜色、
 * 动画时长、旋钮纹理全部由调用方传入。r<0 表示取轨道高度的一半。
 * 旋钮纹理不由开关释放。 */
widget_switch_t *widget_switch_create_raw(void *parent,float w,float track_h,float knob_h,
    float r,align_pos_t align_pos,align_size_t align_size,uint32_t off_color,uint32_t on_color,
    uint64_t animation_time,SDL_Texture *knob_icon,
    widget_switch_callback_func callback,void *data);

/* 开关总长取 switch.width，高度取 button.height，旋钮高度取
 * switch.icon_height，颜色、动画与旋钮纹理也取主题值。 */
widget_switch_t *widget_switch_create(void *parent,align_pos_t align_pos,align_size_t align_size,widget_switch_callback_func callback,void *data);

/* 程序化设置状态；会启动旋钮动画，但不触发 callback。 */
void widget_switch_set(widget_switch_t *sw,int on);

struct widget_input_t;
/* 正向映射接收长度占比，逆向映射接收数值。 */
typedef double (*widget_control_bar_map_func)(double x,void *data);
/* 用户改变数值时调用。 */
typedef void (*widget_control_bar_callback_func)(double value,void *data);

/* 水平数值控制条，输入框按回车提交。 */
typedef struct widget_control_bar_t{
    layout_t l;
    struct widget_input_t *input;
    draft_texture_t *knob; /* 借用主题图标纹理 */
    float interval,track_height,gap;
    float label_gap; /* 控制条本体下缘到刻度文字的垂直间距 */
    float inset; /* 刻度中心到轨道区域边缘的距离 */
    TTF_Font *label_font; /* 借用主题说明文字字体 */
    draft_text_t *labels; /* 控件持有刻度文字和纹理 */
    int label_count;
    uint32_t track_color,fill_color;
    int n,snap,dragging,last_left;
    int precision; /* 输入框显示的小数位数，默认 2 */
    double ratio,value;
    widget_control_bar_map_func f,g;
    widget_control_bar_callback_func callback;
    void *data;
}widget_control_bar_t;
extern const layout_type_t widget_control_bar_type[];

/* n 为等距刻度数（含两端，1 仅起点），0 不显示刻度，负数按主题间距自动绘制。
 * 仅 n 为正数时允许吸附。
 * f 和 g 是互逆的连续单调映射，可同时传 NULL 表示恒等映射。
 * 初值为 f(0)，映射与回调共用借用的 data。 */
widget_control_bar_t *widget_control_bar_create(void *parent,float width,align_pos_t pos,align_size_t size,
    int n,int snap,widget_control_bar_map_func f,widget_control_bar_map_func g,
    widget_control_bar_callback_func callback,void *data);
/* 设置数值，按长度占比限幅并应用吸附，不触发回调。 */
void widget_control_bar_set(widget_control_bar_t *bar,double value);
/* 读取当前数值。 */
double widget_control_bar_get(const widget_control_bar_t *bar);
/* 切换强制对齐，立即更新当前值，不触发回调。 */
void widget_control_bar_set_snap(widget_control_bar_t *bar,int snap);
/* 设置显示小数位数（限制在 0 到 15），立即刷新输入框，保留实际数值且不触发回调。 */
void widget_control_bar_set_precision(widget_control_bar_t *bar,int precision);
/* 设置控制条本体与刻度文字之间的逻辑像素间距，负值按 0 处理，并更新控件高度。 */
void widget_control_bar_set_label_gap(widget_control_bar_t *bar,float gap);


typedef struct widget_checkbox_t{
    layout_button_t l;
    draft_rrect_t *box;
    draft_texture_t *outline;
    draft_texture_t *correct;
    draft_text_t *text;
    float progress;
    float start_progress;
    unsigned on:1;
    unsigned controllable:1;   /* 0 时忽略鼠标点击，widget_checkbox_set() 仍可设置 */
    uint32_t off_color;
    uint32_t on_color;
    uint32_t check_color;
    float size;
    float corner_radius;
    uint64_t animation_time;
    widget_switch_callback_func callback;
    void *data;
}widget_checkbox_t;
extern const layout_type_t widget_checkbox_type[];

widget_checkbox_t *widget_checkbox_create(void *parent,align_pos_t align_pos,align_size_t align_size,widget_switch_callback_func callback,void *data);
/* 程序设置不会触发点击回调。文字会复制，传 NULL 可清除。 */
void widget_checkbox_set(widget_checkbox_t *checkbox,int on);
int widget_checkbox_set_text(widget_checkbox_t *checkbox,const char *text);

/* 左侧复选框加右侧文本，整个区域都可点击切换复选框。
 * 复选框是内部子布局；text 支持 draft_create_icon_with_text() 的 \icon 标记，
 * 传 NULL 或空串时只显示复选框。回调只在点击切换时调用。 */
typedef struct widget_checkbox_text_t{
    layout_button_t l;
    widget_checkbox_t *checkbox;
    draft_texture_t *text;
    float gap;
    widget_switch_callback_func callback;
    void *data;
}widget_checkbox_text_t;
extern const layout_type_t widget_checkbox_text_type[];

widget_checkbox_text_t *widget_checkbox_text_create(void *parent,align_pos_t align_pos,align_size_t align_size,
    const char *text,widget_switch_callback_func callback,void *data);
/* 程序设置不会触发点击回调；文字会复制，传 NULL 可清除。 */
void widget_checkbox_text_set(widget_checkbox_text_t *widget,int on);
int widget_checkbox_text_set_text(widget_checkbox_text_t *widget,const char *text);


typedef void (*widget_selector_callback_func)(size_t now,size_t from,void *data);
typedef struct widget_selector_t{
    layout_list_t l;
    size_t now_button;
    unsigned vertical:1;      /* 纵向导航；默认仍为横向选择器 */
    unsigned controllable:1;   /* 0 时忽略鼠标点击 */
    widget_selector_callback_func callback;
    void *data;

    /* 内部状态 */
    size_t item_count;
    float item_width;
    float corner_radius;
    draft_rrect_t *track;
    draft_rrect_t *thumb;
    float from_x;
    float to_x;
    unsigned last_left:1;

    TTF_Font *font;
    float item_height;
    uint32_t text_color;
    uint32_t track_color;
    uint32_t selected_color;
    uint64_t animation_time;
    char **items;
}widget_selector_t;
extern const layout_type_t widget_selector_type[];
extern const layout_type_t widget_selector_label_type[];

/* 不读取主题的 selector：项目宽度/高度、圆角半径、字体、项目数组、
 * 轨道/选中/文字颜色、动画时长全部由调用方传入。r<0 表示取高度的一半。
 * items 可以为 NULL，表示 count 个空项目；数组中的 NULL 项同样按空文字处理。 */
widget_selector_t *widget_selector_create_raw(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    float height,float r,TTF_Font *font,const char *const *items,size_t count,
    uint32_t track_color,uint32_t selected_color,uint32_t text_color,
    uint64_t animation_time,
    widget_selector_callback_func callback,void *data);

/* 可变参数部分是若干项目文字，以 NULL 结尾；每项宽度不超过 item_width。
 * 文字支持 draft_create_icon_with_text() 的 \icon 标记。
 * 点击切换后 callback(now,from,data)。 */
widget_selector_t *widget_selector_create(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    widget_selector_callback_func callback,void *data,...);
/* 大号选择器：文字使用 TEXT_TITLE，高度取标题行高（至少 button.height）。 */
widget_selector_t *widget_selector_create_title(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    widget_selector_callback_func callback,void *data,...);

/* 竖向滑动选择器，每行一项。切换时长读取 slider.vertical.animation_time。 */
widget_selector_t *widget_slider_vertical_create(void *parent,align_pos_t align_pos,align_size_t align_size,
    float item_width,float item_height,TTF_Font *font,const char *const *items,size_t count,
    widget_selector_callback_func callback,void *data);

/* 设置/重设第 i 项文字（会重建该项文字纹理）和项目宽度。 */
void widget_selector_set_item(widget_selector_t *selector,size_t i,const char *text);
/* 直接选中第 index 项（不做动画，不触发 callback），用于重建页面后恢复状态。 */
void widget_selector_set_index(widget_selector_t *selector,size_t index);
void widget_selector_set_item_width(widget_selector_t *selector,float width);
/* 切换为纵向导航，保留回调、选中项和每项尺寸。 */
void widget_selector_set_vertical(widget_selector_t *selector,int vertical);

typedef void (*widget_size_func)(float *w,float *h);
typedef struct widget_tabs_t{
    layout_t l;
    widget_size_func get_size;

    widget_selector_t *selector;

    /* selector 原来的 callback/data；tabs 会覆盖成内部转发函数 */
    widget_selector_callback_func selector_callback;
    void *selector_data;

    layout_t **pages;
    size_t page_count;
    size_t now_page;

    unsigned selector_attached:1;
}widget_tabs_t;
extern const layout_type_t widget_tabs_type[];

/* get_size 在 update 时返回 tabs 的总宽高；NULL 或返回 0 时沿用布局尺寸。
 * selector 可为 NULL，由调用方通过 widget_tabs_select() 切换页面。
 * 传入 selector 时，只有 selector->l.l.parent == NULL 才把它挂到 tabs 下，
 * 否则保持它原来的父布局和位置。页面与 tabs 等大，selector 只是浮在页面
 * 上方（会被标记为 draw_last）；需要避免遮挡时由页面/列表自己预留偏移量。
 * tabs 会保存 selector 原来的 callback/data，并覆盖为内部转发函数：
 * 先切换页面，再调用原 callback。删除 tabs 时，外部 selector 的 callback 会恢复。
 * widget_set_tabs 把页面挂到 tabs 内，只有当前页 enable/active=1；
 * 页面布局由 tabs 接管，删除 tabs 时会一并删除。 */
widget_tabs_t *widget_tabs_create(void *parent,align_pos_t align_pos,align_size_t align_size,widget_size_func get_size,widget_selector_t *selector);

/* l 是 layout_t* 数组，n 是数组长度；传 NULL/0 可清空页面。 */
void widget_set_tabs(widget_tabs_t *tabs,void *l,size_t n);
/* 单独设置/替换第 index 页；l 为 NULL 时移除该页。 */
void widget_set_tab(widget_tabs_t *tabs,void *l,size_t index);
/* 程序化切换到第 index 页；有 selector 时同步其选中状态。 */
void widget_tabs_select(widget_tabs_t *tabs,size_t index);


typedef struct widget_sidebar_item_t{
    const char *text;
    const char *icon;   /* 图标名或文件；图标名相对主题 icon_path 解析，借用 */
    layout_t *layout; /* 成功后由侧栏接管；NULL 时沿用匹配页面或留空 */
}widget_sidebar_item_t;

typedef struct widget_sidebar_entry_t{
    char *icon;                 /* 图标名或文件，主题切换后按它重新取图 */
    draft_icon_text_t *draft;   /* 图标 + 文字，控件拥有 */
}widget_sidebar_entry_t;

typedef struct widget_sidebar_t{
    layout_t l;
    widget_tabs_t *tabs;  /* 侧栏拥有的页面容器 */
    uint8_t controls_alpha;  /* 控件区不透明度，范围 0 到 255 */
    layout_t *controls;  /* 可选的导航下方控件区，挂接到侧栏并由侧栏管理几何 */
    /* 内部绘制与交互状态 */
    widget_button_icon_t *toggle;
    draft_texture_t *alternate_icon;  /* 与按钮当前图标交换，侧栏持有另一个草稿 */
    draft_text_t *brand;
    widget_sidebar_entry_t *items;
    size_t count;
    float content_min_width;
    float preferred_width;
    float sidebar_width;
    float expand_progress;  /* 0 为紧凑栏，1 为展开栏，动画中保留中间值 */
    float expand_from_progress;
    uint64_t animation_time;
    size_t hover;
    size_t pressed;
    unsigned collapsible:1;  /* 默认允许收起和展开 */
    unsigned collapsed:1;
    unsigned compact:1;
    unsigned animating:1;
    unsigned owns_press:1;
}widget_sidebar_t;
extern const layout_type_t widget_sidebar_type[];

/* 创建左侧导航和右侧页面容器。控件首成员为 layout_t，归 parent 管理。
 * 控件会复制标题和导航项；content_min_width 为右侧内容区的最小宽度。
 * 展开宽度和导航配色读取主题的 [sidebar] 表，开合时长读取
 * sidebar.animation_time；宽度固定，不提供拖动调整。内容和侧栏展开后放不下时，
 * 侧栏展开会覆盖父布局并隐藏页面，收回后再恢复。 */
widget_sidebar_t *widget_sidebar_create(layout_t *parent,align_pos_t align_pos,align_size_t align_size,float content_min_width,
    const char *title,const widget_sidebar_item_t *items,size_t count);
/* tabs 归侧栏管理。可通过导航项的 layout 或 widget_set_tab() 设置页面。 */
widget_tabs_t *widget_sidebar_get_tabs(widget_sidebar_t *sidebar);
/* 动态修改接口成功返回 1，失败返回 0 并保留原状态。批量替换优先使用指定布局，其余按文字和图标
 * 匹配原页面，重复项按出现顺序匹配，剩余同位置项保留原页。NULL/0 清空并删除页面。 */
int widget_sidebar_set_items(widget_sidebar_t *sidebar,const widget_sidebar_item_t *items,size_t count);
/* 替换指定项，未指定 layout 时保留其页面。 */
int widget_sidebar_set_item(widget_sidebar_t *sidebar,size_t index,const widget_sidebar_item_t *item);
/* 追加一项，可同时指定页面。 */
int widget_sidebar_add_item(widget_sidebar_t *sidebar,const widget_sidebar_item_t *item);
/* 删除指定项和对应页面，后续页前移。删除当前页时优先选下一页，其次选上一页。 */
int widget_sidebar_remove_item(widget_sidebar_t *sidebar,size_t index);
/* 设置是否允许收起和展开，默认允许。禁用时隐藏按钮并锁定当前状态，
 * 窄窗口下自动收起以免遮挡页面。导航项仍可切换。 */
void widget_sidebar_set_collapsible(widget_sidebar_t *sidebar,int enabled);
/* 禁用收展时忽略调用。切换紧凑/展开状态；animate 非 0 时按 sidebar.animation_time 过渡，否则立即变化。 */
void widget_sidebar_set_collapsed(widget_sidebar_t *sidebar,int collapsed,int animate);
/* 在 sdlgui_handle_event() 之前调用，消费事件时返回 1。 */
int widget_sidebar_handle_event(widget_sidebar_t *sidebar,const SDL_Event *event);


/* 横向进度条，value 为 0 到 1 的完成比例，超出范围时截断。 */
typedef struct widget_progress_t{
    layout_t l;
    float value;
    float radius;
    uint32_t track_color;
    uint32_t fill_color;
    uint64_t animation_time;
    float phase;
    unsigned busy:1;
}widget_progress_t;
extern const layout_type_t widget_progress_type[];

widget_progress_t *widget_progress_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,float value);
widget_progress_t *widget_progress_create_raw(void *parent,float width,float height,
    align_pos_t align_pos,align_size_t align_size,float value,float radius,
    uint32_t track_color,uint32_t fill_color);
void widget_progress_set_value(widget_progress_t *progress,float value);
/* 可在安装开始时开启，仅进度达到 100% 后循环高亮，任务结束时关闭。 */
void widget_progress_set_busy(widget_progress_t *progress,int busy);
float widget_progress_get_value(const widget_progress_t *progress);

/* offset 是内容滚动偏移（逻辑像素），不是相对增量 */
typedef void (*widget_slider_callback_func)(float offset,void *data);
typedef struct widget_slider_t{
    layout_t l;
    draft_rrect_t *slider;

    uint64_t lasting_time; // 多少 ms 后开始逐渐消失，0 为始终保持绘制
    uint64_t slider_animation_time;

    float all_height;    // 内容总长度（竖向为高度，横向为宽度）
    float least_height;  // 滑块最小长度
    float offset;        // 当前滚动偏移

    unsigned direction:1; // 0=竖向 1=横向
    unsigned dragging:1;
    unsigned last_left:1;

    widget_slider_callback_func callback;
    void *data;
}widget_slider_t;
extern const layout_type_t widget_slider_type[];

/* all_height 是内容总长度，direction=0 竖向、1 横向；滑块长度取视口与内容的
 * 比例并限制在 least_height 以上。callback 收到绝对滚动偏移，
 * 可直接用于 layout_list_set_slide()。 */
widget_slider_t *widget_slider_create(void *parent,align_pos_t align_pos,align_size_t align_size,align_pos_t slider_pos,align_size_t slider_size,
    float all_height,int direction,widget_slider_callback_func callback,void *data);

/* 同步滑块位置（例如列表滚轮滚动后调用），不触发 callback。 */
void widget_slider_set(widget_slider_t *slider,float offset);
float widget_slider_get(const widget_slider_t *slider);

/* 只读多行文本框。复制传入的 UTF-8 字符串，选区偏移按原文的字节计。 */
typedef struct widget_textbox_t{
    layout_t l;
    draft_text_t text;
    draft_rrect_t *background;
    widget_slider_t *slider; /* 子布局，随父布局释放 */
}widget_textbox_t;
extern const layout_type_t widget_textbox_type[];

widget_textbox_t *widget_textbox_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,const char *text);
int widget_textbox_set_text(widget_textbox_t *box,const char *text);
const char *widget_textbox_text(const widget_textbox_t *box);
int widget_textbox_selection_range(const widget_textbox_t *box,size_t *start,size_t *end);


typedef struct widget_item_t{
    layout_t l;
    enum{
        WIDGET_ITEM_SWITCH,
        WIDGET_ITEM_WITH_BUTTON,
        WIDGET_ITEM_SELECTOR,
        WIDGET_ITEM_TAB,
        WIDGET_ITEM_BAR
    }type;
    char *text;              /* 主字符串，支持 \icon 与文字混排，由 item 释放 */
    char *description;       /* 描述字符串，仅显示普通文字，由 item 释放 */
    void *widget;            /* 右侧控件，作为 item 的子布局 */
    float widget_width;      /* 右侧控件宽度 */
    float widget_height;     /* 右侧控件高度 */
    float bar_width;         /* 控制条期望宽度，非正时根据行宽分配 */
    uint32_t background;     /* 行背景色，0 表示不绘制 */
    layout_button_t *button; /* TAB 覆盖整块区域的按钮，允许调用方修改 */

    /* 内部绘制状态 */
    draft_texture_t *text_draft;
    layout_label_t *description_label;
    float text_limit;
    button_callback_func callback; /* TAB 点击回调，只在触发时调用 */
    void *data;
}widget_item_t;
extern const layout_type_t widget_item_type[];
extern const layout_type_t widget_item_icon_type[];

/* 左侧文字 + 右侧控件的通用行布局。
 * text/description 会被复制到 item；text 支持 \icon 与文字混排，
 * description 仅显示普通文字并使用主题 text_size[3]/fonts[3]。
 * widget 会被挂到 item 下并记录其尺寸。宽度始终与 parent 一致，由父布局
 * （通常是列表）负责摆放位置；h<=0 时使用主题 item.height。
 * WIDGET_ITEM_BAR 接收已有的 widget_control_bar_t，保留其回调和数值。
 * type 为 WIDGET_ITEM_TAB 且 widget 为 NULL 时右侧自动使用 arrow 图标。 */
widget_item_t *widget_item_create_raw(void *parent,float h,
    const char *text,const char *description,int type,void *widget);

/* 右侧开关/按钮；按钮宽度取主题 switch_width。 */
widget_item_t *widget_item_switch_create(void *parent,const char *text,const char *description,
    widget_switch_callback_func callback,void *data);
widget_item_t *widget_item_with_button_create(void *parent,const char *text,const char *description,
    const char *button,button_callback_func callback,void *data);
/* 右侧控制条，width<=0 时使用可用宽度的三分之二。
 * 其余参数与 widget_control_bar_create 相同，创建后通过 item->widget 访问控制条。 */
widget_item_t *widget_item_bar_create(void *parent,const char *text,const char *description,
    float width,int n,int snap,widget_control_bar_map_func f,widget_control_bar_map_func g,
    widget_control_bar_callback_func callback,void *data);
/* 右侧 selector；每一项宽度取主题 selector_item_width。 */
widget_item_t *widget_item_selector_create(void *parent,const char *text,const char *description,
    widget_selector_callback_func callback,void *data,...);
/* 右侧显示 > 箭头的标签页入口；整个 item 都是判定框，
 * 点击触发时调用 callback(BUTTON_STATUS_TRIGGER,data)。 */
widget_item_t *widget_item_tab_create(void *parent,const char *text,const char *description,
    button_callback_func callback,void *data);

/* 行项列表：创建时调用 create_item(index,data) 生成全部行项并交给
 * 内部 layout_list_t 管理。行项背景按主题 item.background 数组下标交替，
 * 可用 widget_item_create_raw() 创建任意一种行项。 */
typedef widget_item_t *(*widget_item_list_item_func)(size_t index,void *data);

typedef struct widget_item_list_t{
    layout_t l;
    layout_list_t *list;       /* 内部列表 */
    size_t count;              /* 逻辑项目总数 */
    widget_item_list_item_func create_item;
    void *data;
}widget_item_list_t;
extern const layout_type_t widget_item_list_type[];

widget_item_list_t *widget_item_list_create(void *parent,float width,float height,
    align_pos_t align_pos,align_size_t align_size,
    size_t count,widget_item_list_item_func create_item,void *data);
layout_list_t *widget_item_list_get_list(widget_item_list_t *list);


typedef struct widget_message_t{
    layout_t l;
    draft_rrect_t *background;
    draft_text_t *message;
    uint8_t alpha;
    uint64_t fade_time;
    uint64_t last_time;
    unsigned started:1;
}widget_message_t;
extern const layout_type_t widget_message_type[];

/* 复制文字并挂接到根布局。返回的指针仅在消息到期前有效。 */
widget_message_t *widget_message_create(const char *text);
void widget_messages_update(void);


typedef button_callback_func widget_menu_callback_func;

typedef struct widget_menu_item_t{
    layout_button_t l;
    struct widget_menu_t *menu;
    char *text;
    draft_texture_t *label;
    draft_rrect_part_t *highlight;
    button_callback_func callback;
    void (*simple_callback)(void *data);
    void *data;
    float content_width;
    unsigned hover:1;
}widget_menu_item_t;
extern const layout_type_t widget_menu_item_type[];

typedef struct widget_menu_t{
    layout_t l;
    draft_rrect_t *background;
    layout_list_t *list;
    draft_texture_t *left_icon;
    draft_texture_t *right_icon;
    draft_texture_t *up_icon;
    draft_texture_t *down_icon;
    layout_button_t *left_button;
    layout_button_t *right_button;
    layout_button_t *up_button;
    layout_button_t *down_button;
    TTF_Font *font;
    float item_height;
    float padding;
    uint32_t background_color;
    uint32_t text_color;
    uint32_t highlight_color;
    uint32_t border_color;
    unsigned enabled:1;
    unsigned horizontal:1;
    unsigned horizontal_scroll:1;
    unsigned vertical_scroll:1;
    unsigned last_left:1;
    unsigned last_right:1;
    float anchor_x,anchor_y;
}widget_menu_t;
extern const layout_type_t widget_menu_type[];

/* 右键/操作菜单：创建时不挂接父布局，启用时挂到根布局并显示在指定
 * 位置（不传坐标时使用当前鼠标位置），停用时从根布局摘下。窄布局下
 * 菜单在指定点上方水平居中，项目横排；宽布局以指定点为左上角，项目纵排。项目文字支持 \\icon 图标标记。 */
widget_menu_t *widget_menu_create(void);
widget_menu_item_t *widget_menu_add_item(widget_menu_t *menu,const char *text,
    button_callback_func callback);
widget_menu_item_t *widget_menu_add_item_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data);
widget_menu_item_t *widget_menu_add_item_simple(widget_menu_t *menu,const char *text,
    void (*callback)(void *data));
widget_menu_item_t *widget_menu_add_item_simple_data(widget_menu_t *menu,const char *text,
    void (*callback)(void *data),void *data);
widget_menu_item_t *widget_menu_add(widget_menu_t *menu,const char *text,
    button_callback_func callback);
widget_menu_item_t *widget_menu_add_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data);
widget_menu_item_t *widget_menu_add_action(widget_menu_t *menu,const char *text,
    button_callback_func callback);
widget_menu_item_t *widget_menu_add_action_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data);
void widget_menu_enable(widget_menu_t *menu);
void widget_menu_enable_at(widget_menu_t *menu,float x,float y);
void widget_menu_disable(widget_menu_t *menu);
void widget_menu_show(widget_menu_t *menu,float x,float y);
void widget_menu_hide(widget_menu_t *menu);
void widget_menu_set_position(widget_menu_t *menu,float x,float y);
void widget_menu_clear(widget_menu_t *menu);
void widget_menu_destroy(widget_menu_t *menu);

#ifndef SDLGUI_NO_WIDGET_MENU_ENABLE_MACRO
#define WIDGET_MENU_ENABLE_PICK(_1,_2,_3,NAME,...) NAME
#define widget_menu_enable(...) \
    WIDGET_MENU_ENABLE_PICK(__VA_ARGS__,widget_menu_enable_at,widget_menu_enable_at,widget_menu_enable)(__VA_ARGS__)
#endif

#ifndef SDLGUI_NO_WIDGET_MENU_ADD_MACRO
#if defined(__GNUC__) || defined(__clang__) || \
    (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L)
#define WIDGET_MENU_ADD_CALL(menu,text,callback,data) \
    _Generic((callback), \
        void (*)(void *): widget_menu_add_item_simple_data( \
            (menu),(text),(void (*)(void *))(void *)(callback),(data)), \
        default: widget_menu_add_item_data( \
            (menu),(text),(button_callback_func)(void *)(callback),(data)))
#else
#define WIDGET_MENU_ADD_CALL(menu,text,callback,data) \
    widget_menu_add_item_data((menu),(text),(button_callback_func)(void *)(callback),(data))
#endif
#define WIDGET_MENU_ADD_PICK(_1,_2,_3,_4,NAME,...) NAME
#define WIDGET_MENU_ADD3(menu,text,callback) \
    WIDGET_MENU_ADD_CALL(menu,text,callback,NULL)
#define WIDGET_MENU_ADD4(menu,text,callback,data) \
    WIDGET_MENU_ADD_CALL(menu,text,callback,data)
#define widget_menu_add_item(...) \
    WIDGET_MENU_ADD_PICK(__VA_ARGS__,WIDGET_MENU_ADD4,WIDGET_MENU_ADD3)(__VA_ARGS__)
#define widget_menu_add(...) \
    WIDGET_MENU_ADD_PICK(__VA_ARGS__,WIDGET_MENU_ADD4,WIDGET_MENU_ADD3)(__VA_ARGS__)
#define widget_menu_add_action(...) \
    WIDGET_MENU_ADD_PICK(__VA_ARGS__,WIDGET_MENU_ADD4,WIDGET_MENU_ADD3)(__VA_ARGS__)
#endif

typedef struct widget_table_t{
    layout_t l;
    size_t rows,columns;
    float *row_weights,*column_weights; /* 表格持有，NULL 表示等分 */
    unsigned horizontal_header:1;
    unsigned vertical_header:1;
    unsigned editable_horizontal_header:1;
    unsigned editable_vertical_header:1;
    unsigned editable:1;
    unsigned allow_rows:1;
    unsigned allow_columns:1;
    unsigned alternate_rows:1;
    unsigned alternate_columns:1;
    TTF_Font *font; /* 借用 */
    draft_rrect_t *panel;
    float toolbar_height;
    uint64_t caret_blink_time;
    uint32_t background[2]; /* 行列同时异色时按棋盘格交替 */
    uint32_t header,text,border,accent;
    layout_t *grid;
    widget_button_t *buttons[4];
    int pending;
}widget_table_t;
extern const layout_type_t widget_table_type[];

/* 行列数量与下标均不含表头，下标从 0 开始。开关在创建时指定。
 * editable 控制数据区，两个表头各自控制编辑，交叉格始终只读。
 * 增删行列要求数据区可编辑。只读横表头锁定列，只读纵表头锁定行，无表头时不限制。
 * 程序可填充只读表格，读取的字符串借用至编辑、增删或销毁。
 * raw 可传入 rows 个行权重、columns 个列权重及按行排列的 rows*columns 个对齐值。
 * 数组仅在创建时读取，NULL 使用默认值。可增删方向忽略权重，非法项保留默认值。 */
widget_table_t *widget_table_create_raw(void *parent,float w,float h,align_pos_t pos,align_size_t size,
    size_t rows,size_t columns,int horizontal_header,int vertical_header,
    int editable,int allow_rows,int allow_columns,int alternate_rows,int alternate_columns,
    int editable_horizontal_header,int editable_vertical_header,
    const float *row_weights,const float *column_weights,const align_axis_t *cell_align,
    TTF_Font *font,float r,float toolbar_height,uint64_t caret_blink_time,
    const uint32_t background[2],uint32_t header,uint32_t text,uint32_t border,uint32_t accent);
/* 仅行数固定时按列交替，仅列数固定时按行交替，其他情况按棋盘格交替。 */
widget_table_t *widget_table_create(void *parent,float w,float h,align_pos_t pos,align_size_t size,
    size_t rows,size_t columns,int horizontal_header,int vertical_header,
    int editable,int allow_rows,int allow_columns,
    int editable_horizontal_header,int editable_vertical_header);

/* 仅固定行数或列数的方向可设置有限正权重。未设置的行列及表头权重为 1。 */
int widget_table_set_row_weight(widget_table_t *table,size_t row,float weight);
int widget_table_set_column_weight(widget_table_t *table,size_t column,float weight);
/* 数据格默认 ALIGN_START，也可指定 ALIGN_CENTER 或 ALIGN_END。越界读取返回 ALIGN_FREE。 */
int widget_table_set_cell_align(widget_table_t *table,size_t row,size_t column,align_axis_t align);
align_axis_t widget_table_get_cell_align(const widget_table_t *table,size_t row,size_t column);
int widget_table_set_cell(widget_table_t *table,size_t row,size_t column,const char *text);
const char *widget_table_get_cell(const widget_table_t *table,size_t row,size_t column);
int widget_table_set_horizontal_header(widget_table_t *table,size_t column,const char *text);
int widget_table_set_vertical_header(widget_table_t *table,size_t row,const char *text);
const char *widget_table_get_horizontal_header(const widget_table_t *table,size_t column);
const char *widget_table_get_vertical_header(const widget_table_t *table,size_t row);
/* 插入位置可为末尾，删除后允许空表。 */
int widget_table_insert_row(widget_table_t *table,size_t index);
int widget_table_remove_row(widget_table_t *table,size_t index);
int widget_table_insert_column(widget_table_t *table,size_t index);
int widget_table_remove_column(widget_table_t *table,size_t index);

/* 手柄光标。双层图标取主题的 controller_outer/controller_inner，默认主题为同心圆。
 * 外圈颜色、内圈颜色和确认高亮色取 controller_point.outer/inner/confirm，
 * 尺寸、移动速度、滚动速度和动画时长取
 * controller_point.size/speed/scroll_speed/animation_time。
 * 默认隐藏，只有所属窗口拥有输入焦点且出现新的手柄操作时才显示；左摇杆移动
 * 圆心，右摇杆上下左右映射为鼠标滚轮，确认键（Xbox A / PS Cross）高亮外圈、
 * 收缩内圈，并在圆心位置模拟鼠标左键；Xbox X / PS 方块键模拟鼠标右键。
 * 窗口失焦、出现鼠标/触摸操作或所有手柄连接断开时隐藏并释放模拟按键。控件不
 * 接收鼠标事件，建议挂到根布局并置于顶层；初始位置由 align_pos/align_size
 * 决定，之后由摇杆或 set_position() 控制。parent 为 NULL 时挂到当前根布局。 */
typedef struct widget_controller_point_t{
    layout_t l;
    draft_texture_t *outer;
    draft_texture_t *inner;
    layout_window_t *window;   /* 所属窗口，用于焦点判断和坐标换算 */
    float progress;            /* 确认动画进度：0=未确认，1=已确认 */
    float start_progress;
    float point_x,point_y;     /* 光标圆心，窗口逻辑坐标 */
    float speed;               /* 左摇杆满偏时每秒移动的逻辑像素 */
    float scroll_speed;        /* 右摇杆满偏时每秒滚动的滚轮单位 */
    uint32_t outer_color;
    uint32_t inner_color;
    uint32_t confirm_color;
    uint64_t animation_time;
    uint64_t last_tick;
    uint64_t pointer_activity; /* 上次观察到的窗口鼠标/触摸活动计数 */
    uint32_t gamepad_buttons;  /* 上一帧所有手柄的按钮掩码，用于判断新的按键操作 */
    uint32_t gamepad_axes;     /* 上一帧所有手柄处于活动状态的轴掩码 */
    unsigned shown:1;          /* 当前是否因手柄操作而显示 */
    unsigned confirm:1;        /* 确认键当前状态 */
    unsigned mouse_press:1;    /* 是否由本控件按住了虚拟左键 */
    unsigned west_button:1;    /* X 键当前状态，用于判断新的按下/释放 */
    unsigned mouse_right_press:1; /* 是否由本控件按住了虚拟右键 */
    unsigned positioned:1;     /* 是否已经由初始对齐确定圆心 */
    unsigned controllable:1;   /* 0 时忽略手柄输入并隐藏 */
}widget_controller_point_t;
extern const layout_type_t widget_controller_point_type[];

widget_controller_point_t *widget_controller_point_create(void *parent,align_pos_t align_pos,align_size_t align_size);
/* 设置或读取光标圆心（窗口逻辑坐标）。 */
void widget_controller_point_set_position(widget_controller_point_t *point,float x,float y);
void widget_controller_point_get_position(const widget_controller_point_t *point,float *x,float *y);

#endif

/* SPDX-License-Identifier: LGPL-3.0-or-later */
#ifndef SDLGUI_WIDGET_HTML_H
#define SDLGUI_WIDGET_HTML_H

#include "layout.h"

enum { WIDGET_HTML=0x1017 };
extern const layout_type_t widget_html_type[];

struct html_run_t;
struct html_piece_t;
struct selection_span_t;

typedef struct widget_html_t{
    layout_t l;
    const char *title; /* 控件持有的文档标题，未指定时为 NULL，不自动修改宿主窗口 */
    struct html_font_t *fonts;
    float content_height;
    float offset;
    void (*on_link)(const char *href,void *data); /* 地址由控件持有，默认不打开链接 */
    void *data;
    struct html_run_t *runs;
    struct html_piece_t *pieces;
    float cached_width;
    const char *pressed_link;
    int pressed;
    float press_x,press_y;
    draft_text_t text; /* 跨片段选择的纯文本，保留段落和代码缩进 */
    struct selection_span_t *spans;
}widget_html_t;

/* 完整文档只显示 body，片段直接排版。支持本地图片和基础内联 SVG，
 * width、height 使用正整数像素。仅传入可信文档。 */
widget_html_t *widget_html_create(void *parent,float w,float h,align_pos_t pos,align_size_t size,const char *html);

/* tree 必须是 CDS 的 const html_t *。该类型为匿名结构，无法前向声明。
 * 仅读取构造期间的数据，返回后即可 html_unload。图片同样只支持可信本地路径。 */
widget_html_t *widget_html_create_from_tree(void *parent,float w,float h,align_pos_t pos,align_size_t size,const void *tree);

#endif

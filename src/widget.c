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
#include <stdio.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "widget.h"
#include "widget_html.h"
#include "sdlgui.h"
#include "sdlgui_app.h"
#include "input.h"
#include "sdlgui_internal.h"
#include "CDS/darray.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>

#undef widget_menu_enable
#undef widget_menu_add_item
#undef widget_menu_add
#undef widget_menu_add_action

#define WIDGET_MAX(a,b) ((a)>(b)?(a):(b))

/* 图标+文字控件里，图标高度相对控件高度的比例 */
#define WIDGET_ICON_TEXT_SCALE 0.6f

#define WIDGET_PROGRESS_ARC_SEGMENTS 8
#define WIDGET_PROGRESS_POLYGON_MAX 64

#define WIDGET_MENU_ITEM_PADDING 8.0f

const char *layout_type_name_widget(layout_type_t type){
    switch(type){
    case WIDGET_HTML: return "widget_html";
    case WIDGET_BUTTON_ICON: return "widget_button_icon";
    case WIDGET_BUTTON: return "widget_button";
    case WIDGET_CONTROL_BAR: return "widget_control_bar";
    case WIDGET_SWITCH: return "widget_switch";
    case WIDGET_SELECTOR: return "widget_selector";
    case WIDGET_SELECTOR_LABEL: return "widget_selector_label";
    case WIDGET_TABS: return "widget_tabs";
    case WIDGET_SIDEBAR: return "widget_sidebar";
    case WIDGET_PROGRESS: return "widget_progress";
    case WIDGET_SLIDER: return "widget_slider";
    case WIDGET_ITEM_ICON: return "widget_item_icon";
    case WIDGET_ITEM: return "widget_item";
    case WIDGET_ITEM_LIST: return "widget_item_list";
    case WIDGET_MENU_ITEM: return "widget_menu_item";
    case WIDGET_MENU: return "widget_menu";
    case WIDGET_MESSAGE: return "widget_message";
    case WIDGET_CHECKBOX: return "widget_checkbox";
    case WIDGET_TEXTBOX: return "widget_textbox";
    case WIDGET_TABLE: return "widget_table";
    case WIDGET_CONTROLLER_POINT: return "widget_controller_point";
    case WIDGET_CHECKBOX_TEXT: return "widget_checkbox_text";
    default: return NULL;
    }
}

static uint32_t widget_color_interpolate(uint32_t target,uint32_t origin,float t){
    uint32_t tr=(target>>24)&0xFF, tg=(target>>16)&0xFF, tb=(target>>8)&0xFF, ta=target&0xFF;
    uint32_t or=(origin>>24)&0xFF, og=(origin>>16)&0xFF, ob=(origin>>8)&0xFF, oa=origin&0xFF;

    uint32_t r=(uint32_t)((float)or+((float)tr-(float)or)*t+0.5f);
    uint32_t g=(uint32_t)((float)og+((float)tg-(float)og)*t+0.5f);
    uint32_t b=(uint32_t)((float)ob+((float)tb-(float)ob)*t+0.5f);
    uint32_t a=(uint32_t)((float)oa+((float)ta-(float)oa)*t+0.5f);
    return (r<<24)|(g<<16)|(b<<8)|a;
}

static uint32_t widget_color_gradient(uint32_t target,uint32_t origin,uint64_t timer,uint64_t whole){
    if(whole==0||timer>=whole){
        return target;
    }
    return widget_color_interpolate(target,origin,(float)timer/(float)whole);
}

static uint32_t widget_button_status_color(const widget_button_t *data,int status){
    if(status==BUTTON_STATUS_HOVER){
        return data->hover_color;
    }
    if(status==BUTTON_STATUS_TRIGGER){
        return data->press_color;
    }
    return data->base_color;
}

static int widget_selector_label_event(void *p,layout_event_t ev,...);

static void widget_button_draw(void *p){
    widget_button_t *button=p;
    draft_draw_rrect(button->background);
    if(button->label!=NULL){
        draft_draw_texture(button->label);
    }
}

static void widget_button_clear_visuals(void *p){
    widget_button_t *button=p;
    free(button->background);
    if(button->label!=NULL){
        draft_texture_clear(button->label);
        free(button->label);
    }
}

static void widget_button_animation(void *p,uint64_t elapsed){
    widget_button_t *button=p;
    button->background->color=widget_color_gradient(button->target_color,button->origin_color,elapsed,button->duration);
    if(elapsed<button->duration){
        return;
    }
    layout_set_animation(layout_base(button),0);
    if(button->trigger_hold){
        button->trigger_hold=0;
        if(button->pending_status!=BUTTON_STATUS_TRIGGER){
            button->origin_color=button->background->color;
            button->target_color=widget_button_status_color(button,button->pending_status);
            layout_set_animation(layout_base(button),1);
        }
    }
}

static void widget_button_callback(int status,void *data){
    widget_button_t *widget=data;
    /* 触发色展示期间，鼠标移入/移出只记录待处理状态，不立刻覆盖确认色。 */
    if(status!=BUTTON_STATUS_TRIGGER&&widget->trigger_hold){
        widget->pending_status=status;
        return;
    }

    widget->origin_color=widget->background->color;
    widget->target_color=widget_button_status_color(widget,status);
    if(status==BUTTON_STATUS_TRIGGER){
        widget->trigger_hold=1;
        widget->pending_status=BUTTON_STATUS_TRIGGER;
    }

    layout_set_animation(layout_base(widget),1);

    if(status==BUTTON_STATUS_TRIGGER&&widget->callback!=NULL){
        widget->callback(status,widget->data);
    }
}

static int widget_button_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_button_draw(p);return 0;
    case LAYOUT_EV_CLEAR: widget_button_clear_visuals(p);break;
    case LAYOUT_EV_ANIMATE:
        widget_button_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: break;
    }
    return layout_button_event(p,ev);
}

static void widget_button_icon_status(int status,void *data){
    widget_button_icon_t *button=data;
    button->background->color=status==BUTTON_STATUS_OUT?button->origin_color:button->target_color;
    if(status==BUTTON_STATUS_TRIGGER&&button->callback!=NULL){
        button->callback(status,button->data);
    }
}

static int widget_button_icon_event(void *p,layout_event_t ev,...){
    widget_button_icon_t *button=p;
    if(ev==LAYOUT_EV_DRAW){
        draft_draw_rrect(button->background);
        draft_draw_texture(button->label);
        return 0;
    }
    if(ev==LAYOUT_EV_CLEAR){
        free(button->background);
        draft_texture_clear(button->label);
        free(button->label);
    }
    return layout_button_event(p,ev);
}

const layout_type_t widget_button_icon_type[]={WIDGET_BUTTON_ICON,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

widget_button_icon_t *widget_button_icon_create(void *parent,float width,align_pos_t align_pos,align_size_t align_size,
    draft_texture_t *icon,button_callback_func callback,void *data){
    if(width<=0.0f||icon==NULL||icon->tex==NULL){
        return NULL;
    }
    widget_button_icon_t *button=layout_create_typed(
        widget_button_icon_type,sizeof(*button),parent,width,width,
        widget_button_icon_event,align_pos,align_size
    );
    if(button==NULL){
        return NULL;
    }
    float r=theme_get_size("button_icon.rrect");
    button->origin_color=theme_get_color("button_icon.normal");
    button->target_color=theme_color_or("button_icon.highlight",theme_get_color("button.highlight"));
    button->border_color=theme_get_color("button_icon.border");
    button->background=draft_create_rrect(
        ALIGN_POS_CENTER,ALIGN_SIZE_FILL,width,width,r,button->origin_color,button->border_color
    );
    bbox_rrect_t *box=bbox_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,width,width,r);
    if(button->background==NULL||!layout_button_init(&button->l,widget_button_icon_status,button,(bbox_t *)box)){
        free(box);
        layout_detach(layout_base(button));
        layout_delete(layout_base(button));
        return NULL;
    }
    button->callback=callback;
    button->data=data;
    button->l.need_bounce=2;
    button->background->parent=(sublayout_t *)button;
    button->label=icon;
    icon->parent=(sublayout_t *)button;
    icon->align_pos=ALIGN_POS_CENTER;
    icon->align_size=ALIGN_SIZE_FIXED;
    return button;
}

/* 系统对话框可能在其他线程返回，甚至晚于窗口销毁。
 * 控件和已打开的对话框各持有一个引用，只有布局线程访问按钮。 */
typedef struct widget_button_picker_t{
    SDL_AtomicInt refs;
    SDL_AtomicInt ready;
    widget_button_file_callback_func callback;
    char *path;
    enum picker_mode{PICK_FILE,PICK_FOLDER,PICK_SAVE} mode;
    int pending;
}widget_button_picker_t;

static void widget_button_picker_release(widget_button_picker_t *picker){
    if(SDL_AtomicDecRef(&picker->refs)){
        SDL_free(picker->path);
        free(picker);
    }
}

static void SDLCALL widget_button_picker_result(void *data,const char *const *files,int filter){
    (void)filter;
    widget_button_picker_t *picker=data;
    if(files==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("File dialog failed: %s"),SDL_GetError());
    }else if(files[0]!=NULL){
        picker->path=SDL_strdup(files[0]);
    }
    SDL_SetAtomicInt(&picker->ready,1);
    widget_button_picker_release(picker);
}

static void widget_button_picker_open(int status,void *data){
    widget_button_picker_t *picker=data;
    if(status!=BUTTON_STATUS_TRIGGER||picker->pending){
        return;
    }
    picker->pending=1;
    SDL_AtomicIncRef(&picker->refs);
    if(picker->mode==PICK_SAVE){
        SDL_ShowSaveFileDialog(widget_button_picker_result,picker,sdlgui_get_window(),NULL,0,NULL);
    }else if(picker->mode==PICK_FOLDER){
        SDL_ShowOpenFolderDialog(widget_button_picker_result,picker,sdlgui_get_window(),NULL,false);
    }else{
        SDL_ShowOpenFileDialog(widget_button_picker_result,picker,sdlgui_get_window(),NULL,0,NULL,false);
    }
}

static int widget_button_picker_event(void *p,layout_event_t ev,...){
    widget_button_icon_t *button=p;
    widget_button_picker_t *picker=button->data;
    if(ev==LAYOUT_EV_CLEAR){
        widget_button_picker_release(picker);
    }
    int result=widget_button_icon_event(p,ev);
    if(ev==LAYOUT_EV_UPDATE&&picker->pending&&SDL_GetAtomicInt(&picker->ready)){
        char *path=picker->path;
        picker->path=NULL;
        picker->pending=0;
        SDL_SetAtomicInt(&picker->ready,0);
        if(path!=NULL){
            if(!button->l.l.delete_pending&&picker->callback!=NULL){
                picker->callback(button,path);
            }
            SDL_free(path);
        }
    }
    return result;
}

static widget_button_icon_t *widget_button_picker_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback,enum picker_mode mode){
    if(width<=0.0f){
        return NULL;
    }
    widget_button_picker_t *picker=calloc(1,sizeof(*picker));
    if(picker==NULL){
        return NULL;
    }
    SDL_SetAtomicInt(&picker->refs,1);
    picker->mode=mode;
    picker->callback=callback;
    float size=width*WIDGET_ICON_TEXT_SCALE;
    draft_texture_t *icon=draft_create_texture(
        ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,theme_obtain_icon(mode==PICK_SAVE?"save":"folder",size),size,size
    );
    widget_button_icon_t *button=widget_button_icon_create(
        parent,width,align_pos,align_size,icon,widget_button_picker_open,picker
    );
    if(button==NULL){
        free(icon);
        widget_button_picker_release(picker);
        return NULL;
    }
    layout_base(button)->event=widget_button_picker_event;
    return button;
}

widget_button_icon_t *widget_button_icon_file_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback){
    return widget_button_picker_create(parent,width,align_pos,align_size,callback,PICK_FILE);
}

widget_button_icon_t *widget_button_icon_folder_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback){
    return widget_button_picker_create(parent,width,align_pos,align_size,callback,PICK_FOLDER);
}

widget_button_icon_t *widget_button_icon_save_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,widget_button_file_callback_func callback){
    return widget_button_picker_create(parent,width,align_pos,align_size,callback,PICK_SAVE);
}

const layout_type_t widget_button_type[]={WIDGET_BUTTON,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

static widget_button_t *widget_button_create_internal(void *parent,float w,float h,float r,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,const char *text,
    uint32_t color,uint32_t hover_color,uint32_t press_color,uint32_t border_color,uint32_t text_color,
    uint64_t animation_time,
    button_callback_func callback,void *data){
    if(w<=0.0f||h<=0.0f||font==NULL){
        return NULL;
    }

    widget_button_t *widget=layout_create_typed(widget_button_type,
        sizeof(*widget),
        parent,
        w,
        h,
        widget_button_event,
        align_pos,align_size
    );
    if(widget==NULL){
        return NULL;
    }

    widget->callback=callback;
    widget->data=data;
    widget->font=font;
    widget->text_width=w;
    widget->text_height=h*WIDGET_ICON_TEXT_SCALE;
    widget->text_color=text_color;


    const char *context=text!=NULL?text:"";
    widget->background=draft_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,h,r,color,border_color);
    if(widget->background==NULL||!widget_button_set_text(widget,context)){
        layout_detach(layout_base(widget));
        layout_delete(layout_base(widget));
        return NULL;
    }
    widget->background->parent=(sublayout_t *)widget;
    widget->origin_color=color;
    widget->target_color=color;
    widget->base_color=color;
    widget->hover_color=hover_color;
    widget->press_color=press_color;
    widget->duration=animation_time;
    widget->pending_status=BUTTON_STATUS_OUT;

    bbox_rrect_t *bbox=bbox_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,h,r);
    if(!layout_button_init(&widget->l,widget_button_callback,widget,(bbox_t *)bbox)){
        free(bbox);
        layout_detach(layout_base(widget));
        layout_delete(layout_base(widget));
        return NULL;
    }
    return widget;
}

widget_button_t *widget_button_create_raw(void *parent,float w,float h,float r,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,const char *text,
    uint32_t color,uint32_t hover_color,uint32_t press_color,uint32_t text_color,
    uint64_t animation_time,
    button_callback_func callback,void *data){
    return widget_button_create_internal(parent,w,h,r,align_pos,align_size,font,text,
        color,hover_color,press_color,0,text_color,animation_time,callback,data);
}

int widget_button_set_text(widget_button_t *button,const char *text){
    if(button==NULL||button->font==NULL){
        return 0;
    }

    draft_texture_t *draft=NULL;
    if(text!=NULL&&text[0]!='\0'){
        draft=draft_create_icon_with_text(
            ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,
            button->font,(char *)text,button->text_width,button->text_height,button->text_color
        );
        if(draft==NULL){
            return 0;
        }
        draft->parent=(sublayout_t *)button;
    }
    if(button->label!=NULL){
        draft_texture_clear(button->label);
        free(button->label);
    }
    button->label=draft;
    return 1;
}

widget_button_t *widget_button_create(void *parent,float width,align_pos_t align_pos,align_size_t align_size,const char *text,
    button_callback_func callback,void *data){
    float height=theme_get_size("button.height");
    if(width<=0.0f||height<=0.0f){
        return NULL;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        return NULL;
    }

    return widget_button_create_internal(
        parent,
        width,
        height,
        theme_get_size("button.rrect"),
        align_pos,align_size,
        font,
        text,
        theme_get_color("button.normal"),
        theme_get_color("button.highlight"),
        theme_get_color("button.confirm"),
        theme_get_color("button.border"),
        theme_get_text_color(TEXT_CONTEXT),
        theme_get_time("button.animation_time"),
        callback,
        data
    );
}

widget_button_t *widget_button_create_subtitle(void *parent,float width,align_pos_t align_pos,align_size_t align_size,const char *text,
    button_callback_func callback,void *data){
    float height=theme_get_size("button.height");
    if(width<=0.0f||height<=0.0f){
        return NULL;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_SUBTITLE),theme_get_text_size(TEXT_SUBTITLE));
    if(font==NULL){
        return NULL;
    }

    return widget_button_create_internal(
        parent,
        width,
        height,
        theme_get_size("button.rrect"),
        align_pos,align_size,
        font,
        text,
        theme_get_color("button.normal"),
        theme_get_color("button.highlight"),
        theme_get_color("button.confirm"),
        theme_get_color("button.border"),
        theme_get_text_color(TEXT_SUBTITLE),
        theme_get_time("button.animation_time"),
        callback,
        data
    );
}

static void control_bar_clear_labels(widget_control_bar_t *bar){
    for(int i=0;i<bar->label_count;i++){
        draft_text_clear(&bar->labels[i]);
        free(bar->labels[i].context);
    }
    free(bar->labels);
    bar->labels=NULL;
    bar->label_count=0;
}

static void control_bar_format(widget_control_bar_t *bar,char *text,size_t size,double value){
    snprintf(text,size,"%.*f",SDL_clamp(bar->precision,0,15),value);
}

/* 两端给文字各留半个字串的空间，绘制与鼠标换算共用同一段行程。 */
static void control_bar_measure(widget_control_bar_t *bar){
    bar->inset=bar->knob->width/2;
    if(!bar->label_font){
        return;
    }
    for(int i=0;i<2;i++){
        char text[DBL_MAX_10_EXP+32];
        control_bar_format(bar,text,sizeof(text),bar->f?bar->f(i,bar->data):i);
        int width=0;
        if(TTF_GetStringSize(bar->label_font,text,0,&width,NULL)){
            float half=ceilf(width/(2*sdlgui_get_scale()));
            bar->inset=SDL_max(bar->inset,half);
        }
    }
}

static float control_bar_travel(widget_control_bar_t *bar){
    float travel=bar->l.width-bar->input->l.width-bar->gap-2*bar->inset;
    return SDL_max(0.0f,travel);
}

static void control_bar_labels(widget_control_bar_t *bar,int count){
    if(bar->label_count==count){
        return;
    }
    control_bar_clear_labels(bar);
    bar->labels=calloc(count,sizeof(*bar->labels));
    if(!bar->labels){
        return;
    }
    bar->label_count=count;
    for(int i=0;i<count;i++){
        double ratio=count>1?(double)i/(count-1):0;
        double value=bar->f?bar->f(ratio,bar->data):ratio;
        if(!isfinite(value)){
            continue;
        }
        char text[DBL_MAX_10_EXP+32];
        control_bar_format(bar,text,sizeof(text),value);
        char *copy=malloc(strlen(text)+1);
        if(copy){
            strcpy(copy,text);
            draft_text_init(&bar->labels[i],ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
                bar->label_font,copy,0,0,theme_get_text_color(TEXT_DESCRIPTION)
            );
        }
    }
}

static void control_bar_text(widget_control_bar_t *bar){
    /* 定点格式还要容纳 double 的全部整数位、符号和小数点。 */
    char text[DBL_MAX_10_EXP+32];
    control_bar_format(bar,text,sizeof(text),bar->value);
    widget_input_set_text(bar->input,text);
}

void widget_control_bar_set_precision(widget_control_bar_t *bar,int precision){
    if(bar){
        bar->precision=SDL_clamp(precision,0,15);
        control_bar_clear_labels(bar);
        control_bar_measure(bar);
        control_bar_text(bar);
    }
}

static void control_bar_apply(widget_control_bar_t *bar,double ratio,int notify){
    if(!isfinite(ratio)){
        control_bar_text(bar);
        return;
    }
    ratio=SDL_clamp(ratio,0.0,1.0);
    if(bar->snap&&bar->n>0){
        double steps=bar->n-1;
        ratio=steps?round(ratio*steps)/steps:0.0;
    }
    double value=bar->f?bar->f(ratio,bar->data):ratio;
    if(!isfinite(value)){
        control_bar_text(bar);
        return;
    }
    int changed=bar->value!=value;
    bar->ratio=ratio;
    bar->value=value;
    control_bar_text(bar);
    if(changed&&notify&&bar->callback){
        bar->callback(value,bar->data);
    }
}

static void control_bar_value(widget_control_bar_t *bar,double value,int notify){
    if(!isfinite(value)){
        control_bar_text(bar);
        return;
    }
    double first=bar->f?bar->f(0,bar->data):0;
    double last=bar->f?bar->f(1,bar->data):1;
    /* 先限制输入范围，避免逆映射在定义域外求值。 */
    value=SDL_clamp(value,SDL_min(first,last),SDL_max(first,last));
    control_bar_apply(bar,bar->g?bar->g(value,bar->data):value,notify);
}

static void control_bar_submit(const char *text,void *data){
    char *end;
    double value=strtod(text,&end);
    if(end==text||*end){
        control_bar_text(data);
        return;
    }
    control_bar_value(data,value,1);
}

void widget_control_bar_set(widget_control_bar_t *bar,double value){
    if(bar){
        control_bar_value(bar,value,0);
    }
}

double widget_control_bar_get(const widget_control_bar_t *bar){
    return bar?bar->value:0;
}

void widget_control_bar_set_snap(widget_control_bar_t *bar,int snap){
    if(bar){
        bar->snap=snap&&bar->n>0;
        control_bar_apply(bar,bar->ratio,0);
    }
}

static float control_bar_label_space(const widget_control_bar_t *bar){
    if(!bar->label_font){
        return 0;
    }
    return bar->label_gap+ceilf(TTF_GetFontHeight(bar->label_font)/sdlgui_get_scale());
}

void widget_control_bar_set_label_gap(widget_control_bar_t *bar,float gap){
    if(!bar||!isfinite(gap)){
        return;
    }
    bar->label_gap=SDL_max(0.0f,gap);
    float body=SDL_max(bar->track_height,bar->knob->height);
    float height=body+control_bar_label_space(bar);
    bar->l.height=SDL_max(height,bar->input->l.height);
}

static void control_bar_draw(widget_control_bar_t *bar){
    float travel=control_bar_travel(bar);
    if(travel<=0){
        return;
    }
    float start=bar->l.x+bar->inset;
    float center=bar->l.y+(bar->l.height-control_bar_label_space(bar))/2;
    float offset=travel*bar->ratio;
    draft_default_t rect={
        .align_pos=ALIGN_POS_FREE,.align_size=ALIGN_SIZE_FIXED,
        .x=start,.y=center-bar->track_height/2,.width=travel,
        .height=bar->track_height,.color=bar->track_color
    };
    draft_draw_rect(&rect);
    rect.width=offset;
    rect.color=bar->fill_color;
    draft_draw_rect(&rect);

    if(bar->n!=0){
        rect.width=1;
        rect.height=bar->knob->height*0.6f;
        rect.y=center-rect.height/2;
        float interval=SDL_max(bar->interval,2*bar->inset+4);
        int steps=bar->n>0?bar->n-1:SDL_max(1,(int)floorf(travel/interval));
        /* 超过像素密度时保留原始档位用于吸附，避免为重叠刻度分配纹理。 */
        steps=SDL_min(steps,(int)ceilf(travel));
        control_bar_labels(bar,steps+1);
        float right=bar->l.x;
        for(int i=0;i<=steps;i++){
            float x=steps?travel*i/steps:0;
            rect.x=start+x-rect.width/2;
            rect.color=x<=offset?bar->fill_color:bar->track_color;
            draft_draw_rect(&rect);
            if(bar->labels){
                draft_text_t *label=&bar->labels[i];
                label->x=start+x-label->width/2;
                label->y=center+SDL_max(bar->track_height,bar->knob->height)/2+bar->label_gap;
                /* 窄窗口优先保留端点，避免相邻数字叠在一起。 */
                if(label->x>=right&&(i==steps||label->x+label->width+4<=start+travel-bar->labels[steps].width/2)){
                    draft_draw_text(label);
                    right=label->x+label->width+4;
                }
            }
        }
    }
    bar->knob->x=start+offset-bar->knob->width/2;
    bar->knob->y=center-bar->knob->height/2;
    draft_draw_texture(bar->knob);
}

static void control_bar_mouse(widget_control_bar_t *bar){
    int pressed=sdlgui_get_mouse_left();
    float x=sdlgui_get_mouse_x()-bar->l.x;
    float y=sdlgui_get_mouse_y()-bar->l.y;
    float travel=control_bar_travel(bar);
    sdlgui_window_state_t *state=sdlgui_current->state;
    if(!pressed||travel<=0){
        if(state->mouse_owner==&bar->l){
            layout_mouse_release();
        }
        return;
    }
    /* 只有按下时命中的控制条可以开始拖动，按住移入不算按下。 */
    if(!state->mouse_owner&&state->mouse_left_pressed&&x>=0&&
        x<=travel+2*bar->inset&&y>=0&&y<=bar->l.height){
        state->mouse_owner=&bar->l;
        bar->dragging=1;
    }
    if(state->mouse_owner==&bar->l){
        control_bar_apply(bar,(x-bar->inset)/travel,1);
    }
}

static int control_bar_event(void *p,layout_event_t ev,...){
    widget_control_bar_t *bar=p;
    switch(ev){
    case LAYOUT_EV_UPDATE: layout_update(p);return 0;
    case LAYOUT_EV_DRAW: control_bar_draw(bar);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: control_bar_mouse(bar);return 0;
    case LAYOUT_EV_CLEAR:
        control_bar_clear_labels(bar);
        free(bar->knob);
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_control_bar_type[]={WIDGET_CONTROL_BAR,LAYOUT_DEFAULT,TYPE_END};

widget_control_bar_t *widget_control_bar_create(void *parent,float width,align_pos_t pos,align_size_t size,
    int n,int snap,widget_control_bar_map_func f,widget_control_bar_map_func g,
    widget_control_bar_callback_func callback,void *data){
    if((!f)!=(!g)){
        return NULL;
    }
    float h=theme_get_size("control_bar.icon_height");
    float input_w=theme_get_size("control_bar.input_width");
    if(h<=0||input_w<=0){
        return NULL;
    }
    SDL_Texture *icon=theme_obtain_icon("knob",h);
    if(!icon){
        return NULL;
    }
    widget_control_bar_t *bar=layout_create_typed(widget_control_bar_type,
        sizeof(*bar),parent?parent:layout_root_get(),width,h,control_bar_event,pos,size
    );
    if(!bar){
        return NULL;
    }
    bar->knob=draft_create_texture(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,icon,h,h);
    bar->input=widget_input_create(bar,input_w,ALIGN_POS_RIGHT,ALIGN_SIZE_FIXED,
        NULL,NULL,NULL,control_bar_submit,bar
    );
    if(n!=0){
        bar->label_font=theme_obtain_font(theme_get_font(TEXT_DESCRIPTION),theme_get_text_size(TEXT_DESCRIPTION));
    }
    bar->interval=theme_get_size("control_bar.interval");
    bar->track_height=theme_get_size("control_bar.height");
    bar->gap=theme_get_size("control_bar.gap");
    bar->value=f?f(0,data):0;
    if(!bar->knob||!bar->input||(n&&!bar->label_font)||(n<0&&bar->interval<=0)||bar->track_height<=0||
        !isfinite(bar->value)||(f&&!isfinite(f(1,data)))){
        layout_detach(&bar->l);
        layout_delete(&bar->l);
        return NULL;
    }
    widget_control_bar_set_label_gap(bar,theme_get_size("control_bar.label_gap"));
    bar->track_color=theme_get_color("control_bar.track");
    bar->fill_color=theme_get_color("control_bar.fill");
    bar->n=n;
    bar->precision=2;
    bar->snap=snap&&n>0;
    bar->f=f;
    bar->g=g;
    bar->callback=callback;
    bar->data=data;
    control_bar_measure(bar);
    control_bar_text(bar);
    return bar;
}

static void widget_switch_draw(void *p){
    widget_switch_t *sw=p;
    draft_draw_rrect(sw->track);
    draft_draw_texture(sw->knob);
}

static void widget_switch_clear(void *p){
    widget_switch_t *sw=p;
    free(sw->track);
    free(sw->knob); /* 旋钮纹理由调用方持有 */
}

static void widget_switch_animation(void *p,uint64_t elapsed){
    widget_switch_t *sw=p;
    float step=sw->animation_time?(float)elapsed/(float)sw->animation_time:1.0f;
    float progress=sw->start_progress+(sw->on?step:-step);
    sw->progress=SDL_clamp(progress,0.0f,1.0f);
    if(sw->progress==(sw->on?1.0f:0.0f)){
        layout_set_animation(layout_base(sw),0);
    }
}

static void widget_switch_update(void *p){
    layout_t *l=layout_base(p);
    widget_switch_t *sw=p;
    layout_update(l);
    draft_rrect_t *track=sw->track;
    float track_w=track->width;
    float track_h=track->height;
    if(track_w<=0.0f||track_h<=0.0f){
        return;
    }

    float track_x=l->x+(l->width-track_w)/2.0f;
    track->x=track_x;
    track->y=l->y+(l->height-track_h)/2.0f;
    /* 固定轨道轮廓，颜色和旋钮共用进度，反向切换时也保持连续。 */
    track->color=widget_color_interpolate(sw->on_color,sw->off_color,sw->progress);
    track->r=sw->corner_radius;
    /* 旋钮中心沿轨道两端的圆心移动。 */
    float travel=SDL_max(0.0f,track_w-track_h);
    sw->knob->x=track_x+(track_w-sw->knob->width-travel)/2.0f+travel*sw->progress;
}

/* layout_button 只上报按钮状态，这里翻译成开关切换 */
static void widget_switch_button_callback(int status,void *data){
    widget_switch_t *sw=data;
    if(sw==NULL||!sw->controllable||status!=BUTTON_STATUS_TRIGGER){
        return;
    }

    widget_switch_set(sw,!sw->on);

    if(sw->callback!=NULL){
        sw->callback(sw->on?1:0,sw->data);
    }
}

static int widget_switch_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_switch_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_switch_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_switch_clear(p);break;
    case LAYOUT_EV_ANIMATE:
        widget_switch_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: break;
    }
    return layout_button_event(p,ev);
}

const layout_type_t widget_switch_type[]={WIDGET_SWITCH,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

widget_switch_t *widget_switch_create_raw(void *parent,float w,float track_h,float knob_h,
    float r,align_pos_t align_pos,align_size_t align_size,uint32_t off_color,uint32_t on_color,
    uint64_t animation_time,SDL_Texture *knob_icon,
    widget_switch_callback_func callback,void *data){
    if(w<=0.0f||track_h<=0.0f||knob_h<=0.0f||knob_icon==NULL){
        return NULL;
    }

    float corner_radius=r>=0.0f?r:track_h/2.0f;
    float height=WIDGET_MAX(track_h,knob_h);
    float track_r=track_h/2.0f;
    float knob_r=knob_h/2.0f;
    float track_w=knob_r>track_r?w-knob_r*2.0f+track_r*2.0f:w;
    if(track_w<=0.0f){
        track_w=w;
    }

    widget_switch_t *sw=layout_create_typed(widget_switch_type,
        sizeof(*sw),
        parent,
        w,
        height,
        widget_switch_event,
        align_pos,align_size
    );
    if(sw==NULL){
        return NULL;
    }

    sw->on=0;
    sw->controllable=1;
    sw->off_color=off_color;
    sw->on_color=on_color;
    sw->corner_radius=corner_radius;
    sw->animation_time=animation_time;
    sw->callback=callback;
    sw->data=data;

    bbox_rrect_t *bbox=bbox_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,height,corner_radius);
    if(!layout_button_init(&sw->l,widget_switch_button_callback,sw,(bbox_t *)bbox)){
        free(bbox);
        layout_detach(layout_base(sw));
        layout_delete(layout_base(sw));
        return NULL;
    }

    sw->track=draft_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,track_w,track_h,corner_radius,off_color,0);
    sw->knob=draft_create_texture(ALIGN_POS_CENTER_Y,ALIGN_SIZE_FIXED,knob_icon,0.0f,knob_h);
    if(sw->track==NULL||sw->knob==NULL){
        layout_detach(layout_base(sw));
        layout_delete(layout_base(sw));
        return NULL;
    }
    sw->track->parent=(sublayout_t *)sw;
    sw->knob->parent=(sublayout_t *)sw;
    widget_switch_update(sw);
    return sw;
}

widget_switch_t *widget_switch_create(void *parent,align_pos_t align_pos,align_size_t align_size,widget_switch_callback_func callback,void *data){
    float track_h=theme_get_size("switch.height");
    float knob_h=theme_get_size("switch.icon_height");
    if(knob_h<=0.0f){
        knob_h=track_h;
    }
    float width=theme_get_size("switch.width");
    SDL_Texture *knob=theme_obtain_icon("knob",knob_h);
    if(width<=0.0f||track_h<=0.0f||knob_h<=0.0f||knob==NULL){
        return NULL;
    }

    return widget_switch_create_raw(
        parent,
        width,
        track_h,
        knob_h,
        theme_get_size("switch.rrect"),
        align_pos,align_size,
        theme_get_color("switch.off"),
        theme_get_color("switch.on"),
        theme_get_time("switch.animation_time"),
        knob,
        callback,
        data
    );
}


void widget_switch_set(widget_switch_t *sw,int on){
    if(sw==NULL){
        return;
    }

    int state=on?1:0;
    if((sw->on?1:0)==state){
        return;
    }

    sw->start_progress=sw->progress;
    sw->on=state;
    layout_set_animation(layout_base(sw),1);
    widget_switch_update(sw);
}


typedef struct {
    layout_t l;
    draft_texture_t *text;
    draft_text_t line;
}widget_selector_label_t;

static void widget_selector_label_draw(void *p){
    widget_selector_label_t *label=p;
    if(label==NULL){
        return;
    }
    if(label->line.context!=NULL){
        draft_draw_text(&label->line);
    }else if(label->text!=NULL){
        draft_draw_texture(label->text);
    }
}

static void widget_selector_label_clear(void *p){
    widget_selector_label_t *label=p;
    if(label==NULL){
        return;
    }
    draft_text_clear(&label->line);
    if(label->text!=NULL){
        draft_texture_clear(label->text);
        free(label->text);
        label->text=NULL;
    }
}

static void widget_selector_update(void *p);

static char *widget_selector_strdup(const char *s){
    if(s==NULL){
        return NULL;
    }
    size_t size=strlen(s)+1;
    char *copy=malloc(size);
    if(copy!=NULL){
        memcpy(copy,s,size);
    }
    return copy;
}

static void widget_selector_clear(void *p){
    widget_selector_t *selector=p;
    if(selector==NULL){
        return;
    }
    if(selector->items!=NULL){
        for(size_t i=0;i<selector->item_count;i++){
            free(selector->items[i]);
        }
        free(selector->items);
        selector->items=NULL;
    }
    free(selector->track);
    free(selector->thumb);
    selector->item_count=0;
}

static widget_selector_label_t *widget_selector_label_at(widget_selector_t *selector,size_t index){
    if(selector==NULL||index>=selector->item_count){
        return NULL;
    }
    size_t seen=0;
    for(size_t i=0;i<selector->l.l.son_size;i++){
        layout_t *son=selector->l.l.sons[i];
        if(son==NULL||!layout_is(son,WIDGET_SELECTOR_LABEL)){
            continue;
        }
        if(seen==index){
            return (widget_selector_label_t *)son;
        }
        seen++;
    }
    return NULL;
}

static void widget_selector_label_apply(widget_selector_t *selector,widget_selector_label_t *label,size_t index){
    if(selector==NULL||label==NULL){
        return;
    }

    widget_selector_label_clear(label);
    const char *text=selector->items!=NULL?selector->items[index]:NULL;
    if(text==NULL){
        text="";
    }
    if(selector->vertical&&strchr(text,'\\')==NULL){
        label->line=(draft_text_t){
            .parent=(sublayout_t *)&label->l,
            .align_pos=ALIGN_POS(ALIGN_START,ALIGN_CENTER,12.0f,0),
            .align_size=ALIGN_SIZE_FIXED,
            .center_ink=1,
            .font=selector->font,
            .context=(char *)text,
            .width_limit=SDL_max(1.0f,selector->item_width-24.0f),
            .height_limit=selector->item_height,
            .color=selector->text_color
        };
        return;
    }
    label->line.context=NULL;
    label->text=draft_create_icon_with_text(
        selector->vertical?ALIGN_POS(ALIGN_START,ALIGN_CENTER,12.0f,0):ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,
        selector->font,
        (char *)text,
        SDL_max(1.0f,selector->item_width-(selector->vertical?24.0f:0.0f)),
        selector->item_height*0.55f,
        selector->text_color
    );
    if(label->text!=NULL){
        label->text->parent=(sublayout_t *)&label->l;
    }
}

static void widget_selector_draw(void *p){
    widget_selector_t *selector=p;
    draft_draw_rrect(selector->track);
    draft_draw_rrect(selector->thumb);
}

static void widget_selector_animation(void *p,uint64_t elapsed){
    widget_selector_t *selector=p;
    float t=elapsed>=selector->animation_time?1.0f:(float)elapsed/(float)selector->animation_time;
    float position=selector->from_x+(selector->to_x-selector->from_x)*t;
    if(selector->vertical){
        selector->thumb->y=selector->l.l.y+position;
    }else{
        selector->thumb->x=selector->l.l.x+position;
    }
    if(elapsed>=selector->animation_time){
        layout_set_animation(&selector->l.l,0);
    }
}

static void widget_selector_update(void *p){
    widget_selector_t *selector=p;
    if(selector==NULL){
        return;
    }

    layout_update(&selector->l.l);

    draft_rrect_t *track=selector->track;
    draft_rrect_t *thumb=selector->thumb;
    float width=selector->l.l.width;
    float height=selector->l.l.height;
    float radius=selector->corner_radius;
    if(radius<0.0f){
        radius=height/2.0f;
    }

    track->x=selector->l.l.x;
    track->y=selector->l.l.y;
    track->width=width;
    track->height=height;
    track->r=radius;
    track->auto_radius=0;
    track->color=selector->track_color;
    track->border_color=0;

    if(selector->vertical){
        thumb->x=selector->l.l.x;
    }else{
        thumb->y=selector->l.l.y;
    }
    thumb->width=selector->item_width;
    thumb->height=selector->vertical?selector->item_height:height;
    thumb->r=radius;
    thumb->auto_radius=0;
    thumb->color=selector->selected_color;
    thumb->border_color=0;
    if(!selector->l.l.animating){
        if(selector->vertical){
            thumb->y=selector->l.l.y+selector->now_button*selector->item_height;
        }else{
            thumb->x=selector->l.l.x+selector->now_button*selector->item_width;
        }
    }
}

static void widget_selector_select(widget_selector_t *selector,size_t index){
    if(selector==NULL||index>=selector->item_count||index==selector->now_button){
        return;
    }

    size_t from=selector->now_button;
    widget_selector_update(selector);
    selector->from_x=selector->vertical?selector->thumb->y-selector->l.l.y:
        selector->thumb->x-selector->l.l.x;
    selector->to_x=index*(selector->vertical?selector->item_height:selector->item_width);
    selector->now_button=index;
    if(selector->animation_time!=0){
        layout_set_animation(&selector->l.l,1);
    }else{
        layout_set_animation(&selector->l.l,0);
        widget_selector_update(selector);
    }

    if(selector->callback!=NULL){
        selector->callback(selector->now_button,from,selector->data);
    }
}

static void widget_selector_mouse(void *p){
    widget_selector_t *selector=p;
    if(selector==NULL){
        return;
    }

    int pressed=sdlgui_get_mouse_left();
    if(selector->controllable&&pressed&&!selector->last_left){
        float mouse_x=sdlgui_get_mouse_x();
        float mouse_y=sdlgui_get_mouse_y();
        int inside=mouse_x>=selector->l.l.x&&mouse_x<=selector->l.l.x+selector->l.l.width
                && mouse_y>=selector->l.l.y&&mouse_y<=selector->l.l.y+selector->l.l.height;
        if(inside&&selector->item_width>0.0f){
            float local=selector->vertical?mouse_y-selector->l.l.y:mouse_x-selector->l.l.x;
            float extent=selector->vertical?selector->item_height:selector->item_width;
            size_t index=(size_t)(local/extent);
            if(index<selector->item_count){
                widget_selector_select(selector,index);
            }
        }
    }
    selector->last_left=pressed?1u:0u;
}

static int widget_selector_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_selector_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_selector_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_selector_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: widget_selector_mouse(p);return 0;
    case LAYOUT_EV_ANIMATE:
        widget_selector_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int widget_selector_label_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_selector_label_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_selector_label_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_selector_type[]={WIDGET_SELECTOR,LAYOUT_LIST,LAYOUT_DEFAULT,TYPE_END};

const layout_type_t widget_selector_label_type[]={WIDGET_SELECTOR_LABEL,LAYOUT_DEFAULT,TYPE_END};

static widget_selector_t *widget_selector_create_internal(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    float height,float r,TTF_Font *font,const char *const *items,size_t count,
    uint32_t track_color,uint32_t selected_color,uint32_t text_color,
    uint64_t animation_time,int vertical,
    widget_selector_callback_func callback,void *data){
    if(item_width<=0.0f||height<=0.0f||font==NULL||count==0){
        return NULL;
    }

    float width=vertical?item_width:item_width*(float)count;
    float track_height=vertical?height*(float)count:height;
    if(width<=0.0f){
        return NULL;
    }

    widget_selector_t *selector=(widget_selector_t *)layout_create_typed(widget_selector_type,
        sizeof(*selector),
        parent,
        width,
        track_height,
        widget_selector_event,
        align_pos,align_size
    );
    if(selector==NULL){
        return NULL;
    }

    selector->now_button=0;
    selector->vertical=vertical?1u:0u;
    selector->controllable=1;
    selector->callback=callback;
    selector->data=data;
    selector->item_count=count;
    selector->item_width=item_width;
    selector->corner_radius=r;
    selector->from_x=0.0f;
    selector->to_x=0.0f;
    selector->last_left=0;
    selector->font=font;
    selector->item_height=height;
    selector->text_color=text_color;
    selector->track_color=track_color;
    selector->selected_color=selected_color;
    selector->animation_time=animation_time;

    selector->items=calloc(count,sizeof(*selector->items));
    if(selector->items==NULL){
        layout_detach(&selector->l.l);
        layout_delete(&selector->l.l);
        return NULL;
    }
    for(size_t i=0;i<count;i++){
        const char *text=items!=NULL?items[i]:NULL;
        if(text!=NULL){
            selector->items[i]=widget_selector_strdup(text);
            if(selector->items[i]==NULL){
                layout_detach(&selector->l.l);
                layout_delete(&selector->l.l);
                return NULL;
            }
        }
    }

    selector->track=draft_create_rrect(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,width,track_height,r,track_color,0);
    selector->thumb=draft_create_rrect(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,item_width,height,r,selected_color,0);
    if(selector->track==NULL||selector->thumb==NULL){
        layout_detach(&selector->l.l);
        layout_delete(&selector->l.l);
        return NULL;
    }
    selector->track->parent=(sublayout_t *)selector;
    selector->thumb->parent=(sublayout_t *)selector;

    for(size_t i=0;i<count;i++){
        widget_selector_label_t *label=layout_create_typed(widget_selector_label_type,
            sizeof(*label),
            (layout_t *)selector,
            item_width,
            height,
            widget_selector_label_event,
            vertical?ALIGN_POS(ALIGN_START,ALIGN_START,0,height*i):ALIGN_POS(ALIGN_START,ALIGN_CENTER,item_width*i,0),
            vertical?ALIGN_SIZE_FIXED:ALIGN_SIZE_FILL_HEIGHT
        );
        if(label==NULL){
            layout_detach(&selector->l.l);
            layout_delete(&selector->l.l);
            return NULL;
        }
        widget_selector_label_apply(selector,label,i);
    }

    widget_selector_update(selector);
    return selector;
}

widget_selector_t *widget_selector_create_raw(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    float height,float r,TTF_Font *font,const char *const *items,size_t count,
    uint32_t track_color,uint32_t selected_color,uint32_t text_color,
    uint64_t animation_time,widget_selector_callback_func callback,void *data){
    return widget_selector_create_internal(parent,align_pos,align_size,item_width,height,r,font,items,count,
        track_color,selected_color,text_color,animation_time,0,callback,data);
}

widget_selector_t *widget_slider_vertical_create(void *parent,align_pos_t align_pos,align_size_t align_size,
    float item_width,float item_height,TTF_Font *font,const char *const *items,size_t count,
    widget_selector_callback_func callback,void *data){
    return widget_selector_create_internal(
        parent,align_pos,align_size,item_width,item_height,theme_get_size("selector.rrect"),font,items,count,
        theme_color_or("selector.track",theme_get_color("switch.off")),
        theme_color_or("selector.selected",theme_get_color("switch.on")),theme_get_text_color(TEXT_CONTEXT),
        theme_get_time("slider.vertical.animation_time"),1,callback,data
    );
}

void widget_selector_set_item(widget_selector_t *selector,size_t i,const char *text){
    if(selector==NULL||i>=selector->item_count||selector->items==NULL){
        return;
    }

    char *copy=widget_selector_strdup(text);
    if(text!=NULL&&copy==NULL){
        return;
    }
    free(selector->items[i]);
    selector->items[i]=copy;

    widget_selector_label_t *label=widget_selector_label_at(selector,i);
    if(label!=NULL){
        widget_selector_label_apply(selector,label,i);
    }

    widget_selector_update(selector);
    layout_update_sons((sublayout_t *)selector);
}

void widget_selector_set_index(widget_selector_t *selector,size_t index){
    if(selector==NULL||index>=selector->item_count){
        return;
    }
    selector->now_button=index;
    selector->last_left=0;
    layout_set_animation(&selector->l.l,0);
    if(selector->vertical){
        selector->to_x=index*selector->item_height;
        selector->thumb->y=selector->l.l.y+selector->to_x;
    }else{
        selector->to_x=index*selector->item_width;
        selector->thumb->x=selector->l.l.x+selector->to_x;
    }
    selector->from_x=selector->to_x;
}

void widget_selector_set_item_width(widget_selector_t *selector,float width){
    if(selector==NULL||width<=0.0f||selector->item_count==0){
        return;
    }

    selector->item_width=width;
    selector->l.l.width=selector->vertical?width:width*(float)selector->item_count;
    selector->l.l.height=selector->vertical?selector->item_height*(float)selector->item_count:
        selector->item_height;

    size_t index=0;
    for(size_t i=0;i<selector->l.l.son_size;i++){
        layout_t *son=selector->l.l.sons[i];
        if(son==NULL||!layout_is(son,WIDGET_SELECTOR_LABEL)){
            continue;
        }
        widget_selector_label_t *label=(widget_selector_label_t *)son;
        label->l.width=width;
        label->l.height=selector->item_height;
        label->l.align_pos=selector->vertical?
            ALIGN_POS(ALIGN_START,ALIGN_START,0,index*selector->item_height):
            ALIGN_POS(ALIGN_START,ALIGN_CENTER,index*width,0);
        label->l.align_size=selector->vertical?ALIGN_SIZE_FIXED:ALIGN_SIZE_FILL_HEIGHT;
        widget_selector_label_apply(selector,label,index);
        index++;
    }

    if(!selector->vertical){
        layout_set_animation(&selector->l.l,0);
    }
    widget_selector_update(selector);
    layout_update_sons((sublayout_t *)selector);
}

void widget_selector_set_vertical(widget_selector_t *selector,int vertical){
    if(selector==NULL){
        return;
    }
    selector->vertical=vertical?1u:0u;
    layout_set_animation(&selector->l.l,0);
    widget_selector_set_item_width(selector,selector->item_width);
}

widget_selector_t *widget_selector_create(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    widget_selector_callback_func callback,void *data,...){
    if(item_width<=0.0f){
        return NULL;
    }

    darray_t(const char*) items;
    da_init(&items);

    va_list arg;
    va_start(arg,data);
    const char *text=NULL;
    while((text=va_arg(arg,const char *))!=NULL){
        if(da_add(sizeof(text),&items,&text)!=0){
            da_clear(&items);
            va_end(arg);
            return NULL;
        }
    }
    va_end(arg);

    if(items.size==0){
        da_clear(&items);
        return NULL;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        da_clear(&items);
        return NULL;
    }

    float height=theme_get_size("button.height");
    int line_height=TTF_GetFontHeight(font);
    if(line_height>0&&height<(float)line_height){
        height=(float)line_height;
    }

    widget_selector_t *selector=widget_selector_create_raw(
        parent,
        align_pos,align_size,
        item_width,
        height,
        theme_get_size("selector.rrect"),
        font,
        items.arr,
        items.size,
        theme_color_or("selector.track",theme_get_color("switch.off")),
        theme_color_or("selector.selected",theme_get_color("switch.on")),
        theme_get_text_color(TEXT_CONTEXT),
        theme_get_time("switch.animation_time"),
        callback,
        data
    );
    da_clear(&items);
    return selector;
}

widget_selector_t *widget_selector_create_title(void *parent,align_pos_t align_pos,align_size_t align_size,float item_width,
    widget_selector_callback_func callback,void *data,...){
    if(item_width<=0.0f){
        return NULL;
    }

    darray_t(const char*) items;
    da_init(&items);

    va_list arg;
    va_start(arg,data);
    const char *text=NULL;
    while((text=va_arg(arg,const char *))!=NULL){
        if(da_add(sizeof(text),&items,&text)!=0){
            da_clear(&items);
            va_end(arg);
            return NULL;
        }
    }
    va_end(arg);

    if(items.size==0){
        da_clear(&items);
        return NULL;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_TITLE),theme_get_text_size(TEXT_TITLE));
    if(font==NULL){
        da_clear(&items);
        return NULL;
    }

    float button_height=theme_get_size("button.height");
    float height=WIDGET_MAX((float)TTF_GetFontHeight(font),button_height);

    widget_selector_t *selector=widget_selector_create_raw(
        parent,
        align_pos,align_size,
        item_width,
        height,
        theme_get_size("selector.rrect"),
        font,
        items.arr,
        items.size,
        theme_color_or("selector.track",theme_get_color("switch.off")),
        theme_color_or("selector.selected",theme_get_color("switch.on")),
        theme_get_text_color(TEXT_TITLE),
        theme_get_time("switch.animation_time"),
        callback,
        data
    );
    da_clear(&items);
    return selector;
}

/* ---- tabs ---- */

static void widget_tabs_page_state(widget_tabs_t *tabs,layout_t *page,int selected){
    if(!layout_is(tabs->l.parent,WIDGET_SIDEBAR)||
        ((widget_sidebar_t *)tabs->l.parent)->tabs!=tabs){
        page->enable=selected;
        page->active=selected;
        return;
    }

    int suspended=!selected;
    if(!page->suspend_initialized||page->suspended!=suspended){
        page->suspended=suspended;
        page->suspend_initialized=1;
        page->active=selected;
        if(layout_dispatch(page,LAYOUT_EV_SUSPEND)==LAYOUT_EVENT_UNHANDLED){
            page->enable=selected;
        }
        if(suspended){
            page->active=0;
        }
    }
}

static void widget_tabs_show_page(widget_tabs_t *tabs,size_t index){
    if(tabs==NULL){
        return;
    }
    tabs->now_page=index;

    for(size_t i=0;i<tabs->page_count;i++){
        layout_t *page=tabs->pages!=NULL?tabs->pages[i]:NULL;
        if(page==NULL){
            continue;
        }
        widget_tabs_page_state(tabs,page,i==index);
    }
}

/* tabs 接管 selector 的 callback：先切页面，再转发给 selector 原来的 callback。 */
static void widget_tabs_selector_callback(size_t now,size_t from,void *data){
    widget_tabs_t *tabs=data;
    if(tabs==NULL){
        return;
    }

    widget_tabs_show_page(tabs,now);

    if(tabs->selector_callback!=NULL){
        tabs->selector_callback(now,from,tabs->selector_data);
    }
}

static void widget_tabs_resize_selector(widget_tabs_t *tabs){
    if(tabs==NULL||tabs->selector==NULL||tabs->selector->vertical||tabs->selector->item_count==0){
        return;
    }

    widget_selector_t *selector=tabs->selector;
    if(selector->l.l.parent!=(sublayout_t *)tabs){
        return;
    }
    float item_width=tabs->l.width/(float)selector->item_count;
    if(item_width<=0.0f){
        return;
    }

    float diff=item_width-selector->item_width;
    if(diff<0.0f){
        diff=-diff;
    }
    if(diff<=0.01f){
        return;
    }

    selector->item_width=item_width;
    selector->l.l.width=tabs->l.width;

    size_t label_index=0;
    for(size_t i=0;i<selector->l.l.son_size;i++){
        layout_t *label=selector->l.l.sons[i];
        if(label==NULL||!layout_is(label,WIDGET_SELECTOR_LABEL)){
            continue;
        }
        label->width=item_width;
        label->align_pos=ALIGN_POS(ALIGN_START,ALIGN_CENTER,item_width*label_index,0.0f);
        label->align_size=ALIGN_SIZE_FILL_HEIGHT;
        widget_selector_label_apply(selector,(widget_selector_label_t *)label,label_index);
        label_index++;
    }

    selector->to_x=selector->now_button*item_width;
}

static void widget_tabs_update(void *p){
    widget_tabs_t *tabs=p;
    if(tabs==NULL){
        return;
    }
    layout_update(&tabs->l);

    if(tabs->get_size!=NULL){
        float width=tabs->l.width;
        float height=tabs->l.height;
        tabs->get_size(&width,&height);
        if(width>0.0f){
            tabs->l.width=width;
        }
        if(height>0.0f){
            tabs->l.height=height;
        }
    }

    /* 只有 orphan selector 才由 tabs 接管布局；有父布局的 selector
     * 保持原来的位置和宽度。 */
    if(tabs->selector!=NULL&&tabs->selector->l.l.parent==(sublayout_t *)tabs){
        tabs->selector->l.l.x=tabs->l.x;
        tabs->selector->l.l.y=tabs->l.y;
        if(!tabs->selector->vertical){
            tabs->selector->l.l.width=tabs->l.width;
            widget_tabs_resize_selector(tabs);
        }
    }

    /* 页面和 tabs 一样大：selector 不占用内容区，而是浮在页面之上。
     * 内容需要避开 selector 时由页面/列表自己的偏移量处理。 */
    for(size_t i=0;i<tabs->page_count;i++){
        layout_t *page=tabs->pages!=NULL?tabs->pages[i]:NULL;
        if(page==NULL){
            continue;
        }
        page->align_pos=ALIGN_POS_FREE;
        page->align_size=ALIGN_SIZE_FIXED;
        page->x=tabs->l.x;
        page->y=tabs->l.y;
        page->width=tabs->l.width;
        page->height=tabs->l.height;
    }

}

static void widget_tabs_clear(void *p){
    widget_tabs_t *tabs=p;
    if(tabs==NULL){
        return;
    }

    /* 外部 selector 不归 tabs 所有，删除 tabs 时恢复它原来的 callback。
     * 如果 selector 是 tabs 的子布局，它已经先被 layout_delete() 删除，不能再访问。 */
    if(tabs->selector!=NULL&&!tabs->selector_attached){
        if(tabs->selector->callback==widget_tabs_selector_callback&&
           tabs->selector->data==tabs){
            tabs->selector->callback=tabs->selector_callback;
            tabs->selector->data=tabs->selector_data;
        }
    }

    /* 页面是 tabs 的直接子布局，layout_delete() 已经先删掉它们；
     * 这里只释放页面指针数组。 */
    free(tabs->pages);
    tabs->pages=NULL;
    tabs->page_count=0;
    tabs->selector=NULL;
}

static int widget_tabs_attach_page(widget_tabs_t *tabs,layout_t *page,size_t index){
    if(tabs==NULL||page==NULL){
        return 0;
    }
    if(!layout_attach(page,(layout_t *)tabs)){
        return 0;
    }

    page->align_pos=ALIGN_POS_FREE;
    page->align_size=ALIGN_SIZE_FIXED;
    widget_tabs_page_state(tabs,page,index==tabs->now_page);
    return 1;
}

void widget_set_tabs(widget_tabs_t *tabs,void *l,size_t n){
    if(tabs==NULL){
        return;
    }
    layout_t **new_pages=(layout_t **)l;
    if(n>0&&new_pages==NULL){
        return;
    }

    for(size_t i=0;i<tabs->page_count;i++){
        layout_t *old=tabs->pages!=NULL?tabs->pages[i]:NULL;
        if(old!=NULL){
            layout_detach(old);
            layout_delete(old);
        }
    }
    free(tabs->pages);
    tabs->pages=NULL;
    tabs->page_count=0;

    if(n==0){
        return;
    }

    tabs->pages=calloc(n,sizeof(*tabs->pages));
    if(tabs->pages==NULL){
        return;
    }
    tabs->page_count=n;

    for(size_t i=0;i<n;i++){
        layout_t *page=new_pages[i];
        if(page==NULL){
            continue;
        }
        if(widget_tabs_attach_page(tabs,page,i)){
            tabs->pages[i]=page;
        }else{
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "widget_set_tabs: failed to attach page %zu",i);
        }
    }

    widget_tabs_show_page(tabs,tabs->now_page);
    widget_tabs_update(tabs);
}

void widget_set_tab(widget_tabs_t *tabs,void *l,size_t index){
    if(tabs==NULL){
        return;
    }

    if(index>=tabs->page_count){
        size_t old_count=tabs->page_count;
        size_t new_count=index+1;
        layout_t **pages=realloc(tabs->pages,new_count*sizeof(*pages));
        if(pages==NULL){
            return;
        }
        tabs->pages=pages;
        for(size_t i=old_count;i<new_count;i++){
            tabs->pages[i]=NULL;
        }
        tabs->page_count=new_count;
    }

    layout_t *old=tabs->pages[index];
    if(old!=NULL){
        layout_detach(old);
        layout_delete(old);
        tabs->pages[index]=NULL;
    }

    if(l==NULL){
        return;
    }

    layout_t *page=l;
    if(widget_tabs_attach_page(tabs,page,index)){
        tabs->pages[index]=page;
    }else{
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "widget_set_tab: failed to attach page %zu",index);
    }
    widget_tabs_update(tabs);
}

void widget_tabs_select(widget_tabs_t *tabs,size_t index){
    if(tabs==NULL){
        return;
    }

    if(tabs->selector!=NULL){
        if(index>=tabs->selector->item_count){
            return;
        }
        if(index==tabs->selector->now_button){
            widget_tabs_show_page(tabs,index);
            return;
        }
        widget_selector_select(tabs->selector,index);
        widget_tabs_show_page(tabs,index);
        return;
    }

    if(index<tabs->page_count&&tabs->pages[index]!=NULL){
        widget_tabs_show_page(tabs,index);
    }
}

static int widget_tabs_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_UPDATE: widget_tabs_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_tabs_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_tabs_type[]={WIDGET_TABS,LAYOUT_DEFAULT,TYPE_END};

widget_tabs_t *widget_tabs_create(void *parent,align_pos_t align_pos,align_size_t align_size,widget_size_func get_size,widget_selector_t *selector){
    float width=0.0f;
    float height=0.0f;
    if(parent!=NULL){
        layout_t *p=parent;
        width=p->width;
        height=p->height;
    }
    if(get_size!=NULL){
        float wanted_w=width;
        float wanted_h=height;
        get_size(&wanted_w,&wanted_h);
        if(wanted_w>0.0f){
            width=wanted_w;
        }
        if(wanted_h>0.0f){
            height=wanted_h;
        }
    }
    if(width<=0.0f||height<=0.0f){
        return NULL;
    }

    widget_tabs_t *tabs=(widget_tabs_t *)layout_create_typed(widget_tabs_type,
        sizeof(*tabs),
        parent,
        width,
        height,
        widget_tabs_event,
        align_pos,align_size
    );
    if(tabs==NULL){
        return NULL;
    }

    tabs->get_size=get_size;
    tabs->pages=NULL;
    tabs->page_count=0;
    tabs->selector=selector;
    tabs->selector_callback=selector!=NULL?selector->callback:NULL;
    tabs->selector_data=selector!=NULL?selector->data:NULL;
    tabs->selector_attached=0;
    tabs->now_page=selector!=NULL?selector->now_button:0;

    if(selector==NULL){
        return tabs;
    }

    /* 页面铺满 tabs，selector 是浮在页面上的控件：绘制时延后到页面之后。 */
    selector->l.l.draw_last=1;

    if(selector->l.l.parent==NULL){
        if(!layout_attach((layout_t*)selector,(layout_t*)tabs)){
            layout_detach(&tabs->l);
            layout_delete((layout_t*)tabs);
            return NULL;
        }
        selector->l.l.align_pos=ALIGN_POS_FREE;
        selector->l.l.align_size=ALIGN_SIZE_FILL_WIDTH;
        tabs->selector_attached=1;
    }else if(selector->l.l.parent==(sublayout_t *)tabs){
        tabs->selector_attached=1;
    }

    /* 保存原 callback 后覆盖为 tabs 的转发函数。 */
    selector->callback=widget_tabs_selector_callback;
    selector->data=tabs;

    return tabs;
}


/* ---- 侧栏导航 ---- */

#define WIDGET_SIDEBAR_MIN_WIDTH 148.0f
#define WIDGET_SIDEBAR_MAX_WIDTH 320.0f
#define WIDGET_SIDEBAR_COMPACT_WIDTH 52.0f
#define WIDGET_SIDEBAR_INSET 8.0f
#define WIDGET_SIDEBAR_ROW_TOP 64.0f
#define WIDGET_SIDEBAR_ROW_HEIGHT 34.0f
#define WIDGET_SIDEBAR_ROW_STEP 38.0f
#define WIDGET_SIDEBAR_ICON_SIZE 18.0f
#define WIDGET_SIDEBAR_ICON_GAP 10.0f

#define WIDGET_SIDEBAR_NONE SIZE_MAX
#define WIDGET_SIDEBAR_TOGGLE (SIZE_MAX-1)

/* 侧栏宽度和内容区边界对齐到物理像素，避免动画/缩放时出现半像素虚边。 */
static float widget_sidebar_snap_pixel(float value){
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    return SDL_roundf(value*scale)/scale;
}

static float widget_sidebar_snap_size(float value){
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    return SDL_roundf(value*scale)/scale;
}

static float widget_sidebar_max_width(const widget_sidebar_t *view){
    return SDL_min(WIDGET_SIDEBAR_MAX_WIDTH,view->l.width-view->content_min_width);
}

/* 内容区最小宽度已经放不下展开侧栏时，只能用覆盖方式打开。 */
static int widget_sidebar_narrow(const widget_sidebar_t *view){
    return widget_sidebar_max_width(view)<WIDGET_SIDEBAR_MIN_WIDTH;
}

static float widget_sidebar_compact_width(const widget_sidebar_t *view){
    return SDL_min(WIDGET_SIDEBAR_COMPACT_WIDTH,view->l.width);
}

static float widget_sidebar_expanded_width(const widget_sidebar_t *view){
    if(widget_sidebar_narrow(view)){
        return view->l.width;
    }
    float max_width=widget_sidebar_max_width(view);
    return SDL_clamp(view->preferred_width,WIDGET_SIDEBAR_MIN_WIDTH,max_width);
}

static float widget_sidebar_target_progress(const widget_sidebar_t *view){
    return view->collapsed?0.0f:1.0f;
}

static float widget_sidebar_open_amount(const widget_sidebar_t *view){
    float t=SDL_clamp(view->expand_progress,0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}

static uint8_t widget_sidebar_label_alpha(const widget_sidebar_t *view){
    float alpha=SDL_clamp((widget_sidebar_open_amount(view)-0.35f)/0.35f,0.0f,1.0f);
    return (uint8_t)(alpha*255.0f+0.5f);
}

static void widget_sidebar_apply_width(widget_sidebar_t *view){
    float open=widget_sidebar_open_amount(view);
    float compact_width=widget_sidebar_compact_width(view);
    float expanded_width=widget_sidebar_expanded_width(view);
    int was_compact=view->compact;
    view->compact=widget_sidebar_target_progress(view)==0.0f;
    view->sidebar_width=widget_sidebar_snap_pixel(compact_width+(expanded_width-compact_width)*open);

    layout_t *toggle=layout_base(view->toggle);
    float inset=42.0f+2.0f*open;
    toggle->x=widget_sidebar_snap_pixel(view->l.x+view->sidebar_width-inset);
    toggle->y=widget_sidebar_snap_pixel(view->l.y+12.0f);
    if(was_compact!=view->compact){
        draft_texture_t *icon=view->toggle->label;
        view->toggle->label=view->alternate_icon;
        view->alternate_icon=icon;
    }

    layout_t *pane=&view->tabs->l;
    pane->x=widget_sidebar_snap_pixel(view->l.x+view->sidebar_width);
    pane->y=view->l.y;
    pane->width=widget_sidebar_snap_pixel(view->l.x+view->l.width)-pane->x;
    pane->height=view->l.height;

    if(view->controls!=NULL){
        layout_t *controls=view->controls;
        float top=WIDGET_SIDEBAR_ROW_TOP+view->count*WIDGET_SIDEBAR_ROW_STEP+WIDGET_SIDEBAR_INSET;
        controls->x=view->l.x+WIDGET_SIDEBAR_INSET;
        controls->y=view->l.y+top;
        controls->width=view->sidebar_width-2.0f*WIDGET_SIDEBAR_INSET;
        controls->height=SDL_max(0.0f,view->l.height-top);
        view->controls_alpha=(uint8_t)(SDL_clamp((open-0.55f)/0.45f,0.0f,1.0f)*255.0f+0.5f);
        controls->enable=view->controls_alpha>0;
        if(was_compact!=view->compact){
            layout_dispatch(controls,LAYOUT_EV_PARENT_UPDATE);
        }
        controls->active=!view->compact&&!view->animating;
    }
}

static void widget_sidebar_show_pane(widget_sidebar_t *view,int show){
    layout_t *pane=&view->tabs->l;
    pane->enable=show?1:0;
    pane->active=show?1:0;
}

static int widget_sidebar_overlay_active(const widget_sidebar_t *view){
    layout_t *parent=(layout_t *)view->l.parent;
    return parent!=NULL&&parent->overlay==&view->l;
}

/* 窄布局展开时接管父布局：覆盖期间只保留侧栏参与绘制、更新和鼠标遍历，
 * 页面状态原样保留，收回后由 layout_set_overlay() 恢复父布局状态。 */
static int widget_sidebar_overlay_enter(widget_sidebar_t *view){
    layout_t *parent=(layout_t *)view->l.parent;
    if(parent==NULL||parent->overlay!=NULL||!layout_set_overlay(parent,&view->l)){
        return 0;
    }
    layout_input_blur();
    parent->enable=0;
    widget_sidebar_show_pane(view,0);
    return 1;
}

static void widget_sidebar_overlay_leave(widget_sidebar_t *view){
    if(!widget_sidebar_overlay_active(view)){
        return;
    }
    widget_sidebar_show_pane(view,1);
    layout_t *parent=(layout_t *)view->l.parent;
    layout_set_overlay(parent,NULL);
}

static void widget_sidebar_animation(void *p,uint64_t elapsed){
    widget_sidebar_t *view=p;
    float target=widget_sidebar_target_progress(view);
    float step=view->animation_time?(float)elapsed/(float)view->animation_time:1.0f;
    view->expand_progress=view->expand_from_progress+(target-view->expand_from_progress)*step;
    if(elapsed>=view->animation_time||view->expand_progress==target){
        view->expand_progress=target;
        view->animating=0;
        layout_set_animation(&view->l,0);
    }
}

static void widget_sidebar_update(void *p){
    widget_sidebar_t *view=p;
    layout_update(&view->l);
    /* 禁用收展后没有退出覆盖层的按钮，窄窗口必须保留页面入口。 */
    if(!view->collapsible&&widget_sidebar_narrow(view)){
        view->collapsed=1;
    }
    if(!view->animating){
        view->expand_progress=widget_sidebar_target_progress(view);
    }
    if(widget_sidebar_narrow(view)){
        if(!view->collapsed){
            if(!widget_sidebar_overlay_active(view)&&!widget_sidebar_overlay_enter(view)){
                /* 父布局已有其他覆盖层时不能抢占输入，退回紧凑栏。 */
                view->collapsed=1;
                view->animating=0;
                view->expand_progress=0.0f;
                layout_set_animation(&view->l,0);
            }
        }else if(widget_sidebar_overlay_active(view)&&!view->animating){
            widget_sidebar_overlay_leave(view);
        }
    }else if(widget_sidebar_overlay_active(view)){
        widget_sidebar_overlay_leave(view);
    }
    widget_sidebar_apply_width(view);
}

static SDL_FRect widget_sidebar_row_box(const widget_sidebar_t *view,size_t item){
    float left=widget_sidebar_snap_pixel(view->l.x+WIDGET_SIDEBAR_INSET);
    float right=widget_sidebar_snap_pixel(view->l.x+view->sidebar_width-WIDGET_SIDEBAR_INSET);
    return (SDL_FRect){
        .x=left,
        .y=widget_sidebar_snap_pixel(view->l.y+WIDGET_SIDEBAR_ROW_TOP+item*WIDGET_SIDEBAR_ROW_STEP),
        .w=right-left,
        .h=widget_sidebar_snap_size(WIDGET_SIDEBAR_ROW_HEIGHT)
    };
}

static void widget_sidebar_fill_box(float x,float y,float width,float height,uint32_t color){
    float left=widget_sidebar_snap_pixel(x);
    float top=widget_sidebar_snap_pixel(y);
    float right=widget_sidebar_snap_pixel(x+width);
    float bottom=widget_sidebar_snap_pixel(y+height);
    layout_rect_t box={.l={.x=left,.y=top,.width=right-left,.height=bottom-top},.color=color};
    layout_rect_draw(&box);
}

static void widget_fill_round(SDL_FRect box,float radius,uint32_t color){
    draft_rrect_t draft={
        .x=box.x,.y=box.y,.width=box.w,.height=box.h,.r=radius,.color=color
    };
    draft_draw_rrect(&draft);
}

static void widget_sidebar_draw_text(draft_text_t *label,float x,float center_y,uint32_t color,uint8_t alpha){
    if(alpha==0){
        return;
    }
    if(label->color!=color){
        label->color=color;
        draft_text_clear(label);
    }
    if(label->cache==NULL&&label->context[0]!='\0'){
        draft_text_rebuild_cache(label);
    }
    if(label->cache==NULL){
        return;
    }
    label->x=x;
    label->y=center_y-label->height/2.0f;
    SDL_SetTextureAlphaMod(label->cache,alpha);
    draft_draw_text(label);
    SDL_SetTextureAlphaMod(label->cache,255);
}

static void widget_sidebar_tint_icon(SDL_Texture *icon,uint32_t color){
    if(icon==NULL){
        return;
    }
    SDL_SetTextureColorMod(icon,
        (uint8_t)((color>>24)&0xFF),
        (uint8_t)((color>>16)&0xFF),
        (uint8_t)((color>>8)&0xFF));
    SDL_SetTextureAlphaMod(icon,(uint8_t)(color&0xFF));
}

static void widget_sidebar_toggle(int status,void *data){
    widget_sidebar_t *view=data;
    if(status==BUTTON_STATUS_TRIGGER){
        widget_sidebar_set_collapsed(view,!view->collapsed,1);
    }
}

static SDL_Texture *widget_sidebar_toggle_texture(int compact){
    return theme_obtain_icon(compact?"sidebar_expand":"sidebar_collapse",WIDGET_SIDEBAR_ICON_SIZE);
}

static draft_texture_t *widget_sidebar_toggle_icon(int compact){
    return draft_create_texture(
        ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,widget_sidebar_toggle_texture(compact),
        WIDGET_SIDEBAR_ICON_SIZE,WIDGET_SIDEBAR_ICON_SIZE
    );
}

static void widget_sidebar_draw(void *p){
    widget_sidebar_t *view=p;
    SDL_Renderer *target=sdlgui_get_renderer();
    uint32_t divider=theme_get_color("divider");
    uint32_t hover=theme_color_or("sidebar.hover",theme_get_color("button.highlight"));
    uint32_t selected=theme_color_or("sidebar.selected",
        theme_color_or("selector.selected",theme_get_color("button.confirm")));
    uint32_t text=theme_get_text_color(TEXT_CONTEXT);
    view->toggle->label->tex=widget_sidebar_toggle_texture(view->compact);
    float seam=widget_sidebar_snap_pixel(view->l.x+view->sidebar_width);
    uint8_t label_alpha=widget_sidebar_label_alpha(view);

    /* 宽度动画期间把文字和图标裁在侧栏内，避免收缩时画到内容区。 */
    SDL_Rect old_clip={0,0,0,0};
    int had_clip=SDL_RenderClipEnabled(target)?1:0;
    if(had_clip){
        SDL_GetRenderClipRect(target,&old_clip);
    }
    SDL_Rect clip={
        .x=(int)SDL_floorf(view->l.x),
        .y=(int)SDL_floorf(view->l.y),
        .w=(int)SDL_ceilf(view->l.x+view->sidebar_width)-(int)SDL_floorf(view->l.x),
        .h=(int)SDL_ceilf(view->l.y+view->l.height)-(int)SDL_floorf(view->l.y)
    };
    SDL_SetRenderClipRect(target,&clip);

    widget_sidebar_fill_box(view->l.x,view->l.y,view->sidebar_width,view->l.height,theme_get_color("color.0"));
    widget_sidebar_fill_box(seam-1.0f,view->l.y,1.0f,view->l.height,divider);

    if(label_alpha>0){
        widget_sidebar_draw_text(view->brand,view->l.x+16.0f,view->l.y+28.0f,
            theme_get_text_color(TEXT_TITLE),label_alpha);
    }

    for(size_t item=0;item<view->count;item++){
        SDL_FRect box=widget_sidebar_row_box(view,item);
        float center_y=box.y+box.h/2.0f;
        int is_selected=view->tabs->now_page==item;
        if(is_selected){
            widget_fill_round(box,5.0f,selected);
        }else if(view->hover==item){
            widget_fill_round(box,5.0f,hover);
        }

        draft_icon_text_t *entry=view->items[item].draft;
        if(entry!=NULL){
            uint32_t item_text=is_selected?
                theme_color_or("sidebar.selected_text",0xFCFCFCFF):text;
            entry->icon=theme_obtain_icon(view->items[item].icon,WIDGET_SIDEBAR_ICON_SIZE);
            if(is_selected){
                widget_sidebar_tint_icon(entry->icon,item_text);
            }
            if(entry->text.color!=item_text){
                entry->text.color=item_text;
                draft_text_clear(&entry->text);
            }
            /* 图标固定在紧凑栏的居中位置；展开时只改变裁剪宽度和文字透明度。
             * 像素对齐交给 draft_draw_icon_text()，避免此处先取整造成纵向跳动。 */
            float icon_x=(WIDGET_SIDEBAR_COMPACT_WIDTH-WIDGET_SIDEBAR_ICON_SIZE)/2.0f-WIDGET_SIDEBAR_INSET;
            entry->x=box.x+icon_x;
            entry->y=center_y-entry->height/2.0f;
            entry->show_text=label_alpha>0;
            entry->text_alpha=label_alpha;
            draft_draw_icon_text(entry);
        }
    }

    SDL_SetRenderClipRect(target,had_clip?&old_clip:NULL);
}

static int widget_sidebar_contains(const widget_sidebar_t *view,SDL_FPoint point){
    SDL_FRect box={.x=view->l.x,.y=view->l.y,.w=view->sidebar_width,.h=view->l.height};
    return SDL_PointInRectFloat(&point,&box);
}

static size_t widget_sidebar_hit(const widget_sidebar_t *view,SDL_FPoint point){
    if(!widget_sidebar_contains(view,point)){
        return WIDGET_SIDEBAR_NONE;
    }
    layout_t *button=layout_base(view->toggle);
    SDL_FRect toggle={.x=button->x,.y=button->y,.w=button->width,.h=button->height};
    if(view->collapsible&&SDL_PointInRectFloat(&point,&toggle)){
        return WIDGET_SIDEBAR_TOGGLE;
    }
    for(size_t item=0;item<view->count;item++){
        SDL_FRect row=widget_sidebar_row_box(view,item);
        if(SDL_PointInRectFloat(&point,&row)){
            return item;
        }
    }
    return WIDGET_SIDEBAR_NONE;
}

static int widget_sidebar_blank_toggle(const widget_sidebar_t *view,SDL_FPoint point){
    return view->collapsible&&view->compact&&widget_sidebar_narrow(view)&&widget_sidebar_contains(view,point);
}

static void widget_sidebar_set_hover(widget_sidebar_t *view,size_t target){
    view->hover=target;
    widget_button_icon_status(target==WIDGET_SIDEBAR_TOGGLE?BUTTON_STATUS_HOVER:BUTTON_STATUS_OUT,view->toggle);
}

int widget_sidebar_handle_event(widget_sidebar_t *view,const SDL_Event *event){
    SDL_Window *window=sdlgui_get_window();
    if(view==NULL||event==NULL||window==NULL||SDL_GetWindowFromEvent(event)!=window||
       !view->l.enable||!view->l.active){
        return 0;
    }

    SDL_Event local;
    if(sdlgui_current->state->no_decoration){
        local=*event;
        SDL_ConvertEventToRenderCoordinates(sdlgui_current->renderer,&local);
        event=&local;
    }
    if(event->type==SDL_EVENT_WINDOW_FOCUS_LOST){
        view->owns_press=0;
        view->pressed=WIDGET_SIDEBAR_NONE;
        widget_sidebar_set_hover(view,WIDGET_SIDEBAR_NONE);
    }else if(event->type==SDL_EVENT_WINDOW_MOUSE_LEAVE){
        widget_sidebar_set_hover(view,WIDGET_SIDEBAR_NONE);
    }else if(event->type==SDL_EVENT_MOUSE_MOTION){
        widget_sidebar_set_hover(view,widget_sidebar_hit(view,(SDL_FPoint){.x=event->motion.x,.y=event->motion.y}));
    }else if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||event->type==SDL_EVENT_MOUSE_BUTTON_UP){
        if(event->button.button!=SDL_BUTTON_LEFT){
            return 0;
        }
        SDL_FPoint point={.x=event->button.x,.y=event->button.y};
        size_t target=widget_sidebar_hit(view,point);
        if(target==WIDGET_SIDEBAR_NONE&&widget_sidebar_blank_toggle(view,point)){
            target=WIDGET_SIDEBAR_TOGGLE;
        }
        if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN&&target!=WIDGET_SIDEBAR_NONE){
            sdlgui_set_mouse_pos(point.x,point.y);
            layout_input_blur();
            view->owns_press=1;
            view->pressed=target;
            widget_sidebar_set_hover(view,target);
            return 1;
        }
        if(event->type==SDL_EVENT_MOUSE_BUTTON_UP&&view->owns_press){
            size_t pressed=view->pressed;
            view->owns_press=0;
            view->pressed=WIDGET_SIDEBAR_NONE;
            sdlgui_set_mouse_pos(point.x,point.y);
            if(pressed==target&&target==WIDGET_SIDEBAR_TOGGLE){
                widget_button_icon_status(BUTTON_STATUS_TRIGGER,view->toggle);
            }else if(pressed==target&&target<view->count){
                widget_tabs_select(view->tabs,target);
            }
            widget_sidebar_set_hover(view,widget_sidebar_hit(view,point));
            return 1;
        }
    }
    return 0;
}

static void widget_free_text(draft_text_t *text){
    if(text!=NULL){
        draft_text_clear(text);
        SDL_free(text->context);
        free(text);
    }
}

static void widget_sidebar_free_items(widget_sidebar_entry_t *entries,size_t count){
    for(size_t i=0;i<count;i++){
        draft_icon_text_clear(entries[i].draft);
        free(entries[i].draft);
        SDL_free(entries[i].icon);
    }
    free(entries);
}

static int widget_sidebar_copy_items(widget_sidebar_entry_t *entries,const widget_sidebar_item_t *items,size_t count){
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        return 0;
    }
    for(size_t i=0;i<count;i++){
        if(items[i].icon!=NULL){
            entries[i].icon=SDL_strdup(items[i].icon);
            if(entries[i].icon==NULL){
                return 0;
            }
        }
        entries[i].draft=draft_create_icon_text(
            ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            theme_obtain_icon(items[i].icon,WIDGET_SIDEBAR_ICON_SIZE),WIDGET_SIDEBAR_ICON_SIZE,WIDGET_SIDEBAR_ICON_GAP,
            font,items[i].text,theme_get_text_color(TEXT_CONTEXT)
        );
        if(entries[i].draft==NULL){
            return 0;
        }
    }
    return 1;
}

static int widget_sidebar_same_item(const widget_sidebar_entry_t *a,const widget_sidebar_entry_t *b){
    return SDL_strcmp(a->draft->text.context,b->draft->text.context)==0&&
        (a->icon==b->icon||(a->icon&&b->icon&&SDL_strcmp(a->icon,b->icon)==0));
}

/* 先准备新条目和页面映射，所有分配成功后再转移所有权。单项操作按索引
 * 移动页面；整体替换时先匹配原项，再把同位置未匹配的条目视为改名。 */
static int widget_sidebar_replace(widget_sidebar_t *view,size_t index,size_t removed,
    const widget_sidebar_item_t *items,size_t added,int reorder){
    if(view==NULL||view->l.window_id!=layout_base(sdlgui_window_current())->window_id||
        index>view->count||removed>view->count-index||(added&&!items)||
        added>SIZE_MAX/sizeof(widget_sidebar_entry_t)-(view->count-removed)){
        return 0;
    }
    size_t count=view->count-removed+added;
    widget_tabs_t *tabs=view->tabs;
    widget_sidebar_entry_t *entries=count?calloc(count,sizeof(*entries)):NULL;
    layout_t **pages=count?calloc(count,sizeof(*pages)):NULL;
    size_t *source=count?malloc(count*sizeof(*source)):NULL;
    uint8_t *used=reorder&&view->count?calloc(view->count,1):NULL;
    /* 显式指定的页面优先，防止同名项抢占或重复接管同一布局。 */
    int valid=1;
    if(pages&&source){
        for(size_t i=0;i<added;i++){
            layout_t *page=items[i].layout;
            if(!page){
                continue;
            }
            source[index+i]=WIDGET_SIDEBAR_NONE;
            for(size_t j=0;j<i;j++){
                if(items[j].layout==page){
                    valid=0;
                }
            }
            for(size_t j=0;j<tabs->page_count;j++){
                if(tabs->pages[j]==page){
                    source[index+i]=j;
                    if(!reorder&&j!=index+i){
                        valid=0;
                    }else if(used&&j<view->count){
                        used[j]=1;
                    }
                }
            }
            pages[index+i]=page;
        }
    }
    if(!valid||(count&&(!entries||!pages||!source))||(reorder&&view->count&&!used)||
        (added&&!widget_sidebar_copy_items(entries+index,items,added))||
        !layout_attach_batch(&tabs->l,pages,count)){
        if(entries){
            widget_sidebar_free_items(entries,count);
        }
        free(pages);
        free(source);
        free(used);
        return 0;
    }

    for(size_t i=0;i<count;i++){
        if(i<index){
            source[i]=i;
        }else if(i>=index+added){
            source[i]=i-added+removed;
        }else if(pages[i]){
            continue;
        }else if(!reorder){
            source[i]=i-index<removed?i:WIDGET_SIDEBAR_NONE;
        }else{
            source[i]=WIDGET_SIDEBAR_NONE;
            for(size_t j=0;j<view->count;j++){
                if(!used[j]&&widget_sidebar_same_item(&entries[i],&view->items[j])){
                    source[i]=j;
                    used[j]=1;
                    break;
                }
            }
        }
    }

    size_t selected=count?SDL_min(tabs->now_page,count-1):0;
    int retained=0;
    for(size_t i=0;i<count;i++){
        size_t old=source[i];
        if(reorder&&!pages[i]&&old==WIDGET_SIDEBAR_NONE&&i<view->count&&!used[i]){
            old=i;
        }
        if(old==WIDGET_SIDEBAR_NONE){
            continue;
        }
        if(entries[i].draft==NULL){
            entries[i]=view->items[old];
            view->items[old]=(widget_sidebar_entry_t){0};
        }
        if(old<tabs->page_count){
            pages[i]=tabs->pages[old];
            tabs->pages[old]=NULL;
        }
        if(old==tabs->now_page){
            retained=1;
            selected=i;
        }
    }
    free(source);
    free(used);

    /* 删除当前页时优先选择其后的有效页面，跳过尚未挂接内容的空槽。 */
    if(!retained&&count&&!pages[selected]){
        size_t next=selected;
        while(next<count&&!pages[next]){
            next++;
        }
        if(next<count){
            selected=next;
        }else{
            while(next>0&&!pages[next-1]){
                next--;
            }
            if(next){
                selected=next-1;
            }
        }
    }

    layout_t **old_pages=tabs->pages;
    size_t old_count=tabs->page_count;
    widget_sidebar_free_items(view->items,view->count);
    view->items=entries;
    view->count=count;
    tabs->pages=pages;
    tabs->page_count=count;
    view->owns_press=0;
    view->pressed=WIDGET_SIDEBAR_NONE;
    widget_sidebar_set_hover(view,WIDGET_SIDEBAR_NONE);
    widget_tabs_show_page(tabs,selected);
    widget_sidebar_update(view);
    widget_tabs_update(tabs);
    for(size_t i=old_count;i>0;i--){
        layout_t *page=old_pages[i-1];
        if(page!=NULL){
            layout_detach(page);
            layout_delete(page);
        }
    }
    free(old_pages);
    return 1;
}

int widget_sidebar_set_items(widget_sidebar_t *sidebar,const widget_sidebar_item_t *items,size_t count){
    return sidebar&&widget_sidebar_replace(sidebar,0,sidebar->count,items,count,1);
}

int widget_sidebar_set_item(widget_sidebar_t *sidebar,size_t index,const widget_sidebar_item_t *item){
    return widget_sidebar_replace(sidebar,index,1,item,1,0);
}

int widget_sidebar_add_item(widget_sidebar_t *sidebar,const widget_sidebar_item_t *item){
    return sidebar&&widget_sidebar_replace(sidebar,sidebar->count,0,item,1,0);
}

int widget_sidebar_remove_item(widget_sidebar_t *sidebar,size_t index){
    return widget_sidebar_replace(sidebar,index,1,NULL,0,0);
}

static void widget_sidebar_clear(void *p){
    widget_sidebar_t *view=p;
    draft_texture_clear(view->alternate_icon);
    free(view->alternate_icon);
    widget_free_text(view->brand);
    widget_sidebar_free_items(view->items,view->count);
}

static draft_text_t *widget_sidebar_create_text(TTF_Font *font,const char *text,float width,uint32_t color){
    char *copy=SDL_strdup(text!=NULL?text:"");
    if(copy==NULL){
        return NULL;
    }
    draft_text_t *label=draft_create_text(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,font,copy,width,0.0f,color);
    if(label==NULL){
        SDL_free(copy);
    }
    return label;
}

static int widget_sidebar_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_sidebar_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_sidebar_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_sidebar_clear(p);return 0;
    case LAYOUT_EV_ANIMATE:
        widget_sidebar_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_sidebar_type[]={WIDGET_SIDEBAR,LAYOUT_DEFAULT,TYPE_END};

widget_sidebar_t *widget_sidebar_create(layout_t *parent,align_pos_t align_pos,align_size_t align_size,float content_min_width,
    const char *title,const widget_sidebar_item_t *items,size_t count){
    if(parent==NULL||(count&&!items)||count>SIZE_MAX/sizeof(widget_sidebar_entry_t)){
        return NULL;
    }
    TTF_Font *title_font=theme_obtain_font(theme_get_font(TEXT_SUBTITLE),theme_get_text_size(TEXT_SUBTITLE));
    if(title_font==NULL){
        return NULL;
    }

    widget_sidebar_t *view=layout_create_typed(widget_sidebar_type,sizeof(*view),parent,parent->width,parent->height,
        widget_sidebar_event,align_pos,align_size);
    if(view==NULL){
        return NULL;
    }

    view->content_min_width=SDL_max(0.0f,content_min_width);
    view->preferred_width=theme_get_size("sidebar.width");
    view->animation_time=theme_get_time("sidebar.animation_time");
    view->collapsible=1;
    view->collapsed=widget_sidebar_narrow(view)?1u:0u;
    view->hover=WIDGET_SIDEBAR_NONE;
    view->pressed=WIDGET_SIDEBAR_NONE;
    view->tabs=widget_tabs_create(&view->l,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,NULL,NULL);
    view->brand=widget_sidebar_create_text(title_font,title,WIDGET_SIDEBAR_MIN_WIDTH-62.0f,
        theme_get_text_color(TEXT_TITLE));
    if(view->tabs==NULL||view->brand==NULL){
        goto fail;
    }

    draft_texture_t *icon_draft=widget_sidebar_toggle_icon(0);
    view->toggle=widget_button_icon_create(
        view,widget_sidebar_snap_size(32.0f),ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        icon_draft,widget_sidebar_toggle,view
    );
    if(view->toggle==NULL){
        draft_texture_clear(icon_draft);
        free(icon_draft);
        goto fail;
    }
    /* 侧栏统一捕获按下和释放，避免布局鼠标遍历重复触发。 */
    layout_base(view->toggle)->active=0;
    view->alternate_icon=widget_sidebar_toggle_icon(1);
    if(view->alternate_icon==NULL){
        goto fail;
    }
    view->alternate_icon->parent=(sublayout_t *)view->toggle;

    if(!widget_sidebar_set_items(view,items,count)){
        goto fail;
    }
    return view;

fail:
    layout_detach(&view->l);
    layout_delete(&view->l);
    return NULL;
}

widget_tabs_t *widget_sidebar_get_tabs(widget_sidebar_t *sidebar){
    return sidebar!=NULL?sidebar->tabs:NULL;
}

void widget_sidebar_set_collapsible(widget_sidebar_t *sidebar,int enabled){
    if(sidebar==NULL||sidebar->collapsible==(enabled!=0)){
        return;
    }
    sidebar->collapsible=enabled!=0;
    layout_base(sidebar->toggle)->enable=sidebar->collapsible;
    if(!enabled){
        if(sidebar->pressed==WIDGET_SIDEBAR_TOGGLE){
            sidebar->pressed=WIDGET_SIDEBAR_NONE;
            sidebar->owns_press=0;
        }
        if(sidebar->hover==WIDGET_SIDEBAR_TOGGLE){
            widget_sidebar_set_hover(sidebar,WIDGET_SIDEBAR_NONE);
        }
        sidebar->animating=0;
        layout_set_animation(&sidebar->l,0);
        widget_sidebar_update(sidebar);
        layout_update_sons((sublayout_t *)sidebar);
    }
}

void widget_sidebar_set_collapsed(widget_sidebar_t *sidebar,int collapsed,int animate){
    if(sidebar==NULL||!sidebar->collapsible){
        return;
    }
    int next=collapsed!=0;
    if(animate&&sidebar->animation_time>0){
        if(sidebar->collapsed==next){
            return;
        }
        sidebar->collapsed=next?1u:0u;
        sidebar->expand_from_progress=sidebar->expand_progress;
        sidebar->animating=1;
        layout_set_animation(&sidebar->l,1);
    }else{
        sidebar->collapsed=next?1u:0u;
        sidebar->animating=0;
        sidebar->expand_progress=sidebar->expand_from_progress=next?0.0f:1.0f;
        layout_set_animation(&sidebar->l,0);
    }
    widget_sidebar_update(sidebar);
    layout_update_sons((sublayout_t *)sidebar);
}


static void widget_progress_sync_animation(widget_progress_t *progress){
    int run=progress->busy&&progress->value>=1.0f&&progress->animation_time>0;
    /* 后台可能连续上报相同进度，避免每次都从头播放。 */
    if(run!=progress->l.animating){
        progress->phase=0.0f;
        layout_set_animation(&progress->l,run);
    }
}

static int widget_progress_arc(SDL_FPoint *points,int count,float cx,float cy,
    float radius,float from,float to){
    for(int i=0;i<=WIDGET_PROGRESS_ARC_SEGMENTS;i++){
        float angle=from+(to-from)*(float)i/WIDGET_PROGRESS_ARC_SEGMENTS;
        points[count++]=(SDL_FPoint){
            .x=cx+SDL_cosf(angle)*radius,
            .y=cy+SDL_sinf(angle)*radius
        };
    }
    return count;
}

/* 生成顺时针的圆角矩形轮廓，用于把斜条纹裁在进度条内部。 */
static int widget_progress_round_polygon(SDL_FRect box,float radius,SDL_FPoint *points){
    float max_r=SDL_min(box.w,box.h)*0.5f;
    float r=radius<0.0f?max_r:SDL_min(radius,max_r);
    if(r<=0.0f){
        points[0]=(SDL_FPoint){.x=box.x,.y=box.y};
        points[1]=(SDL_FPoint){.x=box.x+box.w,.y=box.y};
        points[2]=(SDL_FPoint){.x=box.x+box.w,.y=box.y+box.h};
        points[3]=(SDL_FPoint){.x=box.x,.y=box.y+box.h};
        return 4;
    }

    int count=0;
    count=widget_progress_arc(points,count,box.x+r,box.y+r,r,SDL_PI_F,SDL_PI_F*1.5f);
    count=widget_progress_arc(points,count,box.x+box.w-r,box.y+r,r,SDL_PI_F*1.5f,SDL_PI_F*2.0f);
    count=widget_progress_arc(points,count,box.x+box.w-r,box.y+box.h-r,r,0.0f,SDL_PI_F*0.5f);
    count=widget_progress_arc(points,count,box.x+r,box.y+box.h-r,r,SDL_PI_F*0.5f,SDL_PI_F);
    return count;
}

static float widget_progress_cross(SDL_FPoint a,SDL_FPoint b,SDL_FPoint p){
    return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
}

/* 凸多边形裁剪（Sutherland-Hodgman）；裁剪轮廓必须是顺时针。 */
static int widget_progress_clip_polygon(const SDL_FPoint *clip,int clip_count,
    const SDL_FPoint *subject,int subject_count,SDL_FPoint *output){
    SDL_FPoint current[WIDGET_PROGRESS_POLYGON_MAX];
    SDL_FPoint next[WIDGET_PROGRESS_POLYGON_MAX];
    int count=subject_count;
    for(int i=0;i<count;i++){
        current[i]=subject[i];
    }
    for(int i=0;i<clip_count&&count>0;i++){
        SDL_FPoint a=clip[i];
        SDL_FPoint b=clip[(i+1)%clip_count];
        int out=0;
        for(int j=0;j<count;j++){
            SDL_FPoint p=current[j];
            SDL_FPoint q=current[(j+1)%count];
            float cp=widget_progress_cross(a,b,p);
            float cq=widget_progress_cross(a,b,q);
            if(cp>=0.0f&&out<WIDGET_PROGRESS_POLYGON_MAX){
                next[out++]=p;
            }
            if(((cp>0.0f&&cq<0.0f)||(cp<0.0f&&cq>0.0f))&&out<WIDGET_PROGRESS_POLYGON_MAX){
                float t=cp/(cp-cq);
                next[out++]=(SDL_FPoint){
                    .x=p.x+(q.x-p.x)*t,
                    .y=p.y+(q.y-p.y)*t
                };
            }
        }
        count=out;
        for(int j=0;j<count;j++){
            current[j]=next[j];
        }
    }
    for(int i=0;i<count;i++){
        output[i]=current[i];
    }
    return count;
}

static void widget_progress_draw_busy(widget_progress_t *progress,SDL_FRect box){
    SDL_FPoint outline[WIDGET_PROGRESS_POLYGON_MAX];
    int outline_count=widget_progress_round_polygon(box,progress->radius,outline);
    if(outline_count<3){
        return;
    }

    /* 条纹约 45 度倾斜，亮暗各占一半周期；一个动画周期移动一个周期宽度。 */
    float stripe=SDL_max(box.h*0.5f,3.0f);
    float period=stripe*2.0f;
    float shift=progress->phase*period;
    float start=shift+SDL_floorf((box.x-stripe-shift)/period)*period;
    uint32_t fill=progress->fill_color;
    uint32_t contrast=(fill>>24)>200&&((fill>>16)&255)>200?0x000000FF:0xFFFFFFFF;
    uint32_t highlight=widget_color_interpolate(contrast,fill,0.35f);
    SDL_FColor color={
        .r=(float)((highlight>>24)&0xFF)/255.0f,
        .g=(float)((highlight>>16)&0xFF)/255.0f,
        .b=(float)((highlight>>8)&0xFF)/255.0f,
        .a=(float)(highlight&0xFF)/255.0f
    };
    SDL_Renderer *target=sdlgui_get_renderer();
    if(target==NULL){
        return;
    }
    SDL_SetRenderDrawBlendMode(target,SDL_BLENDMODE_BLEND);

    for(float u=start;u<box.x+box.w+box.h;u+=period){
        SDL_FPoint stripe_points[4]={
            {.x=u,.y=box.y},
            {.x=u+stripe,.y=box.y},
            {.x=u+stripe-box.h,.y=box.y+box.h},
            {.x=u-box.h,.y=box.y+box.h}
        };
        SDL_FPoint clipped[WIDGET_PROGRESS_POLYGON_MAX];
        int count=widget_progress_clip_polygon(outline,outline_count,stripe_points,4,clipped);
        if(count<3){
            continue;
        }

        SDL_Vertex vertices[WIDGET_PROGRESS_POLYGON_MAX];
        int indices[(WIDGET_PROGRESS_POLYGON_MAX-2)*3];
        for(int i=0;i<count;i++){
            vertices[i]=(SDL_Vertex){
                .position=clipped[i],
                .color=color,
                .tex_coord={.x=0.0f,.y=0.0f}
            };
        }
        for(int i=1;i<count-1;i++){
            indices[(i-1)*3]=0;
            indices[(i-1)*3+1]=i;
            indices[(i-1)*3+2]=i+1;
        }
        SDL_RenderGeometry(target,NULL,vertices,count,indices,(count-2)*3);
    }
}

static int widget_progress_event(void *p,layout_event_t ev,...){
    widget_progress_t *progress=p;
    layout_t *l=&progress->l;
    switch(ev){
    case LAYOUT_EV_ANIMATE:
        if(l->animating&&progress->animation_time>0){
            uint64_t elapsed=SDL_GetTicks()-l->animation_start;
            progress->phase=(float)(elapsed%progress->animation_time)/progress->animation_time;
        }
        return 0;
    case LAYOUT_EV_UPDATE:
        layout_update(p);
        return 0;
    case LAYOUT_EV_DRAW:{
        SDL_FRect box={.x=l->x,.y=l->y,.w=l->width,.h=l->height};
        widget_fill_round(box,progress->radius,progress->track_color);
        if(progress->value>0.0f){
            box.w*=progress->value;
            widget_fill_round(box,progress->radius,progress->fill_color);
            if(l->animating&&box.w>0.0f&&box.h>0.0f){
                widget_progress_draw_busy(progress,box);
            }
        }
        return 0;
    }
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

void widget_progress_set_value(widget_progress_t *progress,float value){
    if(progress!=NULL){
        progress->value=SDL_isnanf(value)?0.0f:SDL_clamp(value,0.0f,1.0f);
        widget_progress_sync_animation(progress);
    }
}

void widget_progress_set_busy(widget_progress_t *progress,int busy){
    if(progress!=NULL){
        progress->busy=busy!=0;
        widget_progress_sync_animation(progress);
    }
}

float widget_progress_get_value(const widget_progress_t *progress){
    return progress!=NULL?progress->value:0.0f;
}

const layout_type_t widget_progress_type[]={WIDGET_PROGRESS,LAYOUT_DEFAULT,TYPE_END};

widget_progress_t *widget_progress_create_raw(void *parent,float width,float height,
    align_pos_t align_pos,align_size_t align_size,float value,float radius,
    uint32_t track_color,uint32_t fill_color){
    widget_progress_t *progress=layout_create_typed(widget_progress_type,
        sizeof(*progress),parent,width,height,widget_progress_event,align_pos,align_size
    );
    if(progress==NULL){
        return NULL;
    }
    progress->animation_time=1400;
    progress->radius=radius;
    progress->track_color=track_color;
    progress->fill_color=fill_color;
    widget_progress_set_value(progress,value);
    return progress;
}

widget_progress_t *widget_progress_create(void *parent,float width,align_pos_t align_pos,
    align_size_t align_size,float value){
    widget_progress_t *progress=widget_progress_create_raw(
        parent,width,theme_get_size("progress.height"),align_pos,align_size,value,
        theme_get_size("progress.rrect"),theme_get_color("progress.track"),theme_get_color("progress.fill")
    );
    if(progress!=NULL){
        progress->animation_time=theme_get_time("progress.animation_time");
    }
    return progress;
}

static void widget_slider_update(void *p);
static void widget_slider_draw(void *p);
static void widget_slider_mouse(void *p);
static void widget_slider_clear(void *p);

static float widget_slider_view_size(const widget_slider_t *slider){
    return slider->direction?slider->l.width:slider->l.height;
}

static float widget_slider_content_size(const widget_slider_t *slider){
    float view=widget_slider_view_size(slider);
    return slider->all_height>view?slider->all_height:view;
}

static int widget_slider_can_scroll(const widget_slider_t *slider){
    return slider->all_height>widget_slider_view_size(slider);
}

static float widget_slider_thumb_size(const widget_slider_t *slider){
    float view=widget_slider_view_size(slider);
    float content=widget_slider_content_size(slider);
    if(view<=0.0f){
        return 0.0f;
    }
    if(content<=view){
        return view;
    }

    float thumb=view*view/content;
    if(thumb<slider->least_height){
        thumb=slider->least_height;
    }
    return thumb>view?view:thumb;
}

static float widget_slider_max_offset(const widget_slider_t *slider){
    float view=widget_slider_view_size(slider);
    float content=widget_slider_content_size(slider);
    return content>view?content-view:0.0f;
}

static void widget_slider_clamp_offset(widget_slider_t *slider){
    float max=widget_slider_max_offset(slider);
    if(slider->offset<0.0f){
        slider->offset=0.0f;
    }else if(slider->offset>max){
        slider->offset=max;
    }
}

static void widget_slider_animation(void *p,uint64_t elapsed){
    widget_slider_t *slider=p;
    float mouse_x=sdlgui_get_mouse_x();
    float mouse_y=sdlgui_get_mouse_y();
    int inside=mouse_x>=slider->l.x&&mouse_x<=slider->l.x+slider->l.width
            && mouse_y>=slider->l.y&&mouse_y<=slider->l.y+slider->l.height;
    if(slider->dragging||inside){
        layout_set_animation(&slider->l,1);
        elapsed=0;
    }

    uint32_t base=theme_get_color(slider->dragging?"slider.highlight":"slider.normal");
    if(slider->lasting_time==0||elapsed<=slider->lasting_time){
        slider->slider->color=base;
    }else{
        slider->slider->color=widget_color_gradient(0,base,elapsed-slider->lasting_time,slider->slider_animation_time);
    }
}

static void widget_slider_update(void *p){
    widget_slider_t *slider=p;
    if(slider==NULL){
        return;
    }

    layout_update(&slider->l);
    if(slider->slider==NULL){
        return;
    }

    if(!widget_slider_can_scroll(slider)){
        slider->offset=0.0f;
        slider->dragging=0;
        layout_set_animation(&slider->l,1);
        slider->slider->color=0;
        return;
    }

    float view=widget_slider_view_size(slider);
    float thumb=widget_slider_thumb_size(slider);
    float max_offset=widget_slider_max_offset(slider);
    widget_slider_clamp_offset(slider);

    if((slider->slider->color&0xFF)==0){
        return;
    }

    float travel=view-thumb;
    float position=max_offset>0.0f?slider->offset/max_offset*travel:0.0f;

    if(slider->direction){
        slider->slider->x=slider->l.x+position;
        slider->slider->y=slider->l.y;
        slider->slider->width=thumb;
        slider->slider->height=slider->l.height;
    }else{
        slider->slider->x=slider->l.x;
        slider->slider->y=slider->l.y+position;
        slider->slider->width=slider->l.width;
        slider->slider->height=thumb;
    }

    float r=theme_get_size("slider.rrect");
    float limit=(slider->slider->width<slider->slider->height
                ?slider->slider->width:slider->slider->height)/2.0f;
    if(r<0.0f||r>limit){
        r=limit;
    }
    slider->slider->r=r;
    slider->slider->auto_radius=0;
    slider->slider->border_color=0;
}

static void widget_slider_draw(void *p){
    widget_slider_t *slider=p;
    if(slider==NULL||slider->slider==NULL||(slider->slider->color&0xFF)==0){
        return;
    }
    draft_draw_rrect(slider->slider);
}

static void widget_slider_clear(void *p){
    widget_slider_t *slider=p;
    if(slider==NULL){
        return;
    }
    free(slider->slider);
    slider->slider=NULL;
}

void widget_slider_set(widget_slider_t *slider,float offset){
    if(slider==NULL){
        return;
    }
    slider->offset=offset;
    widget_slider_clamp_offset(slider);
    widget_slider_update(slider);
}

float widget_slider_get(const widget_slider_t *slider){
    return slider!=NULL?slider->offset:0.0f;
}

static int widget_slider_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_slider_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_slider_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_slider_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: widget_slider_mouse(p);return 0;
    case LAYOUT_EV_ANIMATE:
        widget_slider_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_slider_type[]={WIDGET_SLIDER,LAYOUT_DEFAULT,TYPE_END};

widget_slider_t *widget_slider_create(void *parent,align_pos_t align_pos,align_size_t align_size,align_pos_t slider_pos,align_size_t slider_size,
    float all_height,int direction,widget_slider_callback_func callback,void *data){
    (void)slider_pos;
    (void)slider_size;

    layout_t *p=parent!=NULL?parent:layout_root_get();
    float thickness=theme_get_size("slider.width");
    if(thickness<=0.0f){
        thickness=8.0f;
    }

    float width=direction?p->width:thickness;
    float height=direction?thickness:p->height;

    widget_slider_t *slider=layout_create_typed(widget_slider_type,
        sizeof(widget_slider_t),
        p,
        width,
        height,
        widget_slider_event,
        align_pos,align_size
    );
    if(slider==NULL){
        return NULL;
    }

    slider->all_height=all_height;
    slider->least_height=theme_get_size("slider.least_height");
    slider->slider_animation_time=theme_get_time("slider.animation_time");
    slider->lasting_time=0;
    slider->offset=0.0f;
    slider->direction=direction?1u:0u;
    slider->dragging=0;
    slider->last_left=0;
    slider->callback=callback;
    slider->data=data;

    float thumb=widget_slider_thumb_size(slider);
    slider->slider=draft_create_rrect(
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        direction?thumb:thickness,
        direction?thickness:thumb,
        theme_get_size("slider.rrect"),
        theme_get_color("slider.normal"),
        0
    );
    if(slider->slider==NULL){
        layout_detach(&slider->l);
        layout_delete(&slider->l);
        return NULL;
    }

    layout_set_animation(&slider->l,1);
    widget_slider_update(slider);
    return slider;
}

void widget_slider_mouse(void *p){
    widget_slider_t *slider=p;
    if(slider==NULL){
        return;
    }

    int pressed=sdlgui_get_mouse_left();
    if(!widget_slider_can_scroll(slider)){
        slider->dragging=0;
        slider->last_left=pressed?1u:0u;
        return;
    }

    float mouse_x=sdlgui_get_mouse_x();
    float mouse_y=sdlgui_get_mouse_y();
    int inside=mouse_x>=slider->l.x&&mouse_x<=slider->l.x+slider->l.width
            && mouse_y>=slider->l.y&&mouse_y<=slider->l.y+slider->l.height;

    if(pressed&&!slider->last_left&&inside){
        slider->dragging=1;
    }

    if(slider->dragging&&pressed){
        float view=widget_slider_view_size(slider);
        float thumb=widget_slider_thumb_size(slider);
        float max_offset=widget_slider_max_offset(slider);
        float travel=view-thumb;
        float axis=slider->direction?mouse_x:mouse_y;
        float start=slider->direction?slider->l.x:slider->l.y;
        float offset=0.0f;
        if(travel>0.0f&&max_offset>0.0f){
            float local=axis-start-thumb/2.0f;
            offset=local/travel*max_offset;
        }
        if(offset<0.0f){
            offset=0.0f;
        }else if(offset>max_offset){
            offset=max_offset;
        }

        if(offset!=slider->offset){
            slider->offset=offset;
            widget_slider_update(slider);
            if(slider->callback!=NULL){
                slider->callback(slider->offset,slider->data);
            }
        }
    }

    if(!pressed){
        slider->dragging=0;
    }
    slider->last_left=pressed?1u:0u;
}

/* ---- 可选择的只读多行文本框 ---- */

static void widget_textbox_update(widget_textbox_t *box){
    layout_t *l=&box->l;
    layout_update(l);
    widget_slider_t *slider=box->slider;
    draft_text_t *text=&box->text;
    float padding=8.0f;
    slider->l.x=l->x+l->width-slider->l.width-3.0f;
    slider->l.y=l->y+padding;
    slider->l.height=SDL_max(0.0f,l->height-2*padding);
    text->x=l->x+padding;
    text->y=l->y+padding;
    /* 固定预留滑块位置，避免显示和隐藏滑块反复改变换行宽度。 */
    text->width_limit=SDL_max(0.0f,l->width-2*padding-slider->l.width);
    text->height_limit=slider->l.height;
    if(!text->context[0]||text->width_limit<1||!selection_view_measure(text)){
        text->height=0;
    }
    slider->all_height=text->height;
    widget_slider_clamp_offset(slider);
}

static int widget_textbox_event(void *p,layout_event_t ev,...){
    widget_textbox_t *box=p;
    switch(ev){
    case LAYOUT_EV_UPDATE:
        widget_textbox_update(box);
        return 0;
    case LAYOUT_EV_DRAW:
        draft_draw_rrect(box->background);
        if(box->text.height>0){
            selection_view_draw(&box->text,box->slider->offset);
        }
        return 0;
    case LAYOUT_EV_MOUSE_UPDATE:{
        float wheel=sdlgui_get_mouse_wheel_y();
        if(box->l.mouse_inside&&wheel!=0&&widget_slider_can_scroll(box->slider)){
            float old=box->slider->offset;
            widget_slider_set(box->slider,old-wheel*32.0f);
            if(box->slider->offset!=old){
                sdlgui_consume_wheel();
            }
        }
        return 0;
    }
    case LAYOUT_EV_CLEAR:
        draft_text_clear(&box->text);
        SDL_free(box->text.context);
        free(box->background);
        return 0;
    default:
        return LAYOUT_EVENT_UNHANDLED;
    }
}

int widget_textbox_set_text(widget_textbox_t *box,const char *text){
    if(!box){
        return 0;
    }
    char *copy=SDL_strdup(text?text:"");
    if(!copy){
        return 0;
    }
    draft_text_clear(&box->text);
    SDL_free(box->text.context);
    box->text.context=copy;
    box->slider->offset=0;
    widget_textbox_update(box);
    return 1;
}

const char *widget_textbox_text(const widget_textbox_t *box){
    return box?box->text.context:NULL;
}

int widget_textbox_selection_range(const widget_textbox_t *box,size_t *start,size_t *end){
    return box&&draft_text_selection_range(&box->text,start,end);
}

const layout_type_t widget_textbox_type[]={WIDGET_TEXTBOX,LAYOUT_DEFAULT,TYPE_END};

widget_textbox_t *widget_textbox_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,const char *text){
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(!font||w<=0||h<=0){
        return NULL;
    }
    widget_textbox_t *box=layout_create_typed(
        widget_textbox_type,sizeof(*box),parent?parent:layout_root_get(),
        w,h,widget_textbox_event,align_pos,align_size
    );
    if(!box){
        return NULL;
    }
    box->text=(draft_text_t){
        .type=draft_text_type,.parent=(sublayout_t *)box,.font=font,
        .can_enter=1,.selectable=1,.color=theme_get_text_color(TEXT_CONTEXT)
    };
    box->background=draft_create_rrect(
        ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,h,theme_get_size("button.rrect"),
        theme_get_color("color.1"),theme_color_or("button.border",theme_get_color("divider"))
    );
    box->slider=widget_slider_create(
        box,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0,0,NULL,NULL
    );
    if(!box->background||!box->slider||!widget_textbox_set_text(box,text)){
        layout_detach(&box->l);
        layout_delete(&box->l);
        return NULL;
    }
    box->background->parent=(sublayout_t *)box;
    return box;
}


/* ---- 设置行：左侧文字 + 右侧控件 ---- */

#define WIDGET_ITEM_SIDE_MARGIN 12.0f
#define WIDGET_ITEM_CONTROL_GAP 12.0f
#define WIDGET_ITEM_TEXT_GAP 2.0f
#define WIDGET_ITEM_ARROW_SIZE 16.0f

static float widget_item_theme_height(void){
    float height=theme_get_size("item.height");
    if(height<=0.0f){
        height=theme_get_size("button.height");
    }
    if(height<=0.0f){
        height=32.0f;
    }
    return height;
}

static float widget_item_parent_width(void *parent){
    layout_t *p=parent!=NULL?(layout_t *)parent:layout_root_get();
    return p!=NULL?p->width:0.0f;
}

typedef struct {
    layout_t l;
    draft_texture_t *texture;
}widget_item_icon_t;

static int widget_item_icon_event(void *p,layout_event_t ev,...){
    widget_item_icon_t *icon=p;
    switch(ev){
    case LAYOUT_EV_DRAW:
        if(icon!=NULL&&icon->texture!=NULL){
            icon->texture->x=icon->l.x;
            icon->texture->y=icon->l.y;
            draft_draw_texture(icon->texture);
        }
        return 0;
    case LAYOUT_EV_UPDATE:
        if(icon!=NULL){
            layout_update(&icon->l);
            if(icon->texture!=NULL){
                icon->texture->x=icon->l.x;
                icon->texture->y=icon->l.y;
            }
        }
        return 0;
    case LAYOUT_EV_CLEAR:
        if(icon!=NULL&&icon->texture!=NULL){
            draft_texture_clear(icon->texture);
            free(icon->texture);
            icon->texture=NULL;
        }
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_item_icon_type[]={WIDGET_ITEM_ICON,LAYOUT_DEFAULT,TYPE_END};

static layout_t *widget_item_icon_create(void *parent,const char *name,float size){
    widget_item_icon_t *icon=layout_create_typed(widget_item_icon_type,
        sizeof(*icon),parent,size,size,widget_item_icon_event,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    if(icon==NULL){
        return NULL;
    }
    SDL_Texture *texture=theme_obtain_icon(name,size);
    if(texture==NULL){
        layout_delete(&icon->l);
        return NULL;
    }
    icon->texture=draft_create_texture(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,texture,size,size);
    if(icon->texture==NULL){
        layout_delete(&icon->l);
        return NULL;
    }
    return &icon->l;
}

static float widget_item_text_limit(widget_item_t *item){
    if(item==NULL){
        return 1.0f;
    }

    float width=item->l.width-WIDGET_ITEM_SIDE_MARGIN*2.0f;
    if(item->widget!=NULL&&item->widget_width>0.0f){
        width-=WIDGET_ITEM_CONTROL_GAP+item->widget_width;
    }
    return width>1.0f?width:1.0f;
}

static void widget_item_clear_text_draft(widget_item_t *item){
    if(item->text_draft!=NULL){
        draft_texture_clear(item->text_draft);
        free(item->text_draft);
        item->text_draft=NULL;
    }
    item->text_limit=0.0f;
}

static int widget_item_rebuild_text(widget_item_t *item){
    if(item==NULL){
        return 0;
    }
    if(item->text==NULL||item->text[0]=='\0'){
        widget_item_clear_text_draft(item);
        return 1;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        return 0;
    }

    float limit=widget_item_text_limit(item);
    draft_texture_t *draft=draft_create_icon_with_text(
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        font,
        item->text,
        limit,
        0.0f,
        theme_get_text_color(TEXT_CONTEXT)
    );
    if(draft==NULL){
        return 0;
    }

    draft->parent=(sublayout_t *)&item->l;
    draft->align_pos=ALIGN_POS_FREE;
    draft->align_size=ALIGN_SIZE_FIXED;
    widget_item_clear_text_draft(item);
    item->text_draft=draft;
    item->text_limit=limit;
    return 1;
}

static void widget_item_clear_description(widget_item_t *item){
    if(item==NULL||item->description_label==NULL){
        return;
    }
    layout_detach(&item->description_label->l);
    layout_delete(&item->description_label->l);
    item->description_label=NULL;
}

static void widget_item_tab_button_callback(int status,void *data);

static int widget_item_rebuild_description(widget_item_t *item){
    widget_item_clear_description(item);
    if(item==NULL||item->description==NULL||item->description[0]=='\0'){
        return 1;
    }

    TTF_Font *font=theme_obtain_font(
        theme_get_font(TEXT_DESCRIPTION),theme_get_text_size(TEXT_DESCRIPTION));
    if(font==NULL){
        return 0;
    }
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    int line_height_px=TTF_GetFontHeight(font);
    float line_height=line_height_px>0?(float)line_height_px/scale:1.0f;

    layout_label_t *label=layout_label_create(
        (layout_t *)item,
        widget_item_text_limit(item),
        line_height,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,
        font,
        item->description,
        theme_get_text_color(TEXT_DESCRIPTION)
    );
    if(label==NULL){
        return 0;
    }
    label->fade_end=1;
    item->description_label=label;
    return 1;
}

static int widget_item_set_content(widget_item_t *item,const char *text,const char *description){
    if(item==NULL){
        return 0;
    }
    char *text_copy=NULL;
    if(text!=NULL&&text[0]!='\0'){
        text_copy=SDL_strdup(text);
        if(text_copy==NULL){
            return 0;
        }
    }
    char *description_copy=NULL;
    if(description!=NULL&&description[0]!='\0'){
        description_copy=SDL_strdup(description);
        if(description_copy==NULL){
            free(text_copy);
            return 0;
        }
    }
    free(item->text);
    free(item->description);
    item->text=text_copy;
    item->description=description_copy;
    if(!widget_item_rebuild_text(item)||!widget_item_rebuild_description(item)){
        return 0;
    }
    return 1;
}

static void widget_item_draw(void *p){
    widget_item_t *item=p;
    if(item==NULL){
        return;
    }
    if(item->background!=0&&sdlgui_current->renderer!=NULL){
        uint32_t color=item->background;
        SDL_FRect box={.x=item->l.x,.y=item->l.y,.w=item->l.width,.h=item->l.height};
        SDL_SetRenderDrawColor(sdlgui_current->renderer,
            (uint8_t)((color>>24)&0xFF),
            (uint8_t)((color>>16)&0xFF),
            (uint8_t)((color>>8)&0xFF),
            (uint8_t)(color&0xFF));
        SDL_RenderFillRect(sdlgui_current->renderer,&box);
    }
    if(item->text_draft!=NULL){
        draft_draw_texture(item->text_draft);
    }
}

static void widget_item_update(void *p){
    widget_item_t *item=p;
    if(item==NULL){
        return;
    }

    layout_update(&item->l);
    if(item->widget!=NULL){
        layout_t *control=item->widget;
        if(item->type==WIDGET_ITEM_BAR){
            float available=SDL_max(0.0f,item->l.width-2*WIDGET_ITEM_SIDE_MARGIN-WIDGET_ITEM_CONTROL_GAP);
            /* 保留期望宽度，窗口变宽后可恢复原来的行项布局。 */
            control->width=item->bar_width>0?SDL_min(available,item->bar_width):available*2/3;
            item->l.height=SDL_max(item->l.height,control->height);
        }
        layout_update(control);
        item->widget_width=control->width;
        item->widget_height=control->height;
    }else{
        item->widget_width=0.0f;
        item->widget_height=0.0f;
    }

    if(item->text!=NULL){
        float limit=widget_item_text_limit(item);
        if(SDL_fabsf(limit-item->text_limit)>0.5f){
            widget_item_rebuild_text(item);
        }
    }

    float limit=widget_item_text_limit(item);
    if(item->description_label!=NULL){
        item->description_label->l.width=limit;
    }

    float main_h=item->text_draft!=NULL?item->text_draft->height:0.0f;
    float desc_h=item->description_label!=NULL?item->description_label->l.height:0.0f;
    float gap=(main_h>0.0f&&desc_h>0.0f)?WIDGET_ITEM_TEXT_GAP:0.0f;
    float total=main_h+gap+desc_h;
    float top=item->l.y+(item->l.height-total)/2.0f;
    if(top<item->l.y){
        top=item->l.y;
    }

    if(item->text_draft!=NULL){
        item->text_draft->x=item->l.x+WIDGET_ITEM_SIDE_MARGIN;
        item->text_draft->y=top;
    }

    if(item->description_label!=NULL){
        layout_t *label=&item->description_label->l;
        label->x=item->l.x+WIDGET_ITEM_SIDE_MARGIN;
        label->y=top+main_h+gap;
    }

    if(item->widget!=NULL){
        layout_t *control=item->widget;
        control->x=item->l.x+item->l.width-WIDGET_ITEM_SIDE_MARGIN-item->widget_width;
        control->y=item->l.y+(item->l.height-item->widget_height)/2.0f;
    }
}

static void widget_item_clear(void *p){
    widget_item_t *item=p;
    if(item==NULL){
        return;
    }

    widget_item_clear_text_draft(item);
    free(item->text);
    item->text=NULL;
    free(item->description);
    item->description=NULL;
    item->description_label=NULL;
    item->widget=NULL;
    item->button=NULL;
}

static int widget_item_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_item_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_item_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_item_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_item_type[]={WIDGET_ITEM,LAYOUT_DEFAULT,TYPE_END};

widget_item_t *widget_item_create_raw(void *parent,float h,
    const char *text,const char *description,int type,void *widget){
    if(type==WIDGET_ITEM_BAR&&widget&&!layout_is(widget,WIDGET_CONTROL_BAR)){
        return NULL;
    }
    if(h<=0.0f){
        h=widget_item_theme_height();
    }
    float width=widget_item_parent_width(parent);

    widget_item_t *item=layout_create_typed(widget_item_type,
        sizeof(*item),
        parent,
        width,
        h,
        widget_item_event,
        ALIGN_POS(ALIGN_START,ALIGN_START,0,0),
        ALIGN_SIZE_FILL_WIDTH
    );
    if(item==NULL){
        return NULL;
    }

    item->type=type;
    item->text=NULL;
    item->description=NULL;

    if(widget!=NULL){
        if(!layout_attach((layout_t *)widget,(layout_t *)item)){
            layout_delete((layout_t *)item);
            return NULL;
        }
        ((layout_t *)widget)->align_pos=ALIGN_POS_FREE;
        ((layout_t *)widget)->align_size=ALIGN_SIZE_FIXED;
        item->widget=widget;
        item->widget_width=((layout_t *)widget)->width;
        item->widget_height=((layout_t *)widget)->height;
        if(type==WIDGET_ITEM_BAR){
            item->bar_width=item->widget_width;
        }
        if((type==WIDGET_ITEM_TAB||type==WIDGET_ITEM_BAR)&&layout_is(widget,WIDGET_CONTROL_BAR)){
            widget_control_bar_set_label_gap(widget,theme_get_size("item.bar.gap"));
            item->l.height=SDL_max(item->l.height,layout_base(widget)->height);
        }
    }

    if(type==WIDGET_ITEM_TAB){
        if(item->widget==NULL){
            item->widget=widget_item_icon_create(
                (layout_t *)item,"arrow",WIDGET_ITEM_ARROW_SIZE);
            if(item->widget==NULL){
                layout_delete((layout_t *)item);
                return NULL;
            }
            item->widget_width=((layout_t *)item->widget)->width;
            item->widget_height=((layout_t *)item->widget)->height;
        }
        item->button=layout_button_create_rect(
            (layout_t *)item,item->l.width,item->l.height,
            ALIGN_POS_CENTER,ALIGN_SIZE_FILL,
            widget_item_tab_button_callback,item);
        if(item->button==NULL){
            layout_delete((layout_t *)item);
            return NULL;
        }
    }

    if(!widget_item_set_content(item,text,description)){
        layout_delete((layout_t *)item);
        return NULL;
    }

    widget_item_update(item);
    return item;
}

static widget_item_t *widget_item_base(void *parent,const char *text,const char *description,int type){
    return widget_item_create_raw(
        parent,widget_item_theme_height(),text,description,type,NULL);
}

widget_item_t *widget_item_switch_create(void *parent,const char *text,const char *description,
    widget_switch_callback_func callback,void *data){
    widget_item_t *item=widget_item_base(parent,text,description,WIDGET_ITEM_SWITCH);
    if(item==NULL){
        return NULL;
    }

    widget_switch_t *sw=widget_switch_create(item,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,callback,data);
    if(sw==NULL){
        layout_delete((layout_t *)item);
        return NULL;
    }

    layout_base(sw)->align_pos=ALIGN_POS_FREE;
    layout_base(sw)->align_size=ALIGN_SIZE_FIXED;
    item->widget=sw;

    widget_item_update(item);
    return item;
}

widget_item_t *widget_item_bar_create(void *parent,const char *text,const char *description,
    float width,int n,int snap,widget_control_bar_map_func f,widget_control_bar_map_func g,
    widget_control_bar_callback_func callback,void *data){
    widget_item_t *item=widget_item_base(parent,text,description,WIDGET_ITEM_BAR);
    if(!item){
        return NULL;
    }
    item->bar_width=width;
    item->widget=widget_control_bar_create(item,width>0?width:item->l.width,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        n,snap,f,g,callback,data
    );
    if(!item->widget){
        layout_detach(&item->l);
        layout_delete(&item->l);
        return NULL;
    }
    widget_control_bar_set_label_gap(item->widget,theme_get_size("item.bar.gap"));
    widget_item_update(item);
    return item;
}

widget_item_t *widget_item_with_button_create(void *parent,const char *text,const char *description,
    const char *button,button_callback_func callback,void *data){
    float width=theme_get_size("switch.width");
    if(width<=0.0f){
        return NULL;
    }

    widget_item_t *item=widget_item_base(parent,text,description,WIDGET_ITEM_WITH_BUTTON);
    if(item==NULL){
        return NULL;
    }

    widget_button_t *btn=widget_button_create(item,width,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,button,callback,data);
    if(btn==NULL){
        layout_delete((layout_t *)item);
        return NULL;
    }

    layout_base(btn)->align_pos=ALIGN_POS_FREE;
    layout_base(btn)->align_size=ALIGN_SIZE_FIXED;
    item->widget=btn;

    widget_item_update(item);
    return item;
}

widget_item_t *widget_item_selector_create(void *parent,const char *text,const char *description,
    widget_selector_callback_func callback,void *data,...){
    float item_width=theme_get_size("selector.item_width");
    if(item_width<=0.0f){
        return NULL;
    }

    darray_t(const char *)items;
    da_init(&items);

    va_list arg;
    va_start(arg,data);
    const char *value=NULL;
    while((value=va_arg(arg,const char *))!=NULL){
        if(da_add(sizeof(value),&items,&value)!=0){
            da_clear(&items);
            va_end(arg);
            return NULL;
        }
    }
    va_end(arg);

    if(items.size==0){
        da_clear(&items);
        return NULL;
    }

    widget_item_t *item=widget_item_base(parent,text,description,WIDGET_ITEM_SELECTOR);
    if(item==NULL){
        da_clear(&items);
        return NULL;
    }

    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        da_clear(&items);
        layout_delete((layout_t *)item);
        return NULL;
    }

    float height=theme_get_size("button.height");
    int line_height=TTF_GetFontHeight(font);
    if(line_height>0&&height<(float)line_height){
        height=(float)line_height;
    }

    widget_selector_t *selector=widget_selector_create_raw(
        item,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        item_width,
        height,
        theme_get_size("selector.rrect"),
        font,
        items.arr,
        items.size,
        theme_color_or("selector.track",theme_get_color("switch.off")),
        theme_color_or("selector.selected",theme_get_color("switch.on")),
        theme_get_text_color(TEXT_CONTEXT),
        theme_get_time("switch.animation_time"),
        callback,
        data
    );
    da_clear(&items);
    if(selector==NULL){
        layout_delete((layout_t *)item);
        return NULL;
    }

    selector->l.l.align_pos=ALIGN_POS_FREE;
    selector->l.l.align_size=ALIGN_SIZE_FIXED;
    item->widget=selector;

    widget_item_update(item);
    return item;
}

static void widget_item_tab_button_callback(int status,void *data){
    widget_item_t *item=data;
    if(item==NULL||status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    if(item->callback!=NULL){
        item->callback(status,item->data);
    }
}

widget_item_t *widget_item_tab_create(void *parent,const char *text,const char *description,
    button_callback_func callback,void *data){
    widget_item_t *item=widget_item_base(parent,text,description,WIDGET_ITEM_TAB);
    if(item==NULL){
        return NULL;
    }
    item->callback=callback;
    item->data=data;

    widget_item_update(item);
    return item;
}

static int widget_item_list_event(void *p,layout_event_t ev,...){
    widget_item_list_t *list=p;
    switch(ev){
    case LAYOUT_EV_UPDATE:
        layout_update(&list->l);
        return 0;
    case LAYOUT_EV_CLEAR:
        if(list!=NULL){
            list->list=NULL;
            list->create_item=NULL;
            list->data=NULL;
        }
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_item_list_type[]={WIDGET_ITEM_LIST,LAYOUT_DEFAULT,TYPE_END};

widget_item_list_t *widget_item_list_create(void *parent,float width,float height,
    align_pos_t align_pos,align_size_t align_size,
    size_t count,widget_item_list_item_func create_item,void *data){
    if(width<=0.0f||height<=0.0f||(count>0&&create_item==NULL)){
        return NULL;
    }

    widget_item_list_t *list=layout_create_typed(widget_item_list_type,
        sizeof(*list),parent,width,height,widget_item_list_event,align_pos,align_size);
    if(list==NULL){
        return NULL;
    }
    list->count=count;
    list->create_item=create_item;
    list->data=data;

    list->list=layout_list_create(
        (layout_t *)list,width,height,
        ALIGN_POS(ALIGN_START,ALIGN_START,0.0f,0.0f),ALIGN_SIZE_FILL,
        0,NULL);
    if(list->list==NULL){
        layout_detach(&list->l);
        layout_delete(&list->l);
        return NULL;
    }

    for(size_t index=0;index<count;index++){
        widget_item_t *item=create_item(index,data);
        if(item==NULL){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Failed to create item %zu"),index);
            layout_detach(&list->l);
            layout_delete(&list->l);
            return NULL;
        }
        uint32_t fallback=(index%2)==0?theme_get_color("color.1"):theme_get_color("color.0");
        item->background=theme_get_color_at("item.background",index%2,fallback);
        if(!layout_list_add(list->list,&item->l)){
            layout_delete(&item->l);
            layout_detach(&list->l);
            layout_delete(&list->l);
            return NULL;
        }
    }
    return list;
}

layout_list_t *widget_item_list_get_list(widget_item_list_t *list){
    return list!=NULL?list->list:NULL;
}

/* ---- 弹出菜单 ---- */

static void widget_menu_sync(widget_menu_t *menu);

static void widget_menu_item_clear_data(widget_menu_item_t *item){
    if(item==NULL){
        return;
    }
    if(item->label!=NULL){
        draft_texture_clear(item->label);
        free(item->label);
        item->label=NULL;
    }
    free(item->highlight);
    item->highlight=NULL;
    free(item->text);
    item->text=NULL;
    item->callback=NULL;
    item->simple_callback=NULL;
    item->hover=0;
}

static void widget_menu_item_draw(void *p){
    layout_t *l=layout_base(p);
    widget_menu_item_t *item=p;
    if(item==NULL){
        return;
    }
    if(item->hover&&item->highlight!=NULL&&item->menu!=NULL&&item->menu->background!=NULL){
        item->highlight->rrect=item->menu->background;
        item->highlight->rect=(SDL_FRect){
            .x=l->x,
            .y=l->y,
            .w=l->width,
            .h=l->height
        };
        item->highlight->color=item->menu->highlight_color;
        draft_draw_rrect_part_fill(item->highlight);
    }
    if(item->label!=NULL){
        draft_draw_texture(item->label);
    }
}

static void widget_menu_item_update(void *p){
    layout_t *l=layout_base(p);
    widget_menu_item_t *item=p;
    if(item==NULL){
        return;
    }
    layout_update(l);
    if(item->label!=NULL){
        item->label->x=l->x+WIDGET_MENU_ITEM_PADDING;
        item->label->y=l->y+(l->height-item->label->height)/2.0f;
    }
}

static int widget_menu_item_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_menu_item_draw(p);return 0;
    case LAYOUT_EV_UPDATE: widget_menu_item_update(p);return 0;
    case LAYOUT_EV_CLEAR: widget_menu_item_clear_data(p);break;
    default: break;
    }
    return layout_button_event(p,ev);
}

static void widget_menu_item_button_callback(int status,void *data){
    widget_menu_item_t *item=data;
    if(item==NULL){
        return;
    }
    if(status==BUTTON_STATUS_HOVER){
        item->hover=1;
        return;
    }
    if(status==BUTTON_STATUS_OUT){
        item->hover=0;
        return;
    }
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    item->hover=0;

    widget_menu_t *menu=item->menu;
    button_callback_func callback=item->callback;
    void (*simple_callback)(void *)=item->simple_callback;
    void *callback_data=item->data;
    if(menu!=NULL&&menu->enabled){
        widget_menu_disable(menu);
    }
    if(callback!=NULL){
        callback(BUTTON_STATUS_TRIGGER,callback_data);
    }else if(simple_callback!=NULL){
        simple_callback(callback_data);
    }
}

const layout_type_t widget_menu_item_type[]={WIDGET_MENU_ITEM,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

static widget_menu_item_t *widget_menu_item_create(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data){
    if(menu==NULL||menu->font==NULL||text==NULL){
        return NULL;
    }
    widget_menu_item_t *item=layout_create_typed(widget_menu_item_type,
        sizeof(*item),NULL,1.0f,menu->item_height,
        widget_menu_item_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    if(item==NULL){
        return NULL;
    }
    item->menu=menu;
    item->callback=callback;
    item->data=data;
    item->text=SDL_strdup(text);
    if(item->text==NULL){
        layout_delete(layout_base(item));
        return NULL;
    }

    item->label=draft_create_icon_with_text(
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        menu->font,item->text,0.0f,0.0f,menu->text_color);
    if(item->label==NULL){
        layout_delete(layout_base(item));
        return NULL;
    }
    item->label->parent=(sublayout_t *)item;
    item->content_width=item->label->width;
    item->label->height=SDL_min(item->label->height,menu->item_height);

    item->highlight=draft_create_rrect_part(menu->background,(SDL_FRect){0,0,0,0});
    if(item->highlight==NULL){
        layout_delete(layout_base(item));
        return NULL;
    }
    item->highlight->parent=(sublayout_t *)item;

    bbox_t *bbox=bbox_create_default(
        bbox_check_rect,ALIGN_POS_CENTER,ALIGN_SIZE_FILL,1.0f,menu->item_height
    );
    if(!layout_button_init(&item->l,widget_menu_item_button_callback,item,bbox)){
        free(bbox);
        layout_delete(layout_base(item));
        return NULL;
    }
    layout_base(item)->width=item->content_width+WIDGET_MENU_ITEM_PADDING*2.0f;
    return item;
}

static void widget_menu_scroll_step(widget_menu_t *menu,float sign){
    if(menu==NULL||menu->list==NULL){
        return;
    }
    float view=menu->horizontal?menu->list->l.width:menu->list->l.height;
    float step=view*0.5f;
    if(step<menu->item_height){
        step=menu->item_height;
    }
    layout_list_slide(menu->list,sign*step);
    widget_menu_sync(menu);
}

static void widget_menu_left_callback(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        widget_menu_scroll_step(data,-1.0f);
    }
}

static void widget_menu_right_callback(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        widget_menu_scroll_step(data,1.0f);
    }
}

static void widget_menu_up_callback(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        widget_menu_scroll_step(data,-1.0f);
    }
}

static void widget_menu_down_callback(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        widget_menu_scroll_step(data,1.0f);
    }
}

static void widget_menu_place_arrow(draft_texture_t *icon,
    layout_button_t *button,float x,float y,float w,float h,int visible){
    if(button==NULL){
        return;
    }
    button->l.x=x;
    button->l.y=y;
    button->l.width=w;
    button->l.height=h;
    button->l.enable=visible?1u:0u;
    button->l.active=visible?1u:0u;
    if(icon!=NULL&&visible){
        icon->x=x+(w-icon->width)/2.0f;
        icon->y=y+(h-icon->height)/2.0f;
    }
}

/* 按内容重新计算菜单尺寸和项目大小；窄布局横向排列，宽布局纵向排列。 */
static void widget_menu_sync(widget_menu_t *menu){
    if(menu==NULL){
        return;
    }
    layout_update(&menu->l);
    if(menu->list==NULL){
        return;
    }

    int horizontal=layout_window_mode()==LAYOUT_WINDOW_NARROW;
    menu->horizontal=horizontal?1u:0u;
    menu->list->direction=horizontal?1u:0u;

    size_t count=menu->list->sons.size;
    float max_width=0.0f;
    float total_width=0.0f;
    for(size_t i=0;i<count;i++){
        widget_menu_item_t *item=(widget_menu_item_t *)menu->list->sons.arr[i];
        if(item==NULL){
            continue;
        }
        float item_width=item->content_width+WIDGET_MENU_ITEM_PADDING*2.0f;
        if(item_width>max_width){
            max_width=item_width;
        }
        total_width+=item_width;
    }
    float inner_width=horizontal?total_width:max_width;
    float inner_height=horizontal?menu->item_height:menu->item_height*(float)count;
    float width=inner_width+menu->padding*2.0f;
    float height=inner_height+menu->padding*2.0f;

    float root_width=layout_root_width();
    float root_height=layout_root_height();
    float limit_width=root_width>0.0f?SDL_max(1.0f,root_width-8.0f):width;
    float limit_height=root_height>0.0f?SDL_max(1.0f,root_height-8.0f):height;
    int horizontal_scroll=horizontal&&width>limit_width;
    int vertical_scroll=!horizontal&&height>limit_height;
    if(width>limit_width){
        width=limit_width;
    }
    if(height>limit_height){
        height=limit_height;
    }
    menu->horizontal_scroll=horizontal_scroll?1u:0u;
    menu->vertical_scroll=vertical_scroll?1u:0u;
    menu->l.width=width;
    menu->l.height=height;

    if(menu->enabled&&root_width>0.0f&&root_height>0.0f){
        const float margin=4.0f;
        /* 每次从原始触点计算，避免重复布局或菜单宽度变化造成偏移。 */
        menu->l.x=horizontal?menu->anchor_x-width/2.0f:menu->anchor_x;
        menu->l.y=horizontal?menu->anchor_y-height-margin:menu->anchor_y;
        if(menu->l.x+width>root_width-margin){
            menu->l.x=root_width-margin-width;
        }
        if(menu->l.y+height>root_height-margin){
            menu->l.y=root_height-margin-height;
        }
        if(menu->l.x<margin){
            menu->l.x=margin;
        }
        if(menu->l.y<margin){
            menu->l.y=margin;
        }
    }

    if(menu->background!=NULL){
        menu->background->x=menu->l.x;
        menu->background->y=menu->l.y;
        menu->background->width=menu->l.width;
        menu->background->height=menu->l.height;
    }

    float arrow_extent=menu->item_height;
    float list_x=menu->l.x+menu->padding;
    float list_y=menu->l.y+menu->padding;
    float list_w=SDL_max(0.0f,menu->l.width-menu->padding*2.0f);
    float list_h=SDL_max(0.0f,menu->l.height-menu->padding*2.0f);
    if(horizontal_scroll){
        list_x+=arrow_extent;
        list_w=SDL_max(0.0f,list_w-arrow_extent*2.0f);
    }
    if(vertical_scroll){
        list_y+=arrow_extent;
        list_h=SDL_max(0.0f,list_h-arrow_extent*2.0f);
    }
    menu->list->l.x=list_x;
    menu->list->l.y=list_y;
    menu->list->l.width=list_w;
    menu->list->l.height=list_h;

    widget_menu_place_arrow(menu->left_icon,menu->left_button,
        menu->l.x+menu->padding,
        menu->l.y+menu->padding,
        arrow_extent,
        SDL_max(0.0f,menu->l.height-menu->padding*2.0f),
        horizontal_scroll);
    widget_menu_place_arrow(menu->right_icon,menu->right_button,
        menu->l.x+menu->l.width-menu->padding-arrow_extent,
        menu->l.y+menu->padding,
        arrow_extent,
        SDL_max(0.0f,menu->l.height-menu->padding*2.0f),
        horizontal_scroll);
    widget_menu_place_arrow(menu->up_icon,menu->up_button,
        menu->l.x+menu->padding,
        menu->l.y+menu->padding,
        SDL_max(0.0f,menu->l.width-menu->padding*2.0f),
        arrow_extent,
        vertical_scroll);
    widget_menu_place_arrow(menu->down_icon,menu->down_button,
        menu->l.x+menu->padding,
        menu->l.y+menu->l.height-menu->padding-arrow_extent,
        SDL_max(0.0f,menu->l.width-menu->padding*2.0f),
        arrow_extent,
        vertical_scroll);

    for(size_t i=0;i<count;i++){
        widget_menu_item_t *item=(widget_menu_item_t *)menu->list->sons.arr[i];
        if(item==NULL){
            continue;
        }
        layout_base(item)->width=horizontal?
            item->content_width+WIDGET_MENU_ITEM_PADDING*2.0f:
            menu->list->l.width;
        layout_base(item)->height=menu->item_height;
    }
    layout_list_update(menu->list);
}

static int widget_menu_contains(const widget_menu_t *menu,float x,float y){
    return x>=menu->l.x&&x<=menu->l.x+menu->l.width&&
        y>=menu->l.y&&y<=menu->l.y+menu->l.height;
}

static void widget_menu_draw(void *p){
    widget_menu_t *menu=p;
    if(menu==NULL||menu->background==NULL){
        return;
    }
    if(menu->enabled&&widget_menu_contains(menu,sdlgui_get_mouse_x(),sdlgui_get_mouse_y())){
        selection_cursor_suppress();
    }
    draft_draw_rrect(menu->background);
    if(menu->left_button!=NULL&&menu->left_button->l.enable&&menu->left_icon!=NULL){
        draft_draw_texture(menu->left_icon);
    }
    if(menu->right_button!=NULL&&menu->right_button->l.enable&&menu->right_icon!=NULL){
        draft_draw_texture(menu->right_icon);
    }
    if(menu->up_button!=NULL&&menu->up_button->l.enable&&menu->up_icon!=NULL){
        draft_draw_texture(menu->up_icon);
    }
    if(menu->down_button!=NULL&&menu->down_button->l.enable&&menu->down_icon!=NULL){
        draft_draw_texture(menu->down_icon);
    }
}

static void widget_menu_clear_data(void *p){
    widget_menu_t *menu=p;
    if(menu==NULL){
        return;
    }
    if(menu->left_icon!=NULL){
        draft_texture_clear(menu->left_icon);
        free(menu->left_icon);
        menu->left_icon=NULL;
    }
    if(menu->right_icon!=NULL){
        draft_texture_clear(menu->right_icon);
        free(menu->right_icon);
        menu->right_icon=NULL;
    }
    if(menu->up_icon!=NULL){
        draft_texture_clear(menu->up_icon);
        free(menu->up_icon);
        menu->up_icon=NULL;
    }
    if(menu->down_icon!=NULL){
        draft_texture_clear(menu->down_icon);
        free(menu->down_icon);
        menu->down_icon=NULL;
    }
    free(menu->background);
    menu->background=NULL;
    menu->list=NULL;
    menu->left_button=NULL;
    menu->right_button=NULL;
    menu->up_button=NULL;
    menu->down_button=NULL;
    menu->font=NULL;
}

static int widget_menu_event(void *p,layout_event_t ev,...){
    widget_menu_t *menu=p;
    switch(ev){
    case LAYOUT_EV_DRAW: widget_menu_draw(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE:
        if(menu!=NULL&&menu->enabled&&
            widget_menu_contains(menu,sdlgui_get_mouse_x(),sdlgui_get_mouse_y())){
            selection_cursor_suppress();
        }
        return 0;
    case LAYOUT_EV_UPDATE:{
        if(menu==NULL){
            return 0;
        }
        int left=sdlgui_get_mouse_left()!=0;
        int right=sdlgui_get_mouse_right()!=0;
        int pressed=(left&&!menu->last_left)||(right&&!menu->last_right);
        menu->last_left=left?1u:0u;
        menu->last_right=right?1u:0u;
        if(pressed&&menu->enabled&&
            !widget_menu_contains(menu,sdlgui_get_mouse_x(),sdlgui_get_mouse_y())){
            widget_menu_disable(menu);
            return 0;
        }
        widget_menu_sync(menu);
        return 0;
    }
    case LAYOUT_EV_CLEAR: widget_menu_clear_data(p);return 0;
    case LAYOUT_EV_WINDOW_MODE_CHANGED:
        widget_menu_sync(p);
        return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static draft_texture_t *widget_menu_arrow_icon(const char *name,float size){
    SDL_Texture *texture=theme_obtain_icon(name,size);
    if(texture==NULL){
        return NULL;
    }
    return draft_create_texture(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,texture,size,size);
}

const layout_type_t widget_menu_type[]={WIDGET_MENU,LAYOUT_DEFAULT,TYPE_END};

widget_menu_t *widget_menu_create(void){
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        return NULL;
    }

    widget_menu_t *menu=layout_create_typed(widget_menu_type,
        sizeof(*menu),NULL,0.0f,0.0f,
        widget_menu_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    if(menu==NULL){
        return NULL;
    }
    menu->l.enable=0;
    menu->l.active=0;
    menu->l.draw_last=1;
    menu->font=font;
    menu->padding=0.0f;
    menu->item_height=theme_get_size("menu.height_per_item");
    if(menu->item_height<=0.0f){
        float scale=sdlgui_get_scale();
        if(scale<=0.0f){
            scale=1.0f;
        }
        menu->item_height=(float)TTF_GetFontHeight(font)/scale;
    }
    if(menu->item_height<=0.0f){
        menu->item_height=theme_get_size("button.height");
    }
    if(menu->item_height<=0.0f){
        menu->item_height=20.0f;
    }
    uint32_t fallback_background=theme_get_color("color.1");
    if(fallback_background==0){
        fallback_background=theme_get_color("color.0");
    }
    menu->background_color=theme_color_or("menu.background",fallback_background);
    menu->border_color=theme_color_or("menu.border",theme_color_or("divider",0));
    menu->text_color=theme_color_or("menu.text",theme_get_text_color(TEXT_CONTEXT));
    menu->highlight_color=theme_color_or("menu.highlight",theme_get_color("button.highlight"));
    if(menu->highlight_color==0){
        menu->highlight_color=theme_get_color("button.confirm");
    }

    menu->background=draft_create_rrect(
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0.0f,0.0f,
        theme_get_size("menu.rrect"),menu->background_color,menu->border_color);
    if(menu->background==NULL){
        layout_delete(&menu->l);
        return NULL;
    }
    menu->background->parent=(sublayout_t *)&menu->l;
    menu->list=layout_list_create(
        (layout_t *)menu,0.0f,0.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0,NULL);
    if(menu->list==NULL){
        layout_delete(&menu->l);
        return NULL;
    }
    float arrow_size=SDL_min(menu->item_height*0.6f,16.0f);
    if(arrow_size<8.0f){
        arrow_size=8.0f;
    }
    menu->left_icon=widget_menu_arrow_icon("left",arrow_size);
    menu->right_icon=widget_menu_arrow_icon("right",arrow_size);
    menu->up_icon=widget_menu_arrow_icon("up",arrow_size);
    menu->down_icon=widget_menu_arrow_icon("down",arrow_size);
    if(menu->left_icon!=NULL){
        menu->left_icon->parent=(sublayout_t *)&menu->l;
    }
    if(menu->right_icon!=NULL){
        menu->right_icon->parent=(sublayout_t *)&menu->l;
    }
    if(menu->up_icon!=NULL){
        menu->up_icon->parent=(sublayout_t *)&menu->l;
    }
    if(menu->down_icon!=NULL){
        menu->down_icon->parent=(sublayout_t *)&menu->l;
    }
    menu->left_button=layout_button_create_rect(
        (layout_t *)menu,1.0f,1.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        widget_menu_left_callback,menu);
    menu->right_button=layout_button_create_rect(
        (layout_t *)menu,1.0f,1.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        widget_menu_right_callback,menu);
    menu->up_button=layout_button_create_rect(
        (layout_t *)menu,1.0f,1.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        widget_menu_up_callback,menu);
    menu->down_button=layout_button_create_rect(
        (layout_t *)menu,1.0f,1.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        widget_menu_down_callback,menu);
    if(menu->left_button==NULL||menu->right_button==NULL||
       menu->up_button==NULL||menu->down_button==NULL){
        layout_delete(&menu->l);
        return NULL;
    }
    menu->left_button->l.enable=0;
    menu->left_button->l.active=0;
    menu->right_button->l.enable=0;
    menu->right_button->l.active=0;
    menu->up_button->l.enable=0;
    menu->up_button->l.active=0;
    menu->down_button->l.enable=0;
    menu->down_button->l.active=0;
    return menu;
}

static widget_menu_item_t *widget_menu_add_item_any(widget_menu_t *menu,const char *text,
    button_callback_func callback,void (*simple_callback)(void *data),void *data){
    if(menu==NULL||menu->list==NULL){
        return NULL;
    }
    widget_menu_item_t *item=widget_menu_item_create(menu,text,callback,data);
    if(item==NULL){
        return NULL;
    }
    item->simple_callback=simple_callback;
    if(!layout_list_add(menu->list,layout_base(item))){
        layout_delete(layout_base(item));
        return NULL;
    }
    widget_menu_sync(menu);
    return item;
}

widget_menu_item_t *widget_menu_add_item_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data){
    return widget_menu_add_item_any(menu,text,callback,NULL,data);
}

widget_menu_item_t *widget_menu_add_item_simple_data(widget_menu_t *menu,const char *text,
    void (*callback)(void *data),void *data){
    return widget_menu_add_item_any(menu,text,NULL,callback,data);
}

widget_menu_item_t *widget_menu_add_item(widget_menu_t *menu,const char *text,
    button_callback_func callback){
    return widget_menu_add_item_data(menu,text,callback,NULL);
}

widget_menu_item_t *widget_menu_add_item_simple(widget_menu_t *menu,const char *text,
    void (*callback)(void *data)){
    return widget_menu_add_item_simple_data(menu,text,callback,NULL);
}

widget_menu_item_t *widget_menu_add_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data){
    return widget_menu_add_item_data(menu,text,callback,data);
}

widget_menu_item_t *widget_menu_add(widget_menu_t *menu,const char *text,
    button_callback_func callback){
    return widget_menu_add_item_data(menu,text,callback,NULL);
}

widget_menu_item_t *widget_menu_add_action_data(widget_menu_t *menu,const char *text,
    button_callback_func callback,void *data){
    return widget_menu_add_item_data(menu,text,callback,data);
}

widget_menu_item_t *widget_menu_add_action(widget_menu_t *menu,const char *text,
    button_callback_func callback){
    return widget_menu_add_item_data(menu,text,callback,NULL);
}

void widget_menu_enable_at(widget_menu_t *menu,float x,float y){
    if(menu==NULL){
        return;
    }
    if(!menu->enabled){
        menu->l.enable=1;
        menu->l.active=1;
        if(!layout_attach(&menu->l,layout_root_get())){
            menu->l.enable=0;
            menu->l.active=0;
            return;
        }
        menu->enabled=1;
        menu->last_left=sdlgui_get_mouse_left()!=0?1u:0u;
        menu->last_right=sdlgui_get_mouse_right()!=0?1u:0u;
    }
    widget_menu_set_position(menu,x,y);
}

void widget_menu_enable(widget_menu_t *menu){
    if(menu!=NULL){
        widget_menu_enable_at(menu,sdlgui_get_mouse_x(),sdlgui_get_mouse_y());
    }
}

void widget_menu_disable(widget_menu_t *menu){
    if(menu==NULL){
        return;
    }
    if(menu->l.parent!=NULL){
        layout_detach(&menu->l);
    }
    menu->l.enable=0;
    menu->l.active=0;
    menu->enabled=0;
}

void widget_menu_show(widget_menu_t *menu,float x,float y){
    widget_menu_enable_at(menu,x,y);
}

void widget_menu_hide(widget_menu_t *menu){
    widget_menu_disable(menu);
}

void widget_menu_set_position(widget_menu_t *menu,float x,float y){
    if(menu==NULL){
        return;
    }
    menu->anchor_x=x;
    menu->anchor_y=y;
    menu->l.x=x;
    menu->l.y=y;
    widget_menu_sync(menu);
}

void widget_menu_clear(widget_menu_t *menu){
    if(menu==NULL||menu->list==NULL){
        return;
    }
    layout_list_clear(menu->list);
    widget_menu_sync(menu);
}

void widget_menu_destroy(widget_menu_t *menu){
    if(menu==NULL){
        return;
    }
    if(menu->l.parent!=NULL){
        layout_detach(&menu->l);
    }
    layout_delete(&menu->l);
}

/* ---- 临时消息 ---- */

static void widget_message_clear(void *p){
    widget_message_t *view=p;
    widget_free_text(view->message);
    free(view->background);
}

static void widget_message_draw(void *p){
    widget_message_t *view=p;
    draft_text_t *text=view->message;
    if(view->alpha==0||text->cache==NULL){
        return;
    }

    /* 动画透明度叠加在主题背景的透明度上。 */
    uint32_t color=theme_get_color("message.background");
    uint8_t alpha=((color&0xFFu)*view->alpha+127u)/255u;
    view->background->color=(color&0xFFFFFF00u)|alpha;
    draft_draw_rrect(view->background);
    SDL_SetTextureAlphaMod(text->cache,view->alpha);
    draft_draw_text(text);
}

static float widget_message_max_width(void){
    float ratio=SDL_min(1.0f,theme_get_size("message.max_width_offset"));
    return SDL_max(1.0f,SDL_floorf(layout_root_width()*ratio));
}

static int widget_message_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_message_draw(p);return 0;
    case LAYOUT_EV_CLEAR: widget_message_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_message_type[]={WIDGET_MESSAGE,LAYOUT_DEFAULT,TYPE_END};

widget_message_t *widget_message_create(const char *text){
    if(text==NULL||text[0]=='\0'){
        return NULL;
    }
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(font==NULL){
        return NULL;
    }

    widget_message_t *view=layout_create_typed(widget_message_type,
        sizeof(*view),layout_root_get(),0.0f,0.0f,
        widget_message_event,ALIGN_POS_BOTTOM,ALIGN_SIZE_FIXED
    );
    if(view==NULL){
        return NULL;
    }
    view->l.active=0;
    view->l.draw_last=1;
    view->fade_time=theme_get_time("message.animation_time");
    view->last_time=theme_get_time("message.last_time");
    view->background=draft_create_rrect(
        ALIGN_POS_CENTER,ALIGN_SIZE_FILL,0.0f,0.0f,theme_get_size("message.rrect"),0,0
    );
    /* 首帧前根布局可能还没有宽度，等布局确定换行宽度后再建立纹理。 */
    view->message=draft_create_text(
        ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,font,NULL,0.0f,0.0f,theme_get_color("message.text")
    );
    if(view->message!=NULL){
        view->message->context=SDL_strdup(text);
    }
    if(view->background==NULL||view->message==NULL||view->message->context==NULL){
        layout_detach(&view->l);
        layout_delete(&view->l);
        return NULL;
    }

    view->background->parent=(sublayout_t *)&view->l;
    view->message->parent=(sublayout_t *)&view->l;
    return view;
}

/* 从首次布局开始计时，避免同步刷新软件包列表占用消息的显示时间。 */
static int widget_message_tick(widget_message_t *view,uint64_t now){
    if(!view->started){
        view->started=1;
        view->l.animation_start=now;
    }
    uint64_t elapsed=now-view->l.animation_start;
    uint64_t fade=view->fade_time;
    if(elapsed<fade){
        view->alpha=(uint8_t)(255.0f*(float)elapsed/(float)fade);
    }else if(elapsed-fade<view->last_time){
        view->alpha=255;
    }else{
        uint64_t out=elapsed-fade-view->last_time;
        if(out>=fade){
            return 0;
        }
        view->alpha=255-(uint8_t)(255.0f*(float)out/(float)fade);
    }
    return 1;
}

void widget_messages_update(void){
    layout_t *root=layout_root_get();
    uint64_t now=SDL_GetTicks();
    float bottom=24.0f;

    /* 等常规更新遍历结束再摘除到期消息。逆序排列使最新消息始终靠近底边。 */
    for(size_t i=root->son_size;i>0;i--){
        layout_t *l=root->sons[i-1];
        if(!layout_is(l,WIDGET_MESSAGE)){
            continue;
        }
        widget_message_t *view=(widget_message_t *)l;
        if(!widget_message_tick(view,now)){
            layout_detach(l);
            layout_delete(l);
            continue;
        }

        draft_text_t *text=view->message;
        float width=widget_message_max_width();
        float limit=SDL_max(1.0f,width-32.0f);
        if(text->width_limit!=limit){
            text->width_limit=limit;
            draft_text_clear(text);
        }
        if(text->cache==NULL&&!draft_text_rebuild_cache(text)){
            continue;
        }
        l->width=SDL_min(width,text->width+32.0f);
        l->height=text->height+18.0f;
        l->align_pos.vertical_offset=-bottom;
        layout_update(l);
        bottom+=l->height+8.0f;
    }
}

/* ---- 复选框 ---- */

static void widget_checkbox_clear(void *p){
    widget_checkbox_t *cb=p;
    widget_free_text(cb->text);
    draft_texture_clear(cb->outline);
    draft_texture_clear(cb->correct);
    free(cb->outline);
    free(cb->correct);
    free(cb->box);
}

static void widget_checkbox_animation(void *p,uint64_t elapsed){
    widget_checkbox_t *cb=p;
    float step=cb->animation_time?(float)elapsed/(float)cb->animation_time:1.0f;
    cb->progress=SDL_clamp(cb->start_progress+(cb->on?step:-step),0.0f,1.0f);
    if(cb->progress==(float)cb->on){
        layout_set_animation(layout_base(cb),0);
    }
}

void widget_checkbox_set(widget_checkbox_t *cb,int on){
    if(cb==NULL||cb->on==(unsigned)(on!=0)){
        return;
    }
    cb->on=on!=0;
    cb->start_progress=cb->progress;
    layout_set_animation(layout_base(cb),1);
    layout_update(layout_base(cb));
}

static void widget_checkbox_click(int status,void *data){
    widget_checkbox_t *cb=data;
    if(!cb->controllable||status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    widget_checkbox_set(cb,!cb->on);
    if(cb->callback){
        cb->callback(cb->on,cb->data);
    }
}

int widget_checkbox_set_text(widget_checkbox_t *cb,const char *text){
    if(cb==NULL){
        return 0;
    }
    draft_text_t *label=NULL;
    if(text&&*text){
        TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
        if(font==NULL){
            return 0;
        }
        label=draft_create_text(ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,font,NULL,0,0,theme_get_text_color(TEXT_CONTEXT));
        if(label==NULL){
            return 0;
        }
        label->context=SDL_strdup(text);
        if(!label->context){
            free(label);
            return 0;
        }
        label->parent=(sublayout_t *)cb;
        label->center_ink=1;
    }
    widget_free_text(cb->text);
    cb->text=label;
    return 1;
}

static void widget_checkbox_icon(draft_texture_t *icon,uint32_t color,float opacity){
    if(icon==NULL||icon->tex==NULL){
        return;
    }
    SDL_Texture *texture=icon->tex;
    uint8_t r,g,b,a;
    SDL_GetTextureColorMod(texture,&r,&g,&b);
    SDL_GetTextureAlphaMod(texture,&a);
    SDL_SetTextureColorMod(texture,color>>24,(color>>16)&255,(color>>8)&255);
    SDL_SetTextureAlphaMod(texture,(uint8_t)((color&255)*opacity+0.5f));
    draft_draw_texture(icon);
    /* 勾号和边框纹理来自主题缓存，可能与其他控件共享。 */
    SDL_SetTextureColorMod(texture,r,g,b);
    SDL_SetTextureAlphaMod(texture,a);
}

static void widget_checkbox_colors(widget_checkbox_t *cb){
    cb->off_color=theme_get_color("checkbox.off");
    cb->on_color=theme_get_color("checkbox.on");
    cb->check_color=theme_get_color("checkbox.check");
    uint32_t text=theme_get_text_color(TEXT_CONTEXT);
    if(cb->text&&cb->text->color!=text){
        cb->text->color=text;
        draft_text_clear(cb->text);
    }
}

static void widget_checkbox_draw(void *p){
    layout_t *l=layout_base(p);
    widget_checkbox_t *cb=p;
    float side=SDL_min(cb->size,SDL_min(l->height,l->width));
    if(side<=0.0f){
        return;
    }
    widget_checkbox_colors(cb);
    /* 前半段填充方框，后半段放大勾号。共用进度，快速反向时从原位置退回。 */
    float fill=SDL_min(1.0f,cb->progress/0.7f);
    fill=fill*fill*(3.0f-2.0f*fill);
    float mark=SDL_max(0.0f,(cb->progress-0.3f)/0.7f);
    mark=mark*mark*(3.0f-2.0f*mark);
    float left=cb->text?0.0f:(l->width-side)*0.5f;
    cb->outline->width=cb->outline->height=side;
    cb->outline->align_pos.horizon_offset=left;
    if(fill<1.0f){
        widget_checkbox_icon(cb->outline,cb->off_color,1.0f-fill);
    }
    if(fill>0.0f){
        cb->box->width=cb->box->height=side;
        cb->box->align_pos.horizon_offset=left;
        cb->box->color=(cb->on_color&0xFFFFFF00u)|(uint32_t)((cb->on_color&255)*fill+0.5f);
        draft_draw_rrect(cb->box);
    }
    if(mark>0.0f){
        float size=side*(0.55f+0.45f*mark);
        cb->correct->width=cb->correct->height=size;
        cb->correct->align_pos.horizon_offset=left+(side-size)*0.5f;
        widget_checkbox_icon(cb->correct,cb->check_color,mark);
    }
    if(cb->text&&l->width>side+8.0f){
        cb->text->align_pos.horizon_offset=side+8.0f;
        draft_draw_text(cb->text);
    }
}

static int widget_checkbox_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_checkbox_draw(p);return 0;
    case LAYOUT_EV_CLEAR: widget_checkbox_clear(p);break;
    case LAYOUT_EV_ANIMATE:
        widget_checkbox_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default: break;
    }
    return layout_button_event(p,ev);
}

const layout_type_t widget_checkbox_type[]={WIDGET_CHECKBOX,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

widget_checkbox_t *widget_checkbox_create(void *parent,align_pos_t align_pos,align_size_t align_size,
    widget_switch_callback_func callback,void *data){
    float size=theme_get_size("checkbox.size");
    widget_checkbox_t *cb=layout_create_typed(widget_checkbox_type,
        sizeof(*cb),parent,size,size,widget_checkbox_event,align_pos,align_size
    );
    if(cb==NULL){
        return NULL;
    }
    cb->size=size;
    cb->callback=callback;
    cb->data=data;
    cb->controllable=1;
    cb->animation_time=theme_get_time("checkbox.animation_time");
    cb->corner_radius=theme_get_size("checkbox.rrect");
    widget_checkbox_colors(cb);

    /* 空心描边使用主题图标，避免在源码里内联 SVG。 */
    cb->outline=draft_create_texture(ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,theme_obtain_icon("checkbox",size),size,size);
    SDL_Texture *check=theme_obtain_icon("check",size);
    cb->correct=draft_create_texture(ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,check,size,size);
    cb->box=draft_create_rrect(ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,size,size,cb->corner_radius,cb->on_color,0);
    if(!cb->outline||!cb->correct||!cb->box){
        goto fail;
    }
    cb->outline->parent=(sublayout_t *)cb;
    cb->correct->parent=(sublayout_t *)cb;
    cb->box->parent=(sublayout_t *)cb;
    bbox_rrect_t *bbox=bbox_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,size,size,0);
    if(!layout_button_init(&cb->l,widget_checkbox_click,cb,(bbox_t *)bbox)){
        free(bbox);
        goto fail;
    }
    cb->l.need_bounce=2;
    return cb;

fail:
    layout_detach(layout_base(cb));
    layout_delete(layout_base(cb));
    return NULL;
}

/* ---- 复选框加右侧文本 ---- */

static void widget_checkbox_text_clear(void *p){
    widget_checkbox_text_t *widget=p;
    if(widget->text!=NULL){
        draft_texture_clear(widget->text);
        free(widget->text);
        widget->text=NULL;
    }
}

/* 文本自然宽度决定固定尺寸模式的整体大小；填充/偏移模式仍由父布局计算。
 * 文本始终从复选框右侧 gap 处开始并垂直居中。 */
static void widget_checkbox_text_sync(widget_checkbox_text_t *widget){
    float side=widget->checkbox!=NULL?widget->checkbox->size:0.0f;
    float width=side;
    float height=side;
    if(widget->text!=NULL){
        width+=widget->gap+widget->text->width;
        height=SDL_max(height,widget->text->height);
        widget->text->align_pos=ALIGN_POS(ALIGN_START,ALIGN_CENTER,side+widget->gap,0.0f);
        widget->text->align_size=ALIGN_SIZE_FIXED;
    }
    if(widget->l.l.align_size.width==ALIGN_FIXED){
        widget->l.l.width=width;
    }
    if(widget->l.l.align_size.height==ALIGN_FIXED){
        widget->l.l.height=height;
    }
}

static void widget_checkbox_text_draw(void *p){
    widget_checkbox_text_t *widget=p;
    if(widget->text!=NULL){
        draft_draw_texture(widget->text);
    }
}

static void widget_checkbox_text_click(int status,void *data){
    widget_checkbox_text_t *widget=data;
    if(status!=BUTTON_STATUS_TRIGGER||widget->checkbox==NULL){
        return;
    }
    widget_checkbox_set(widget->checkbox,!widget->checkbox->on);
    if(widget->callback!=NULL){
        widget->callback(widget->checkbox->on,widget->data);
    }
}

static int widget_checkbox_text_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: widget_checkbox_text_draw(p);return 0;
    case LAYOUT_EV_CLEAR: widget_checkbox_text_clear(p);break;
    default: break;
    }
    return layout_button_event(p,ev);
}

int widget_checkbox_text_set_text(widget_checkbox_text_t *widget,const char *text){
    if(widget==NULL){
        return 0;
    }
    draft_texture_t *label=NULL;
    if(text!=NULL&&text[0]!='\0'){
        TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),
            theme_get_text_size(TEXT_CONTEXT));
        if(font==NULL){
            return 0;
        }
        label=draft_create_icon_with_text(ALIGN_POS(ALIGN_START,ALIGN_CENTER,0.0f,0.0f),
            ALIGN_SIZE_FIXED,font,(char *)text,0.0f,0.0f,theme_get_text_color(TEXT_CONTEXT));
        if(label==NULL){
            return 0;
        }
        label->parent=(sublayout_t *)&widget->l.l;
    }
    if(widget->text!=NULL){
        draft_texture_clear(widget->text);
        free(widget->text);
    }
    widget->text=label;
    widget_checkbox_text_sync(widget);
    return 1;
}

void widget_checkbox_text_set(widget_checkbox_text_t *widget,int on){
    if(widget!=NULL&&widget->checkbox!=NULL){
        widget_checkbox_set(widget->checkbox,on);
    }
}

const layout_type_t widget_checkbox_text_type[]={WIDGET_CHECKBOX_TEXT,LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

widget_checkbox_text_t *widget_checkbox_text_create(void *parent,align_pos_t align_pos,align_size_t align_size,
    const char *text,widget_switch_callback_func callback,void *data){
    float size=theme_get_size("checkbox.size");
    widget_checkbox_text_t *widget=layout_create_typed(widget_checkbox_text_type,
        sizeof(*widget),parent,size,size,widget_checkbox_text_event,align_pos,align_size
    );
    if(widget==NULL){
        return NULL;
    }
    widget->gap=theme_get_size("checkbox_text.gap");
    if(widget->gap<=0.0f){
        widget->gap=8.0f;
    }
    widget->callback=callback;
    widget->data=data;
    widget->checkbox=widget_checkbox_create(&widget->l.l,
        ALIGN_POS(ALIGN_START,ALIGN_CENTER,0.0f,0.0f),ALIGN_SIZE_FIXED,NULL,NULL
    );
    if(widget->checkbox==NULL){
        goto fail;
    }
    /* 整个区域由外层按钮处理，内部复选框只负责显示和动画。 */
    widget->checkbox->controllable=0;
    widget->checkbox->l.l.active=0;
    if(!widget_checkbox_text_set_text(widget,text)){
        goto fail;
    }
    bbox_default_t *bbox=bbox_create_default(bbox_check_rect,ALIGN_POS_CENTER,ALIGN_SIZE_FILL,size,size);
    if(bbox==NULL||!layout_button_init(&widget->l,widget_checkbox_text_click,widget,(bbox_t *)bbox)){
        free(bbox);
        goto fail;
    }
    widget->l.need_bounce=2;
    return widget;

fail:
    layout_detach(layout_base(widget));
    layout_delete(layout_base(widget));
    return NULL;
}

/* 表头占用网格的首行或首列，交叉处始终留空。 */
static widget_input_t *table_at(const widget_table_t *table,size_t y,size_t x){
    size_t stride=table->columns+table->vertical_header;
    return (widget_input_t *)table->grid->sons[y*stride+x];
}

static widget_input_t *table_cell(const widget_table_t *table,size_t row,size_t column){
    if(!table||row>=table->rows||column>=table->columns){
        return NULL;
    }
    return table_at(table,row+table->horizontal_header,column+table->vertical_header);
}

static int table_set_weight(float **weights,size_t count,size_t index,float weight){
    if(index>=count||!isfinite(weight)||weight<=0.0f||count>SIZE_MAX/sizeof(float)){
        return 0;
    }
    if(!*weights){
        *weights=malloc(count*sizeof(float));
        if(!*weights){
            return 0;
        }
        for(size_t i=0;i<count;i++){
            (*weights)[i]=1.0f;
        }
    }
    (*weights)[index]=weight;
    return 1;
}

static int table_init_weights(float **weights,size_t count,const float *values){
    if(!values){
        return 1;
    }
    for(size_t i=0;i<count;i++){
        if(isfinite(values[i])&&values[i]>0&&!table_set_weight(weights,count,i,values[i])){
            return 0;
        }
    }
    return 1;
}

int widget_table_set_row_weight(widget_table_t *table,size_t row,float weight){
    return table&&!table->allow_rows&&table_set_weight(&table->row_weights,table->rows,row,weight);
}

int widget_table_set_column_weight(widget_table_t *table,size_t column,float weight){
    return table&&!table->allow_columns&&table_set_weight(&table->column_weights,table->columns,column,weight);
}

int widget_table_set_cell_align(widget_table_t *table,size_t row,size_t column,align_axis_t align){
    widget_input_t *cell=table_cell(table,row,column);
    if(!cell||(align!=ALIGN_START&&align!=ALIGN_CENTER&&align!=ALIGN_END)){
        return 0;
    }
    cell->input->text_align=align;
    return 1;
}

align_axis_t widget_table_get_cell_align(const widget_table_t *table,size_t row,size_t column){
    widget_input_t *cell=table_cell(table,row,column);
    return cell?cell->input->text_align:ALIGN_FREE;
}

const char *widget_table_get_cell(const widget_table_t *table,size_t row,size_t column){
    widget_input_t *cell=table_cell(table,row,column);
    return cell?widget_input_get_text(cell):NULL;
}

static int table_set(widget_input_t *cell,const char *text){
    if(!cell){
        return 0;
    }
    widget_input_set_text(cell,text?text:"");
    return 1;
}

int widget_table_set_cell(widget_table_t *table,size_t row,size_t column,const char *text){
    return table_set(table_cell(table,row,column),text);
}

static widget_input_t *table_horizontal_header(const widget_table_t *table,size_t column){
    if(!table||!table->horizontal_header||column>=table->columns){
        return NULL;
    }
    return table_at(table,0,column+table->vertical_header);
}

int widget_table_set_horizontal_header(widget_table_t *table,size_t column,const char *text){
    return table_set(table_horizontal_header(table,column),text);
}

const char *widget_table_get_horizontal_header(const widget_table_t *table,size_t column){
    widget_input_t *cell=table_horizontal_header(table,column);
    return cell?widget_input_get_text(cell):NULL;
}

static widget_input_t *table_vertical_header(const widget_table_t *table,size_t row){
    if(!table||!table->vertical_header||row>=table->rows){
        return NULL;
    }
    return table_at(table,row+table->horizontal_header,0);
}

int widget_table_set_vertical_header(widget_table_t *table,size_t row,const char *text){
    return table_set(table_vertical_header(table,row),text);
}

const char *widget_table_get_vertical_header(const widget_table_t *table,size_t row){
    widget_input_t *cell=table_vertical_header(table,row);
    return cell?widget_input_get_text(cell):NULL;
}

/* 表格各部分共享外轮廓，单元格的分隔线和焦点边框仍使用自身颜色。 */
static void table_draw_part(widget_table_t *table,layout_t *l,const draft_rrect_t *box){
    draft_rrect_part_t part={
        .rrect=table->panel,
        .rect={.x=l->x,.y=l->y,.w=l->width,.h=l->height},
        .color=box->color
    };
    if(box->border_color&0xFF){
        part.color=box->border_color;
        part.border_color=box->border_color;
        draft_draw_rrect_part(&part);
        part.rect.x+=1.0f;
        part.rect.y+=1.0f;
        part.rect.w-=2.0f;
        part.rect.h-=2.0f;
        part.color=box->color;
    }
    draft_draw_rrect_part_fill(&part);
}

static int table_corner_event(void *p,layout_event_t ev,...){
    if(ev!=LAYOUT_EV_DRAW){
        return input_widget_event(p,ev);
    }
    widget_input_t *cell=p;
    widget_table_t *table=(widget_table_t *)cell->l.parent->parent;
    table_draw_part(table,&cell->l,cell->box);
    input_widget_draw_selection(cell);
    return 0;
}

static int table_button_event(void *p,layout_event_t ev,...){
    if(ev!=LAYOUT_EV_DRAW){
        return widget_button_event(p,ev);
    }
    widget_button_t *button=p;
    layout_t *l=layout_base(button);
    table_draw_part((widget_table_t *)l->parent,l,button->background);
    if(button->label){
        draft_draw_texture(button->label);
    }
    return 0;
}

static int table_add_cell(widget_table_t *table,layout_t *grid,size_t y,size_t x,const char *text){
    int horizontal=y<table->horizontal_header;
    int vertical=x<table->vertical_header;
    int header=horizontal||vertical;
    int odd_row=table->alternate_rows&&((y-table->horizontal_header)&1);
    int odd_column=table->alternate_columns&&((x-table->vertical_header)&1);
    uint32_t bg=header?table->header:table->background[odd_row^odd_column];
    widget_input_t *cell=widget_input_create_raw(
        NULL,100,32,0,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,table->font,text,
        bg,bg,bg,table->border,table->accent,table->text,table->text,table->text,table->text,
        0,table->caret_blink_time,NULL,NULL,NULL,NULL
    );
    if(!cell){
        return 0;
    }
    if(horizontal){
        cell->controllable=!vertical&&table->editable_horizontal_header;
    }else{
        cell->controllable=vertical?table->editable_vertical_header:table->editable;
    }
    cell->l.active=cell->controllable;
    if(!layout_attach(&cell->l,grid)){
        layout_delete(&cell->l);
        return 0;
    }
    return 1;
}

/* 先创建完整的新网格，失败时保留原表及编辑内容。 */
static int table_build(widget_table_t *table,size_t rows,size_t columns,int vertical,size_t index,int delta){
    if(rows==SIZE_MAX||columns==SIZE_MAX){
        return 0;
    }
    size_t height=rows+table->horizontal_header;
    size_t width=columns+table->vertical_header;
    if(width&&height>SIZE_MAX/sizeof(layout_t *)/width){
        return 0;
    }
    layout_t *grid=layout_create(sizeof(*grid),&table->l,1,1,NULL,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    if(!grid){
        return 0;
    }
    index+=vertical?table->horizontal_header:table->vertical_header;
    for(size_t y=0;width&&y<height;y++){
        for(size_t x=0;x<width;x++){
            size_t coord=vertical?y:x;
            widget_input_t *source=NULL;
            if(table->grid&&!(delta>0&&coord==index)){
                size_t old=coord<index?coord:coord-delta;
                source=table_at(table,vertical?old:y,vertical?x:old);
            }
            if(!table_add_cell(table,grid,y,x,source?widget_input_get_text(source):"")){
                layout_detach(grid);
                layout_delete(grid);
                return 0;
            }
            if(source){
                widget_input_t *cell=(widget_input_t *)grid->sons[grid->son_size-1];
                cell->input->text_align=source->input->text_align;
            }
        }
    }
    if(table->grid){
        layout_detach(table->grid);
        layout_delete(table->grid);
    }
    table->grid=grid;
    table->rows=rows;
    table->columns=columns;
    return 1;
}

static int table_change(widget_table_t *table,int row,size_t index,int delta){
    if(!table||!table->editable||!(row?table->allow_rows:table->allow_columns)){
        return 0;
    }
    size_t count=row?table->rows:table->columns;
    if(index>count||(delta<0&&index==count)){
        return 0;
    }
    return table_build(table,table->rows+(row?delta:0),table->columns+(row?0:delta),row,index,delta);
}

int widget_table_insert_row(widget_table_t *table,size_t index){
    return table_change(table,1,index,1);
}

int widget_table_remove_row(widget_table_t *table,size_t index){
    return table_change(table,1,index,-1);
}

int widget_table_insert_column(widget_table_t *table,size_t index){
    return table_change(table,0,index,1);
}

int widget_table_remove_column(widget_table_t *table,size_t index){
    return table_change(table,0,index,-1);
}

static void table_button(int status,void *data){
    widget_button_t *button=data;
    widget_table_t *table=(widget_table_t *)button->l.l.parent;
    /* 鼠标派发期间不能替换子布局。 */
    for(int i=0;i<4;i++){
        if(table->buttons[i]==button&&status==BUTTON_STATUS_TRIGGER){
            table->pending=i+1;
        }
    }
}

static double table_weight_sum(const float *weights,size_t count,int header){
    if(!weights){
        return count+header;
    }
    double sum=header;
    for(size_t i=0;i<count;i++){
        sum+=weights[i];
    }
    return sum;
}

static int table_event(void *p,layout_event_t ev,...){
    widget_table_t *table=p;
    if(ev==LAYOUT_EV_DRAW){
        draft_draw_rrect(table->panel);
        return 0;
    }
    if(ev==LAYOUT_EV_CLEAR){
        free(table->row_weights);
        free(table->column_weights);
        free(table->panel);
        return 0;
    }
    if(ev!=LAYOUT_EV_UPDATE){
        return LAYOUT_EVENT_UNHANDLED;
    }
    layout_t *l=&table->l;
    layout_update(l);
    int action=table->pending;
    table->pending=0;
    if(action){
        int row=action<=2;
        size_t count=row?table->rows:table->columns;
        int add=action&1;
        if(add||count){
            table_change(table,row,add?count:count-1,add?1:-1);
        }
    }
    int n=(table->buttons[0]?2:0)+(table->buttons[2]?2:0);
    float left=l->x;
    float top=l->y;
    float bar=n?SDL_min(table->toolbar_height,l->height*0.25f):0;
    float grid_h=l->height-bar;
    float limit=SDL_max(0.0f,SDL_min(l->width,l->height)/2.0f);
    float radius=table->panel->auto_radius?limit:SDL_min(table->panel->r,limit);
    int slot=0;
    for(int i=0;i<4;i++){
        if(table->buttons[i]){
            layout_t *b=layout_base(table->buttons[i]);
            b->x=SDL_roundf(left+slot*l->width/n);
            b->y=SDL_roundf(top+grid_h);
            b->width=SDL_roundf(left+(slot+1)*l->width/n)-b->x;
            b->height=SDL_roundf(top+l->height)-b->y;
            slot++;
        }
    }
    size_t width=table->columns+table->vertical_header;
    double total_x=table_weight_sum(table->column_weights,table->columns,table->vertical_header);
    double total_y=table_weight_sum(table->row_weights,table->rows,table->horizontal_header);
    double sum_x=0,sum_y=0;
    float right=0,bottom=SDL_roundf(top),row_top=bottom;
    for(size_t i=0;i<table->grid->son_size;i++){
        layout_t *cell=table->grid->sons[i];
        size_t x=i%width;
        size_t y=i/width;
        /* 按累计权重取整分界线，相邻单元格共用同一条边。 */
        if(x==0){
            sum_x=0;
            right=SDL_roundf(left);
            row_top=bottom;
            sum_y+=table->row_weights&&y>=table->horizontal_header?table->row_weights[y-table->horizontal_header]:1;
            bottom=SDL_roundf(top+grid_h*(sum_y/total_y));
        }
        cell->x=right;
        cell->y=row_top;
        sum_x+=table->column_weights&&x>=table->vertical_header?table->column_weights[x-table->vertical_header]:1;
        right=SDL_roundf(left+l->width*(sum_x/total_x));
        cell->width=right-cell->x;
        cell->height=bottom-row_top;
        /* 仅圆弧覆盖的单元格需要按面板裁剪，小格子可能只占圆弧的一部分。 */
        int edge_x=cell->x<left+radius||cell->x+cell->width>left+l->width-radius;
        int edge_y=cell->y<top+radius||cell->y+cell->height>top+l->height-radius;
        widget_input_t *input=(widget_input_t *)cell;
        cell->event=edge_x&&edge_y?table_corner_event:input_widget_event;
        cell->draw_last=widget_input_is_focused(input)!=0;
    }
    return 0;
}

const layout_type_t widget_table_type[]={WIDGET_TABLE,LAYOUT_DEFAULT,TYPE_END};

widget_table_t *widget_table_create_raw(void *parent,float w,float h,align_pos_t pos,align_size_t size,
    size_t rows,size_t columns,int horizontal_header,int vertical_header,
    int editable,int allow_rows,int allow_columns,int alternate_rows,int alternate_columns,
    int editable_horizontal_header,int editable_vertical_header,
    const float *row_weights,const float *column_weights,const align_axis_t *cell_align,
    TTF_Font *font,float r,float toolbar_height,uint64_t caret_blink_time,
    const uint32_t background[2],uint32_t header,uint32_t text,uint32_t border,uint32_t accent){
    if(!font||!background||toolbar_height<=0){
        return NULL;
    }
    widget_table_t *table=layout_create_typed(widget_table_type,sizeof(*table),NULL,w,h,table_event,pos,size);
    if(!table){
        return NULL;
    }
    table->panel=draft_create_rrect(ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,h,r,background[0],border);
    if(!table->panel){
        layout_delete(&table->l);
        return NULL;
    }
    table->panel->parent=(sublayout_t *)table;
    table->horizontal_header=horizontal_header!=0;
    table->vertical_header=vertical_header!=0;
    table->editable=editable!=0;
    table->editable_horizontal_header=table->horizontal_header&&editable_horizontal_header;
    table->editable_vertical_header=table->vertical_header&&editable_vertical_header;
    /* 工具栏和公开增删接口共用实际权限，避免改动只读表头。 */
    table->allow_rows=table->editable&&allow_rows&&(!table->vertical_header||table->editable_vertical_header);
    table->allow_columns=table->editable&&allow_columns&&(!table->horizontal_header||table->editable_horizontal_header);
    if(alternate_rows<0&&alternate_columns<0){
        /* 以表头权限生效后的实际增删能力决定交替方向。 */
        table->alternate_rows=table->allow_rows||!table->allow_columns;
        table->alternate_columns=table->allow_columns||!table->allow_rows;
    }else{
        table->alternate_rows=alternate_rows!=0;
        table->alternate_columns=alternate_columns!=0;
    }
    table->font=font;
    table->toolbar_height=toolbar_height;
    table->caret_blink_time=caret_blink_time;
    table->background[0]=background[0];
    table->background[1]=background[1];
    table->header=header;
    table->text=text;
    table->border=border;
    table->accent=accent;
    const char *labels[]={_("Row +"),_("Row -"),_("Column +"),_("Column -")};
    for(int i=0;i<4;i++){
        if(!(i<2?table->allow_rows:table->allow_columns)){
            continue;
        }
        widget_button_t *b=widget_button_create_raw(
            table,100,toolbar_height,0,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,table->font,labels[i],
            table->header,table->background[0],table->accent,table->text,0,table_button,NULL
        );
        if(!b){
            layout_delete(&table->l);
            return NULL;
        }
        b->data=b;
        b->l.l.event=table_button_event;
        table->buttons[i]=b;
    }
    if(!table_build(table,rows,columns,0,0,0)){
        layout_delete(&table->l);
        return NULL;
    }
    if((!table->allow_rows&&!table_init_weights(&table->row_weights,rows,row_weights))||
        (!table->allow_columns&&!table_init_weights(&table->column_weights,columns,column_weights))){
        layout_delete(&table->l);
        return NULL;
    }
    if(cell_align&&columns){
        for(size_t y=0;y<rows;y++){
            for(size_t x=0;x<columns;x++){
                widget_table_set_cell_align(table,y,x,cell_align[y*columns+x]);
            }
        }
    }
    if(parent&&!layout_attach(&table->l,parent)){
        layout_delete(&table->l);
        return NULL;
    }
    return table;
}

widget_table_t *widget_table_create(void *parent,float w,float h,align_pos_t pos,align_size_t size,
    size_t rows,size_t columns,int horizontal_header,int vertical_header,
    int editable,int allow_rows,int allow_columns,
    int editable_horizontal_header,int editable_vertical_header){
    float toolbar_height=theme_get_size("table.toolbar_height");
    if(toolbar_height<=0){
        toolbar_height=32.0f;
    }
    uint32_t background[2]={
        theme_get_color_at("table.background",0,theme_get_color("color.1")),
        theme_get_color_at("table.background",1,theme_get_color("color.0"))
    };
    uint32_t accent=theme_color_or("table.accent",theme_get_color("color.2"));
    return widget_table_create_raw(
        parent,w,h,pos,size,rows,columns,horizontal_header,vertical_header,
        editable,allow_rows,allow_columns,-1,-1,
        editable_horizontal_header,editable_vertical_header,
        NULL,NULL,NULL,
        theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT)),
        theme_get_size("table.rrect"),toolbar_height,theme_get_time("table.caret_blink_time"),
        background,theme_color_or("table.header",theme_get_color("button.normal")),
        theme_color_or("table.text",theme_get_text_color(TEXT_CONTEXT)),
        theme_color_or("table.border",theme_get_color("divider")),accent
    );
}

/* ---- 手柄光标 ---- */

typedef struct {
    SDL_JoystickID id;
    SDL_Gamepad *gamepad;
}controller_point_pad_t;

typedef struct {
    uint32_t buttons;
    uint32_t axes;
    float axis[SDL_GAMEPAD_AXIS_COUNT];
}controller_point_input_t;

static int controller_point_users=0;
static int controller_point_owned=0;
static controller_point_pad_t *controller_point_pads=NULL;
static size_t controller_point_pad_count=0;
static const float controller_point_deadzone=0.2f;

static void controller_point_acquire(void){
    if(controller_point_users++>0){
        return;
    }
    if(SDL_InitSubSystem(SDL_INIT_GAMEPAD)){
        controller_point_owned=1;
    }
}

static void controller_point_release(void){
    if(controller_point_users<=0){
        return;
    }
    if(--controller_point_users>0){
        return;
    }
    for(size_t i=0;i<controller_point_pad_count;i++){
        SDL_CloseGamepad(controller_point_pads[i].gamepad);
    }
    free(controller_point_pads);
    controller_point_pads=NULL;
    controller_point_pad_count=0;
    if(controller_point_owned){
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        controller_point_owned=0;
    }
}

static void controller_point_sync_pads(void){
    int count=0;
    SDL_JoystickID *ids=SDL_GetGamepads(&count);
    if(ids==NULL){
        count=0;
    }

    /* 先移除断开或已不在列表中的手柄，再补充新连接的手柄。 */
    for(size_t i=0;i<controller_point_pad_count;){
        int found=0;
        for(int j=0;j<count;j++){
            if(ids[j]==controller_point_pads[i].id){
                found=1;
                break;
            }
        }
        if(!found||!SDL_GamepadConnected(controller_point_pads[i].gamepad)){
            SDL_CloseGamepad(controller_point_pads[i].gamepad);
            controller_point_pads[i]=controller_point_pads[controller_point_pad_count-1];
            controller_point_pad_count--;
        }else{
            i++;
        }
    }

    for(int i=0;i<count;i++){
        int found=0;
        for(size_t j=0;j<controller_point_pad_count;j++){
            if(controller_point_pads[j].id==ids[i]){
                found=1;
                break;
            }
        }
        if(found){
            continue;
        }
        SDL_Gamepad *gamepad=SDL_OpenGamepad(ids[i]);
        if(gamepad==NULL){
            continue;
        }
        controller_point_pad_t *grown=realloc(controller_point_pads,
            (controller_point_pad_count+1)*sizeof(*grown));
        if(grown==NULL){
            SDL_CloseGamepad(gamepad);
            continue;
        }
        controller_point_pads=grown;
        controller_point_pads[controller_point_pad_count].id=ids[i];
        controller_point_pads[controller_point_pad_count].gamepad=gamepad;
        controller_point_pad_count++;
    }
    SDL_free(ids);
}

static int controller_point_focused(const widget_controller_point_t *point){
    layout_window_t *window=point->window;
    if(window==NULL){
        window=sdlgui_current;
    }
    return window!=NULL&&window->window!=NULL&&
        (SDL_GetWindowFlags(window->window)&SDL_WINDOW_INPUT_FOCUS)!=0;
}

static float controller_point_axis_value(SDL_Gamepad *gamepad,SDL_GamepadAxis axis){
    float value=(float)SDL_GetGamepadAxis(gamepad,axis)/(float)SDL_JOYSTICK_AXIS_MAX;
    value=SDL_clamp(value,-1.0f,1.0f);
    if(value>-controller_point_deadzone&&value<controller_point_deadzone){
        return 0.0f;
    }
    return value>0.0f
        ?(value-controller_point_deadzone)/(1.0f-controller_point_deadzone)
        :(value+controller_point_deadzone)/(1.0f-controller_point_deadzone);
}

/* 合并所有已连接手柄：按键取并集，摇杆轴取偏移最大的那个。 */
static int controller_point_read_input(controller_point_input_t *input){
    memset(input,0,sizeof(*input));
    if(SDL_WasInit(SDL_INIT_GAMEPAD)==0){
        return 0;
    }
    controller_point_sync_pads();
    for(size_t p=0;p<controller_point_pad_count;p++){
        SDL_Gamepad *gamepad=controller_point_pads[p].gamepad;
        for(int i=0;i<SDL_GAMEPAD_BUTTON_COUNT&&i<32;i++){
            if(SDL_GetGamepadButton(gamepad,(SDL_GamepadButton)i)){
                input->buttons|=1u<<i;
            }
        }
        for(int i=0;i<SDL_GAMEPAD_AXIS_COUNT&&i<32;i++){
            float value=controller_point_axis_value(gamepad,(SDL_GamepadAxis)i);
            if(value!=0.0f){
                input->axes|=1u<<i;
            }
            if(SDL_fabsf(value)>SDL_fabsf(input->axis[i])){
                input->axis[i]=value;
            }
        }
    }
    return controller_point_pad_count>0;
}

/* 计算布局在窗口内的绝对原点。根布局自身视为 (0,0)。 */
static void controller_point_origin(const layout_t *l,float *x,float *y){
    float origin_x=0.0f,origin_y=0.0f;
    while(l!=NULL&&!layout_is(l,LAYOUT_WINDOW)){
        origin_x+=l->x;
        origin_y+=l->y;
        l=(const layout_t *)l->parent;
    }
    if(x!=NULL){
        *x=origin_x;
    }
    if(y!=NULL){
        *y=origin_y;
    }
}

static void controller_point_clamp(widget_controller_point_t *point){
    float width=point->window?point->window->l.width:0.0f;
    float height=point->window?point->window->l.height:0.0f;
    if(width<=0.0f||height<=0.0f){
        return;
    }

    float half_width=point->l.width*0.5f;
    float half_height=point->l.height*0.5f;
    float min_x=half_width,max_x=width-half_width;
    float min_y=half_height,max_y=height-half_height;
    if(max_x<min_x){
        min_x=max_x=width*0.5f;
    }
    if(max_y<min_y){
        min_y=max_y=height*0.5f;
    }
    point->point_x=SDL_clamp(point->point_x,min_x,max_x);
    point->point_y=SDL_clamp(point->point_y,min_y,max_y);
}

static void controller_point_position(widget_controller_point_t *point){
    layout_t *l=&point->l;
    float origin_x=0.0f,origin_y=0.0f;
    if(l->parent!=NULL){
        controller_point_origin((const layout_t *)l->parent,&origin_x,&origin_y);
    }
    l->x=point->point_x-origin_x-l->width*0.5f;
    l->y=point->point_y-origin_y-l->height*0.5f;
}

static void controller_point_mouse_pos(widget_controller_point_t *point){
    layout_window_t *previous=sdlgui_current;
    if(point->window!=NULL){
        sdlgui_current=point->window;
    }
    /* 光标自己移动时不能算作真实鼠标操作。 */
    sdlgui_current->state->mouse_pos[0]=point->point_x;
    sdlgui_current->state->mouse_pos[1]=point->point_y;
    sdlgui_current=previous;
}

static void controller_point_mouse_wheel(widget_controller_point_t *point,float x,float y){
    layout_window_t *previous=sdlgui_current;
    if(point->window!=NULL){
        sdlgui_current=point->window;
    }
    /* 右摇杆生成的滚轮不能算作真实鼠标操作。 */
    sdlgui_current->state->mouse_wheel[0]+=x;
    sdlgui_current->state->mouse_wheel[1]+=y;
    sdlgui_current=previous;
}

static void controller_point_mouse_button(widget_controller_point_t *point,int down){
    layout_window_t *previous=sdlgui_current;
    if(point->window!=NULL){
        sdlgui_current=point->window;
    }
    if(down){
        if(!sdlgui_get_mouse_left()){
            /* 不经过公开 setter，避免把模拟左键误判为真实鼠标操作。 */
            sdlgui_current->state->mouse_buttons[0]=1;
            point->mouse_press=1;
        }
    }else if(point->mouse_press){
        sdlgui_current->state->mouse_buttons[0]=0;
        point->mouse_press=0;
    }
    sdlgui_current=previous;
}

static void controller_point_mouse_right_button(widget_controller_point_t *point,int down){
    layout_window_t *previous=sdlgui_current;
    if(point->window!=NULL){
        sdlgui_current=point->window;
    }
    if(down){
        if(!sdlgui_get_mouse_right()){
            /* 不经过公开 setter，避免把模拟右键误判为真实鼠标操作。 */
            sdlgui_current->state->mouse_buttons[2]=1;
            point->mouse_right_press=1;
        }
    }else if(point->mouse_right_press){
        sdlgui_current->state->mouse_buttons[2]=0;
        point->mouse_right_press=0;
    }
    sdlgui_current=previous;
}

static void widget_controller_point_hide(widget_controller_point_t *point){
    if(point->mouse_press){
        controller_point_mouse_button(point,0);
    }
    if(point->mouse_right_press){
        controller_point_mouse_right_button(point,0);
    }
    point->confirm=0;
    point->progress=0.0f;
    point->start_progress=0.0f;
    point->shown=0;
    if(point->l.animating){
        layout_set_animation(&point->l,0);
    }
}

static void controller_point_texture(draft_texture_t *icon,uint32_t color){
    if(icon==NULL||icon->tex==NULL){
        return;
    }
    SDL_Texture *texture=icon->tex;
    uint8_t r,g,b,a;
    SDL_GetTextureColorMod(texture,&r,&g,&b);
    SDL_GetTextureAlphaMod(texture,&a);
    SDL_SetTextureColorMod(texture,(color>>24)&0xFF,(color>>16)&0xFF,(color>>8)&0xFF);
    SDL_SetTextureAlphaMod(texture,color&0xFF);
    draft_draw_texture(icon);
    SDL_SetTextureColorMod(texture,r,g,b);
    SDL_SetTextureAlphaMod(texture,a);
}

static void widget_controller_point_animation(void *p,uint64_t elapsed){
    widget_controller_point_t *point=p;
    float step=point->animation_time?(float)elapsed/(float)point->animation_time:1.0f;
    point->progress=SDL_clamp(point->start_progress+(point->confirm?step:-step),0.0f,1.0f);
    if(point->progress==(point->confirm?1.0f:0.0f)){
        layout_set_animation(&point->l,0);
    }
}

static void widget_controller_point_clear(void *p){
    widget_controller_point_t *point=p;
    controller_point_mouse_button(point,0);
    controller_point_mouse_right_button(point,0);
    draft_texture_clear(point->outer);
    draft_texture_clear(point->inner);
    free(point->outer);
    free(point->inner);
    point->outer=NULL;
    point->inner=NULL;
    controller_point_release();
}

static void widget_controller_point_draw(void *p){
    widget_controller_point_t *point=p;
    if(!point->shown||point->outer==NULL||point->inner==NULL){
        return;
    }
    float extent=SDL_min(point->l.width,point->l.height);
    if(extent<=0.0f){
        return;
    }

    float t=SDL_clamp(point->progress,0.0f,1.0f);
    t=t*t*(3.0f-2.0f*t);
    uint32_t color=widget_color_interpolate(point->confirm_color,point->outer_color,t);
    point->outer->width=extent;
    point->outer->height=extent;
    point->inner->width=extent*(1.0f-0.5f*t);
    point->inner->height=point->inner->width;
    controller_point_texture(point->outer,color);
    controller_point_texture(point->inner,point->inner_color);
}

static void widget_controller_point_update(void *p){
    widget_controller_point_t *point=p;
    layout_t *l=&point->l;
    uint64_t now=SDL_GetTicks();
    uint64_t elapsed=now>=point->last_tick?now-point->last_tick:0;
    float dt=(float)elapsed/1000.0f;
    if(dt>0.1f){
        dt=0.1f;
    }
    point->last_tick=now;

    layout_update(l);

    if(!point->positioned){
        float origin_x=0.0f,origin_y=0.0f;
        if(l->parent!=NULL){
            controller_point_origin((const layout_t *)l->parent,&origin_x,&origin_y);
        }
        point->point_x=origin_x+l->x+l->width*0.5f;
        point->point_y=origin_y+l->y+l->height*0.5f;
        l->align_pos=ALIGN_POS_FREE;
        point->positioned=1;
    }

    uint64_t activity=point->window?point->window->state->pointer_activity:0;
    int pointer_changed=activity!=point->pointer_activity;
    point->pointer_activity=activity;

    controller_point_input_t input={0};
    int connected=controller_point_read_input(&input);
    uint32_t buttons=input.buttons;
    uint32_t axes=input.axes;
    int west=(buttons&(1u<<SDL_GAMEPAD_BUTTON_WEST))!=0;
    int west_was=point->west_button?1:0;
    point->west_button=west?1u:0u;
    int new_activity=(buttons&~point->gamepad_buttons)!=0||(axes&~point->gamepad_axes)!=0;
    point->gamepad_buttons=buttons;
    point->gamepad_axes=axes;

    layout_window_t *window=point->window?point->window:sdlgui_current;
    int focused=point->controllable&&window!=NULL&&!window->gamepad_disabled&&
        controller_point_focused(point);
    if(!focused||!connected||pointer_changed){
        widget_controller_point_hide(point);
    }else if(new_activity){
        point->shown=1;
    }

    if(point->shown&&connected){
        int down=(buttons&(1u<<SDL_GAMEPAD_BUTTON_SOUTH))!=0;
        int was=point->confirm?1:0;
        controller_point_mouse_pos(point);
        float x=input.axis[SDL_GAMEPAD_AXIS_LEFTX];
        float y=input.axis[SDL_GAMEPAD_AXIS_LEFTY];
        if(x!=0.0f||y!=0.0f){
            float magnitude=SDL_sqrtf(x*x+y*y);
            if(magnitude>1.0f){
                x/=magnitude;
                y/=magnitude;
            }
            point->point_x+=x*point->speed*dt;
            point->point_y+=y*point->speed*dt;
            controller_point_clamp(point);
        }

        float right_x=input.axis[SDL_GAMEPAD_AXIS_RIGHTX];
        float right_y=input.axis[SDL_GAMEPAD_AXIS_RIGHTY];
        if(right_x!=0.0f||right_y!=0.0f){
            controller_point_mouse_wheel(point,
                right_x*point->scroll_speed*dt,
                -right_y*point->scroll_speed*dt);
        }

        if(down!=was){
            point->start_progress=point->progress;
            point->confirm=down?1u:0u;
            if(point->animation_time==0){
                point->progress=down?1.0f:0.0f;
                layout_set_animation(l,0);
            }else{
                layout_set_animation(l,1);
            }
            controller_point_mouse_button(point,down);
        }
        if(west!=west_was){
            controller_point_mouse_right_button(point,west);
        }
    }

    controller_point_clamp(point);
    controller_point_position(point);
}

static int widget_controller_point_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW:
        widget_controller_point_draw(p);
        return 0;
    case LAYOUT_EV_UPDATE:
        widget_controller_point_update(p);
        return 0;
    case LAYOUT_EV_CLEAR:
        widget_controller_point_clear(p);
        return 0;
    case LAYOUT_EV_ANIMATE:
        widget_controller_point_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    default:
        return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t widget_controller_point_type[]={WIDGET_CONTROLLER_POINT,LAYOUT_DEFAULT,TYPE_END};

widget_controller_point_t *widget_controller_point_create(void *parent,align_pos_t align_pos,align_size_t align_size){
    float size=theme_get_size("controller_point.size");
    if(size<=0.0f){
        size=32.0f;
    }
    SDL_Texture *outer=theme_obtain_icon("controller_outer",size);
    SDL_Texture *inner=theme_obtain_icon("controller_inner",size);
    if(outer==NULL||inner==NULL){
        return NULL;
    }

    widget_controller_point_t *point=layout_create_typed(widget_controller_point_type,
        sizeof(*point),parent?parent:&sdlgui_current->l,size,size,
        widget_controller_point_event,align_pos,align_size);
    if(point==NULL){
        return NULL;
    }
    controller_point_acquire();
    point->window=layout_get_window(&point->l);
    if(point->window==NULL){
        point->window=sdlgui_current;
    }
    point->pointer_activity=point->window?point->window->state->pointer_activity:0;
    point->speed=theme_get_size("controller_point.speed");
    if(point->speed<=0.0f){
        point->speed=600.0f;
    }
    point->scroll_speed=theme_get_size("controller_point.scroll_speed");
    if(point->scroll_speed<=0.0f){
        point->scroll_speed=10.0f;
    }
    point->animation_time=theme_get_time("controller_point.animation_time");
    point->outer_color=theme_color_or("controller_point.outer",theme_get_text_color(TEXT_CONTEXT));
    point->inner_color=theme_color_or("controller_point.inner",theme_get_text_color(TEXT_CONTEXT));
    point->confirm_color=theme_color_or("controller_point.confirm",theme_get_color("color.2"));
    point->controllable=1;
    point->last_tick=SDL_GetTicks();
    point->shown=0;
    point->l.draw_last=1;
    point->l.active=0;
    point->outer=draft_create_texture(ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,outer,size,size);
    point->inner=draft_create_texture(ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,inner,size,size);
    if(point->outer==NULL||point->inner==NULL){
        layout_delete(&point->l);
        return NULL;
    }
    point->outer->parent=(sublayout_t *)point;
    point->inner->parent=(sublayout_t *)point;
    return point;
}

void widget_controller_point_set_position(widget_controller_point_t *point,float x,float y){
    if(point==NULL){
        return;
    }
    point->point_x=x;
    point->point_y=y;
    point->positioned=1;
    point->l.align_pos=ALIGN_POS_FREE;
}

void widget_controller_point_get_position(const widget_controller_point_t *point,float *x,float *y){
    if(point==NULL){
        return;
    }
    if(x!=NULL){
        *x=point->point_x;
    }
    if(y!=NULL){
        *y=point->point_y;
    }
}

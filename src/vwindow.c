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

#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "vwindow.h"
#include "sdlgui_i18n.h"

#define VWINDOW_SUBWINDOW_ANIMATION_TIME 240

static void vwindow_discard(vwindow_t *vwindow);
static void vwindow_border_sync(vwindow_t *vwindow);
static int vwindow_background_event(void *p,layout_event_t ev,...);

static int vwindow_embedded(const vwindow_t *vwindow){
    return layout_is(&vwindow->subwindow,LAYOUT_SUBWINDOW);
}

static layout_window_t *vwindow_parent_window(void *parent){
    if(parent==NULL){
        return sdlgui_window_current();
    }
    if(layout_is(parent,LAYOUT_WINDOW)){
        return (layout_window_t *)parent;
    }
    return layout_get_window(parent);
}

static int vwindow_init(layout_window_t *owner,vwindow_t *vwindow,const char *title,SDL_WindowFlags flags,
    int min_width,int min_height,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,
    float w,float h,align_pos_t align_pos,align_size_t align_size){
    if(owner==NULL){
        SDL_SetError(_("VWindow host window not found"));
        return 0;
    }
    if(!(w>0.0f)||!(h>0.0f)){
        SDL_SetError(_("VWindow requires a positive size"));
        return 0;
    }
    memset(vwindow,0,sizeof(*vwindow));

    if(owner->window_mode==LAYOUT_WINDOW_NARROW){
        layout_window_t *previous=sdlgui_window_current();
        if(!sdlgui_window_set_current(owner)){
            return 0;
        }
        layout_subwindow_t *subwindow=layout_subwindow_create_in(&vwindow->subwindow,
            sizeof(*vwindow),sdlgui_window_root(owner),enter,dismiss,
            VWINDOW_SUBWINDOW_ANIMATION_TIME,w,h,align_pos,align_size
        );
        if(subwindow==NULL){
            sdlgui_window_set_current(previous);
            return 0;
        }
        layout_subwindow_enable(subwindow);
        if(!subwindow->opening){
            layout_detach(&subwindow->l.l);
            layout_delete(&subwindow->l.l);
            SDL_SetError(_("VWindow host layout is already covered"));
            sdlgui_window_set_current(previous);
            return 0;
        }
        subwindow->l.l.need_free=1;
        sdlgui_window_set_current(previous);
        return 1;
    }

    layout_window_t *window=&vwindow->window;
    if(!sdlgui_window_create_in(window,title?title:"",
        (int)SDL_roundf(w),(int)SDL_roundf(h),flags)){
        return 0;
    }
    if(min_width>0||min_height>0){
#ifndef SDL_PLATFORM_ANDROID
        SDL_SetWindowMinimumSize(window->window,
            min_width>0?min_width:0,min_height>0?min_height:0);
#endif
    }
    window->owned_storage=1;
    return 1;
}

static int vwindow_background_init(vwindow_t *vwindow,float w,float h){
    layout_t *root=vwindow_root(vwindow);
    if(root==NULL){
        return 0;
    }
    layout_rect_t *background=layout_rect_create(root,w,h,
        ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL,theme_get_color("color.1"));
    if(background==NULL){
        return 0;
    }
    background->l.event=vwindow_background_event;
    vwindow->background=background;
    vwindow_border_sync(vwindow);
    return 1;
}

vwindow_t *vwindow_create(size_t siz,void *parent,const char *title,SDL_WindowFlags flags,
    int min_width,int min_height,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,
    float w,float h,align_pos_t align_pos,align_size_t align_size){
    if(siz<sizeof(vwindow_t)){
        SDL_SetError(_("VWindow size is too small"));
        return NULL;
    }
    layout_window_t *owner=vwindow_parent_window(parent);
    vwindow_t *vwindow=calloc(1,siz);
    if(vwindow==NULL){
        SDL_OutOfMemory();
        return NULL;
    }
    if(!vwindow_init(owner,vwindow,title,flags,min_width,min_height,
        enter,dismiss,w,h,align_pos,align_size)){
        free(vwindow);
        return NULL;
    }
    layout_window_t *window=vwindow_window(vwindow);
    layout_window_t *previous=sdlgui_window_current();
    if(window==NULL||!sdlgui_window_set_current(window)){
        if(window!=NULL){
            sdlgui_window_set_current(previous);
        }
        vwindow_discard(vwindow);
        return NULL;
    }
    int ready=vwindow_background_init(vwindow,w,h);
    sdlgui_window_set_current(previous);
    if(!ready){
        vwindow_discard(vwindow);
        return NULL;
    }
    return vwindow;
}

int vwindow_is_embedded(const vwindow_t *vwindow){
    return vwindow_embedded(vwindow);
}

layout_window_t *vwindow_window(vwindow_t *vwindow){
    if(vwindow==NULL){
        return NULL;
    }
    if(layout_is(&vwindow->window,LAYOUT_WINDOW)){
        return &vwindow->window;
    }
    if(vwindow_embedded(vwindow)){
        return layout_get_window(&vwindow->subwindow);
    }
    return NULL;
}

layout_t *vwindow_root(vwindow_t *vwindow){
    if(vwindow==NULL){
        return NULL;
    }
    if(vwindow_embedded(vwindow)){
        return layout_subwindow_get_content(&vwindow->subwindow);
    }
    if(layout_is(&vwindow->window,LAYOUT_WINDOW)){
        return sdlgui_window_root(&vwindow->window);
    }
    return NULL;
}

/* 背景直接挂在 vwindow 根布局下；union 成员位于 vwindow 起始处，
 * 沿父布局可以还原所属的 vwindow。 */
static vwindow_t *vwindow_background_owner(layout_rect_t *background){
    if(background==NULL){
        return NULL;
    }
    layout_t *root=(layout_t *)background->l.parent;
    if(root==NULL){
        return NULL;
    }
    if(layout_is(root,LAYOUT_WINDOW)){
        return (vwindow_t *)root;
    }
    layout_t *host=(layout_t *)root->parent;
    if(host!=NULL&&layout_is(host,LAYOUT_SUBWINDOW)){
        return (vwindow_t *)host;
    }
    return NULL;
}

static void vwindow_border_sync(vwindow_t *vwindow){
    if(vwindow==NULL||vwindow->background==NULL){
        return;
    }
    layout_t *root=vwindow_root(vwindow);
    layout_t *parent=root!=NULL?(layout_t *)root->parent:NULL;
    int bordered=vwindow->force_border||
        (parent!=NULL&&root->width<parent->width&&root->height<parent->height);
    vwindow->background->border_color=bordered?
        theme_color_or("button.border",theme_get_color("divider")):0;
}

static int vwindow_background_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW:
        layout_rect_draw(p);
        return 0;
    case LAYOUT_EV_UPDATE:
        layout_update(p);
        vwindow_border_sync(vwindow_background_owner((layout_rect_t *)p));
        return 0;
    default:
        return LAYOUT_EVENT_UNHANDLED;
    }
}

int vwindow_set_current(vwindow_t *vwindow){
    layout_window_t *window=vwindow_window(vwindow);
    return window!=NULL?sdlgui_window_set_current(window):0;
}

void vwindow_set_dismiss(vwindow_t *vwindow,layout_subwindow_dismiss_t dismiss){
    if(vwindow!=NULL&&vwindow_embedded(vwindow)){
        layout_subwindow_set_dismiss(&vwindow->subwindow,dismiss);
    }
}

void vwindow_set_force_border(vwindow_t *vwindow,int force){
    if(vwindow==NULL){
        return;
    }
    vwindow->force_border=force?1u:0u;
    vwindow_border_sync(vwindow);
}

void vwindow_close(vwindow_t *vwindow){
    if(vwindow==NULL){
        return;
    }
    if(vwindow_embedded(vwindow)){
        layout_subwindow_disable(&vwindow->subwindow);
    }else if(layout_is(&vwindow->window,LAYOUT_WINDOW)){
        sdlgui_window_close(&vwindow->window);
    }
}

/* 尚未交给用户前放弃对象：内嵌子窗口立即释放，独立窗口请求帧末回收。 */
static void vwindow_discard(vwindow_t *vwindow){
    if(vwindow==NULL){
        return;
    }
    if(vwindow_embedded(vwindow)){
        layout_t *l=(layout_t *)&vwindow->subwindow;
        layout_detach(l);
        layout_delete(l);
    }else if(layout_is(&vwindow->window,LAYOUT_WINDOW)){
        sdlgui_window_close(&vwindow->window);
    }
}

static void vwindow_confirm_activate(vwindow_confirm_t *view,int confirm){
    if(view==NULL){
        return;
    }
    vwindow_confirm_callback_func callback=view->callback;
    view->callback=NULL;
    vwindow_close(&view->l);
    if(callback!=NULL){
        callback(view,confirm);
    }
}

static void vwindow_confirm_cancel_click(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        vwindow_confirm_activate((vwindow_confirm_t *)data,0);
    }
}

static void vwindow_confirm_accept_click(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        vwindow_confirm_activate((vwindow_confirm_t *)data,1);
    }
}

static float vwindow_theme_size(const char *key,float fallback){
    float size=theme_get_size(key);
    return size>0.0f?size:fallback;
}

vwindow_confirm_t *vwindow_confirm_create(void *parent,const char *title,
    const char *text,const char *checkbox,const char *cancel_text,const char *confirm_text,
    vwindow_confirm_callback_func callback,void *data){
    /* 窄模式的内容从下向上滑入；确认窗口不允许点背景直接关闭。 */
    float default_width=vwindow_theme_size("confirm.default_width",480.0f);
    float default_height=vwindow_theme_size("confirm.default_height",640.0f);
    float min_width=vwindow_theme_size("confirm.min_width",320.0f);
    float min_height=vwindow_theme_size("confirm.min_height",240.0f);
    vwindow_confirm_t *view=(vwindow_confirm_t *)vwindow_create(sizeof(*view),parent,title,
        SDLGUI_DEFAULT_WINDOW_FLAG,(int)SDL_roundf(min_width),(int)SDL_roundf(min_height),
        LAYOUT_SUBWINDOW_ENTER_BOTTOM,LAYOUT_SUBWINDOW_DISMISS_NONE,
        default_width,default_height,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    if(view==NULL){
        return NULL;
    }
    view->callback=callback;
    view->data=data;

    layout_window_t *previous=sdlgui_window_current();
    layout_window_t *window=vwindow_window(&view->l);
    layout_t *root=vwindow_root(&view->l);
    if(window==NULL||root==NULL||!sdlgui_window_set_current(window)){
        vwindow_discard(&view->l);
        return NULL;
    }
    if(!vwindow_is_embedded(&view->l)){
        window->forced_window_mode=LAYOUT_WINDOW_WIDE;
        layout_root_resize((int)layout_root_width(),(int)layout_root_height());
    }

    view->cancel=widget_button_create(root,140.0f,
        ALIGN_POS(ALIGN_END,ALIGN_END,-172.0f,-14.0f),ALIGN_SIZE_FIXED,
        cancel_text,vwindow_confirm_cancel_click,view
    );
    view->confirm=widget_button_create(root,140.0f,
        ALIGN_POS(ALIGN_END,ALIGN_END,-16.0f,-14.0f),ALIGN_SIZE_FIXED,
        confirm_text,vwindow_confirm_accept_click,view
    );
    if(view->cancel==NULL||view->confirm==NULL){
        sdlgui_window_set_current(previous);
        vwindow_discard(&view->l);
        return NULL;
    }

    float button_height=layout_base(view->cancel)->height;
    float reserved=72.0f;
    if(checkbox!=NULL){
        widget_checkbox_text_t *toggle=widget_checkbox_text_create(root,
            ALIGN_POS(ALIGN_START,ALIGN_END,24.0f,-(14.0f+button_height+8.0f)),
            ALIGN_SIZE_FIXED,checkbox,NULL,NULL
        );
        if(toggle==NULL){
            sdlgui_window_set_current(previous);
            vwindow_discard(&view->l);
            return NULL;
        }
        reserved=14.0f+button_height+8.0f+
            layout_base(&toggle->l)->height+12.0f;
        view->checkbox=toggle->checkbox;
        view->checkbox_text=toggle->text;
    }
    view->textbox=widget_textbox_create(root,
        SDL_max(1.0f,default_width-32.0f),
        SDL_max(1.0f,default_height-reserved-12.0f),
        ALIGN_POS(ALIGN_CENTER,ALIGN_START,0.0f,12.0f),
        ALIGN_SIZE_OFFSET(-32.0f,-(reserved+12.0f)),text
    );
    if(view->textbox==NULL){
        sdlgui_window_set_current(previous);
        vwindow_discard(&view->l);
        return NULL;
    }
    sdlgui_window_set_current(previous);
    return view;
}

static float vwindow_message_measure(TTF_Font *font,const char *message,float width){
    if(message==NULL||message[0]=='\0'||font==NULL){
        return font!=NULL&&TTF_GetFontHeight(font)>0?(float)TTF_GetFontHeight(font):1.0f;
    }
    draft_text_t *text=draft_create_text(ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED,font,
        (char *)message,width,0.0f,theme_get_text_color(TEXT_CONTEXT));
    float height=text!=NULL?text->height:0.0f;
    if(text!=NULL){
        draft_text_clear(text);
        free(text);
    }
    if(height<=0.0f&&font!=NULL&&TTF_GetFontHeight(font)>0){
        height=(float)TTF_GetFontHeight(font);
    }
    return SDL_max(1.0f,height);
}

static void vwindow_message_box_activate(vwindow_message_box_t *view,int confirm){
    if(view==NULL){
        return;
    }
    vwindow_message_box_callback_func callback=view->callback;
    view->callback=NULL;
    vwindow_close(&view->l);
    if(callback!=NULL){
        callback(view,confirm);
    }
}

static void vwindow_message_box_cancel_click(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        vwindow_message_box_activate((vwindow_message_box_t *)data,0);
    }
}

static void vwindow_message_box_confirm_click(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        vwindow_message_box_activate((vwindow_message_box_t *)data,1);
    }
}

vwindow_message_box_t *vwindow_message_box_create(void *parent,const char *title,
    const char *message,const char *cancel_text,const char *confirm_text,
    vwindow_message_box_callback_func callback,void *data){
    float width=vwindow_theme_size("message_box.width",240.0f);
    float width_offset=vwindow_theme_size("message_box.max_width_offset",0.85f);
    width_offset=SDL_min(1.0f,width_offset);
    float margin=16.0f;
    float gap=8.0f;
    float button_height=theme_get_size("button.height");
    if(button_height<1.0f){
        button_height=1.0f;
    }
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),
        theme_get_text_size(TEXT_CONTEXT));
    layout_window_t *owner=vwindow_parent_window(parent);
    if(owner==NULL){
        SDL_SetError(_("VWindow host window not found"));
        return NULL;
    }
    int embedded=owner->window_mode==LAYOUT_WINDOW_NARROW;
    float top=embedded?12.0f:8.0f;
    float bottom=embedded?12.0f:10.0f;
    float content_width=width;
    if(embedded){
        layout_t *owner_root=sdlgui_window_root(owner);
        float owner_width=owner_root!=NULL?owner_root->width:0.0f;
        content_width=SDL_max(1.0f,owner_width*width_offset);
    }
    float label_width=SDL_max(1.0f,content_width-margin*2.0f);
    float label_height=vwindow_message_measure(font,message,label_width);
    float content_height=top+label_height+gap+button_height+bottom;
    /* 消息框固定宽度和非可调整标志；高度按文本测量结果自适应。 */
    SDL_WindowFlags flags=SDLGUI_DEFAULT_WINDOW_FLAG&~SDL_WINDOW_RESIZABLE;
    vwindow_message_box_t *view=(vwindow_message_box_t *)vwindow_create(sizeof(*view),
        parent,title,flags,
        (int)SDL_roundf(width),(int)SDL_roundf(content_height),
        LAYOUT_SUBWINDOW_ENTER_BOTTOM,LAYOUT_SUBWINDOW_DISMISS_NONE,
        embedded?content_width:width,content_height,
        ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    if(view==NULL){
        return NULL;
    }
    view->callback=callback;
    view->data=data;

    layout_window_t *previous=sdlgui_window_current();
    layout_window_t *window=vwindow_window(&view->l);
    layout_t *root=vwindow_root(&view->l);
    if(window==NULL||root==NULL||!sdlgui_window_set_current(window)){
        vwindow_discard(&view->l);
        return NULL;
    }
    if(!vwindow_is_embedded(&view->l)){
        window->forced_window_mode=LAYOUT_WINDOW_WIDE;
        layout_root_resize((int)layout_root_width(),(int)layout_root_height());
    }
    if(vwindow_is_embedded(&view->l)){
        layout_subwindow_t *subwindow=(layout_subwindow_t *)&view->l;
        subwindow->duration=0;
        root->align_pos=ALIGN_POS_CENTER;
        root->align_size=ALIGN_SIZE(ALIGN_SCALE,ALIGN_FIXED,width_offset,content_height);
        layout_align((sublayout_t *)root);
    }
    float button_width=SDL_min(140.0f,
        (content_width-margin*2.0f-gap)/2.0f);
    if(button_width<1.0f){
        button_width=1.0f;
    }
    view->message=layout_label_create(root,label_width,label_height,
        ALIGN_POS(ALIGN_START,ALIGN_START,margin,top),
        ALIGN_SIZE(ALIGN_OFFSET,ALIGN_FIXED,-margin*2.0f,label_height),
        ALIGN_POS_TOP_LEFT,font,message,theme_get_text_color(TEXT_CONTEXT)
    );
    if(view->message!=NULL){
        view->message->text.selectable=1;
    }
    view->cancel=widget_button_create(root,button_width,
        ALIGN_POS(ALIGN_END,ALIGN_END,-(margin+button_width+gap),-bottom),
        ALIGN_SIZE_FIXED,cancel_text,vwindow_message_box_cancel_click,view
    );
    view->confirm=widget_button_create(root,button_width,
        ALIGN_POS(ALIGN_END,ALIGN_END,-margin,-bottom),ALIGN_SIZE_FIXED,
        confirm_text,vwindow_message_box_confirm_click,view
    );
    sdlgui_window_set_current(previous);
    if(view->message==NULL||view->cancel==NULL||view->confirm==NULL){
        vwindow_discard(&view->l);
        return NULL;
    }
    return view;
}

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
#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"
#include "sdlgui.h"
#include "sdlgui_app.h"
#include "sdlgui_internal.h"

#define TRUE 1
#define FALSE 0
#include "theme.h"
#include "input.h"
#include "CDS/darray.h"

const char *layout_type_name_layout(layout_type_t type){
    switch(type){
    case LAYOUT_DEFAULT: return "layout";
    case LAYOUT_WINDOW: return "layout_window";
    case LAYOUT_PROHIBITION: return "layout_prohibition";
    case LAYOUT_RECT: return "layout_rect";
    case LAYOUT_LABEL: return "layout_label";
    case LAYOUT_BUTTON: return "layout_button";
    case LAYOUT_LIST: return "layout_list";
    case LAYOUT_VLIST: return "layout_vlist";
    case LAYOUT_TAB: return "layout_tab";
    case LAYOUT_SUBWINDOW: return "layout_subwindow";
    default: return NULL;
    }
}

static int layout_traversable(const layout_t *l){
    return l->enable||l->children_when_disabled;
}

static int layout_mouse_traversable(const layout_t *l){
    return !l->suspended&&layout_traversable(l)&&(l->active||l->children_when_inactive);
}

static int layout_tab_event(void *p,layout_event_t ev,...);
static int layout_list_event(void *p,layout_event_t ev,...);
static int layout_vlist_event(void *p,layout_event_t ev,...);
static void layout_sublayout_draw_ex(sublayout_t *sl,int fade);
static void layout_subwindow_draw_fade(layout_subwindow_t *subwindow);

int layout_default_event(void *p,layout_event_t ev,...){
    if(ev!=LAYOUT_EV_UPDATE){
        return LAYOUT_EVENT_UNHANDLED;
    }
    layout_update(p);
    return 0;
}

layout_window_mode_t layout_window_mode(void){
    return sdlgui_current->window_mode;
}

void layout_set_wide_width(int width){
    sdlgui_current->state->wide_width=width>0?width:LAYOUT_DEFAULT_WIDE_WIDTH;
}

/* 普通子节点、标签页内容和列表项分别存储，统一遍历已实例化的节点。
 * 遍历期间回调不能增删节点。返回非空表示提前停止。 */
typedef layout_t *(*layout_visit_func)(layout_t *,int,const char *);

static layout_t *layout_walk(layout_t *l,layout_visit_func visit,int depth,const char *name){
    if(!l||l->delete_pending){
        return NULL;
    }
    layout_t *hit=visit(l,depth,name);
    for(size_t i=0;!hit&&i<l->son_size;i++){
        hit=layout_walk(l->sons[i],visit,depth+1,name);
    }
    if(hit){
        return hit;
    }
    if(layout_is(l,LAYOUT_TAB)){
        return layout_walk(&((layout_tab_t *)l)->to_draw,visit,depth+1,name);
    }else if(layout_is(l,LAYOUT_LIST)){
        layout_list_t *list=(layout_list_t *)l;
        for(size_t i=0;!hit&&i<list->sons.size;i++){
            hit=layout_walk(list->sons.arr[i],visit,depth+1,name);
        }
    }else if(layout_is(l,LAYOUT_VLIST)){
        layout_vlist_t *vlist=(layout_vlist_t *)l;
        for(size_t i=0;!hit&&i<vlist->generated;i++){
            hit=layout_walk(vlist->slots[i].item,visit,depth+1,name);
        }
    }
    return hit;
}

static layout_t *layout_match_name(layout_t *l,int depth,const char *name){
    (void)depth;
    return l->name&&strcmp(l->name,name)==0?l:NULL;
}

layout_t *layout_find(layout_t *root,const char *name){
    return name?layout_walk(root,layout_match_name,0,name):NULL;
}

static layout_t *layout_dump_node(layout_t *l,int depth,const char *name){
    (void)name;
    SDL_Log("%*s%s %s (%.0f,%.0f %.0fx%.0f)",depth*2,"",
        l->type?layout_type_name(l->type[0]):"?",l->name?l->name:"",l->x,l->y,l->width,l->height
    );
    return NULL;
}

void layout_dump(layout_t *root){
    layout_walk(root,layout_dump_node,0,NULL);
}

static layout_t *layout_broadcast_mode(layout_t *l,int depth,const char *name){
    (void)depth;
    (void)name;
    layout_dispatch(l,LAYOUT_EV_WINDOW_MODE_CHANGED);
    return NULL;
}

void layout_root_resize(int w,int h){
    if(w<=0||h<=0){
        return;
    }
    sdlgui_current->l.width=w;
    sdlgui_current->l.height=h;
    layout_window_mode_t next=sdlgui_current->forced_window_mode;
    if(next==LAYOUT_WINDOW_AUTO){
        next=w>=sdlgui_current->state->wide_width?LAYOUT_WINDOW_WIDE:LAYOUT_WINDOW_NARROW;
    }
    if(next!=sdlgui_current->window_mode){
        sdlgui_current->window_mode=next;
        layout_walk(&sdlgui_current->l,layout_broadcast_mode,0,NULL);
    }
}

void layout_root_mouse(void){
    selection_mouse_frame_begin();
    layout_mouse(&sdlgui_current->l);
    sdlgui_consume_wheel();   /* 滚轮增量只在本帧的鼠标遍历中生效 */
}

void layout_root_update(void){
    if(sdlgui_get_window()==NULL||sdlgui_current->renderer==NULL){
        return;
    }

    /* 布局一律用窗口的逻辑尺寸（点），鼠标事件坐标也是同一套坐标 */
    sdlgui_sync_render_geometry();

    int w=0,h=0;
    sdlgui_get_logical_size(&w,&h);
    if(w<=0||h<=0){
        if(!SDL_GetWindowSize(sdlgui_get_window(),&w,&h)){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Get size of window failed: %s"),SDL_GetError());
            return;
        }
    }
    if(w<=0||h<=0){
        return;   /* 最小化时保留上一次的布局尺寸 */
    }
    layout_root_resize(w,h);

    layout_root_mouse();
    layout_dispatch(&sdlgui_current->l,LAYOUT_EV_UPDATE);
    layout_update_sons((sublayout_t *)&sdlgui_current->l);
    widget_messages_update();
}
layout_t *layout_root_get(void){
    return &sdlgui_current->l;
}

float layout_root_width(void){
    return sdlgui_current->l.width;
}
float layout_root_height(void){
    return sdlgui_current->l.height;
}

static int layout_aligned_outside(const sublayout_t *l){
    return l->align_pos.horizon==ALIGN_BEFORE||l->align_pos.horizon==ALIGN_AFTER||
        l->align_pos.vertical==ALIGN_BEFORE||l->align_pos.vertical==ALIGN_AFTER;
}

/* 外侧子布局沿用祖先的裁剪区；普通子布局额外受当前布局边界裁剪。 */
static void layout_sublayout_draw_ex(sublayout_t *sl,int fade){
    if(sl==NULL){
        return;
    }
    layout_t *l=(layout_t *)sl;
    if(l->suspended||!layout_traversable(l)){
        return;
    }
    if(fade&&layout_is(l,LAYOUT_SUBWINDOW)){
        layout_subwindow_t *subwindow=(layout_subwindow_t *)l;
        if(subwindow->enter==LAYOUT_SUBWINDOW_ENTER_FADE&&subwindow->progress<1.0f){
            layout_subwindow_draw_fade(subwindow);
            return;
        }
    }

    SDL_Rect old;
    int had_clip=0;
    int visible=layout_clip_begin(l->x,l->y,l->width,l->height,&old,&had_clip);
    if(visible&&l->enable){
        layout_dispatch(sl,LAYOUT_EV_DRAW);
    }

    /* 延后绘制的子布局仍排在同级最后，保持原有覆盖顺序。 */
    for(uint8_t pass=0;pass<2;pass++){
        for(size_t i=0;i<l->son_size;i++){
            layout_t *child=l->sons[i];
            if(child==NULL||child->draw_last!=pass||(!l->enable&&l->overlay&&child!=l->overlay)){
                continue;
            }
            if(layout_aligned_outside((sublayout_t *)child)){
                if(visible){
                    layout_clip_end(&old,had_clip);
                }
                layout_sublayout_draw_ex((sublayout_t *)child,fade);
                if(visible){
                    visible=layout_clip_begin(l->x,l->y,l->width,l->height,&old,&had_clip);
                }
            }else if(visible){
                layout_sublayout_draw_ex((sublayout_t *)child,fade);
            }
        }
    }

    if(visible){
        layout_clip_end(&old,had_clip);
    }
}

static void layout_sublayout_draw(sublayout_t *sl){
    layout_sublayout_draw_ex(sl,1);
}

void layout_root_draw(void){
    selection_frame_begin();
    layout_sublayout_draw((sublayout_t *)&sdlgui_current->l);
    selection_frame_end();
    sdlgui_titlebar_draw(sdlgui_current);
}


void layout_rect_draw(void *p){
    layout_rect_t *rect=p;
    layout_t *l=&rect->l;
    SDL_FRect box={.x=l->x,.y=l->y,.w=l->width,.h=l->height};
    SDL_SetRenderDrawColor(sdlgui_current->renderer,
        (uint8_t)((rect->color>>24)&0xFF),
        (uint8_t)((rect->color>>16)&0xFF),
        (uint8_t)((rect->color>>8)&0xFF),
        (uint8_t)(rect->color&0xFF));
    SDL_RenderFillRect(sdlgui_current->renderer,&box);
    if((rect->border_color&0xFFu)!=0){
        SDL_SetRenderDrawColor(sdlgui_current->renderer,
            (uint8_t)((rect->border_color>>24)&0xFF),
            (uint8_t)((rect->border_color>>16)&0xFF),
            (uint8_t)((rect->border_color>>8)&0xFF),
            (uint8_t)(rect->border_color&0xFF));
        SDL_RenderRect(sdlgui_current->renderer,&box);
    }
}

const layout_type_t layout_type[]={LAYOUT_DEFAULT,TYPE_END};

void *layout_create(size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size){
    return layout_create_typed(layout_type,siz,parent,w,h,event,align_pos,align_size);
}

static void *layout_init_typed(const layout_type_t *type,void *memory,size_t siz,int need_free,
    layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size){
    if(memory==NULL||siz<sizeof(layout_t)){
        return NULL;
    }
    if(parent&&(!parent->son_resizable||parent->window_id!=sdlgui_current->l.window_id)){
        return NULL;
    }

    layout_t *new=memory;
    memset(new,0,siz);

    if(parent){
        layout_t **sons=realloc(parent->sons,(parent->son_size+1)*sizeof(layout_t*));
        if(sons==NULL){
            return NULL;
        }
        parent->sons=sons;
        parent->sons[parent->son_size]=new;
        parent->son_size++;
    }

    new->window_id=sdlgui_current->l.window_id;
    new->type=type?type:layout_type;
    new->enable=1;         // 新建的布局默认启用
    new->active=1;
    new->son_resizable=1;  // sons 数组是 realloc 出来的，可以继续增删、需要 free
    new->need_free=need_free;
    new->align_pos=align_pos;
    new->align_size=align_size;
    new->parent=(sublayout_t*)parent;   /* layout_t 与 sublayout_t 前缀相同，可互转 */
    new->width=w;
    new->height=h;
    new->event=event?event:layout_default_event;

    return new;
}

void *layout_create_typed(const layout_type_t *type,size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size){
    if(siz<sizeof(layout_t)){
        return NULL;
    }
    layout_t *new=malloc(siz);
    if(new==NULL){
        return NULL;
    }
    if(layout_init_typed(type,new,siz,1,parent,w,h,event,align_pos,align_size)==NULL){
        free(new);
        return NULL;
    }
    return new;
}

/* 从旧 parent 的 sons 中摘下，不释放布局本身 */
int layout_set_overlay(layout_t *parent,layout_t *child){
    if(!parent||(child&&child->parent!=(sublayout_t *)parent)){
        return 0;
    }
    if(parent->overlay==child){
        return 1;
    }
    if(child){
        if(parent->overlay){
            return 0;
        }
        parent->saved_active=parent->active;
        parent->saved_enable=parent->enable;
        parent->saved_disabled_children=parent->children_when_disabled;
        parent->saved_inactive_children=parent->children_when_inactive;
        parent->children_when_disabled=1;
        parent->children_when_inactive=1;
        parent->active=0;
    }else{
        parent->active=parent->saved_active;
        parent->enable=parent->saved_enable;
        parent->children_when_disabled=parent->saved_disabled_children;
        parent->children_when_inactive=parent->saved_inactive_children;
    }
    parent->overlay=child;
    return 1;
}

void layout_mouse_release(void){
    layout_t *owner=sdlgui_current->state->mouse_owner;
    if(owner==NULL){
        return;
    }
    sdlgui_current->state->mouse_owner=NULL;
    owner->mouse_tracking=0;
    if(layout_is(owner,WIDGET_CONTROL_BAR)){
        ((widget_control_bar_t *)owner)->dragging=0;
    }
}

static int layout_mouse_owner_valid(layout_t *owner){
    if(!owner->active||!owner->enable||!owner->event||owner->overlay){
        return 0;
    }
    /* 独占派发绕过普通遍历，仍须遵守祖先的挂起和模态限制。 */
    for(layout_t *l=owner;l;l=(layout_t *)l->parent){
        layout_t *parent=(layout_t *)l->parent;
        if(l->delete_pending||!layout_mouse_traversable(l)||
            (parent&&parent->overlay&&parent->overlay!=l)){
            return 0;
        }
    }
    return 1;
}

void layout_detach(layout_t *child){
    if(child==NULL||child->parent==NULL){
        return;
    }
    for(layout_t *l=sdlgui_current->state->mouse_owner;l;l=(layout_t *)l->parent){
        if(l==child){
            layout_mouse_release();
            break;
        }
    }
    layout_t *parent=(layout_t *)child->parent;
    if(parent->overlay==child){
        layout_set_overlay(parent,NULL);
    }
    for(size_t i=0;i<parent->son_size;i++){
        if(parent->sons[i]==child){
            memmove(&parent->sons[i],&parent->sons[i+1],
                    (parent->son_size-i-1)*sizeof(*parent->sons));
            parent->son_size--;
            break;
        }
    }
    child->parent=NULL;
}

/* 挂接到 parent；如果原来有 parent，会先从旧 parent 摘下 */
int layout_attach(layout_t *child,layout_t *parent){
    return child&&layout_attach_batch(parent,&child,1);
}

/* 先验证全部页面并一次分配空间，失败时保留原父子关系。允许空槽。 */
int layout_attach_batch(layout_t *parent,layout_t **children,size_t count){
    if(!parent||!parent->son_resizable||parent->window_id!=sdlgui_current->l.window_id){
        return 0;
    }
    size_t added=0;
    for(size_t i=0;i<count;i++){
        layout_t *child=children[i];
        if(!child){
            continue;
        }
        if(layout_is(child,LAYOUT_WINDOW)||child->window_id!=parent->window_id){
            return 0;
        }
        for(sublayout_t *p=(sublayout_t *)parent;p;p=p->parent){
            if(p==(sublayout_t *)child){
                return 0;
            }
        }
        added+=child->parent!=(sublayout_t *)parent;
    }
    if(!added){
        return 1;
    }
    if(added>SIZE_MAX/sizeof(*parent->sons)-parent->son_size){
        return 0;
    }
    layout_t **sons=realloc(parent->sons,(parent->son_size+added)*sizeof(*sons));
    if(sons==NULL){
        return 0;
    }
    parent->sons=sons;
    for(size_t i=0;i<count;i++){
        layout_t *child=children[i];
        if(!child||child->parent==(sublayout_t *)parent){
            continue;
        }
        layout_detach(child);
        parent->sons[parent->son_size++]=child;
        child->parent=(sublayout_t *)parent;
        layout_dispatch(child,LAYOUT_EV_PARENT_UPDATE);
    }
    return 1;
}

void layout_delete(layout_t *l){
    if(sdlgui_current->state->mouse_owner==l){
        layout_mouse_release();
    }
    if(sdlgui_current->state->scroll_gesture_target==l){
        sdlgui_current->state->scroll_gesture_target=NULL;
    }
    /* 逆序删除：后创建的子布局可能持有对先创建兄弟的回调/指针
     * （例如 tabs 会恢复外部 selector 的 callback），逆序能保证被引用的
     * 对象还活着；和构造顺序相反的析构也更符合栈式生命周期。 */
    for(size_t i=l->son_size;i>0;i--){
        layout_delete(l->sons[i-1]);
    }
    if(l->son_resizable){
        free(l->sons);
        l->sons=NULL;
    }
    layout_dispatch(l,LAYOUT_EV_CLEAR);
    if(l->need_free){
        free(l);
    }
}

void layout_update_sons(sublayout_t *sl){
    layout_t *l=(layout_t *)sl;

    if(!layout_traversable(l)){
        return;
    }
    /* 更新回调可能新增根消息，使父布局的 sons 数组重新分配。 */
    for(size_t i=0;i<l->son_size;i++){
        layout_t *son=l->sons[i];
        if(!son->delete_pending&&(!layout_traversable(son)||(!l->enable&&l->overlay&&son!=l->overlay))){
            continue;
        }
        if(!son->enable){
            /* 被覆盖的父布局仍须随窗口调整边界。 */
            layout_align((sublayout_t *)son);
        }else{
            layout_dispatch(son,LAYOUT_EV_UPDATE);
        }
        if(son->delete_pending){
            layout_detach(son);
            layout_delete(son);
            i--;
            continue;
        }
        if(l->x<layout_root_width()*2&&l->y<layout_root_height()*2&&l->x+l->width>-layout_root_width()*2&&l->y+l->height>-layout_root_height()*2){
            layout_update_sons((sublayout_t *)son);
        }
    }
}

static int layout_contains_mouse(const layout_t *l){
    if(l==NULL||l->width<0.0f||l->height<0.0f){
        return 0;
    }
    float mx=sdlgui_get_mouse_x();
    float my=sdlgui_get_mouse_y();
    return mx>=l->x&&mx<=l->x+l->width&&my>=l->y&&my<=l->y+l->height;
}

static int layout_mouse_button_down(void){
    const int *buttons=sdlgui_current->state->mouse_buttons;
    return buttons[0]||buttons[1]||buttons[2]||buttons[3]||buttons[4];
}

static int layout_prohibition_event(void *p,layout_event_t ev,...){
    if(ev!=LAYOUT_EV_MOUSE_UPDATE){
        return layout_default_event(p,ev);
    }
    if(layout_mouse_button_down()){
        sdlgui_current->state->mouse_owner=p;
    }else if(sdlgui_current->state->mouse_owner==p){
        layout_mouse_release();
    }
    return 0;
}

const layout_type_t layout_prohibition_type[]={LAYOUT_PROHIBITION,LAYOUT_DEFAULT,TYPE_END};

layout_prohibition_t *layout_prohibition_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size){
    layout_t *p=parent?parent:&sdlgui_current->l;
    return layout_create_typed(
        layout_prohibition_type,sizeof(layout_prohibition_t),p,w,h,
        layout_prohibition_event,align_pos,align_size
    );
}

layout_prohibition_t *layout_prohibition_create_fill(void *parent){
    layout_t *p=parent?parent:&sdlgui_current->l;
    return layout_prohibition_create(p,p->width,p->height,ALIGN_POS_CENTER,ALIGN_SIZE_FILL);
}

/* 普通子布局按创建顺序接收鼠标，先检查拦截层以免已有控件提前响应。 */
static int layout_prohibition_hit(layout_t *parent,int inside,int within_clip){
    if(!within_clip||!layout_mouse_button_down()){
        return 0;
    }
    for(size_t i=parent->son_size;i>0;i--){
        layout_t *child=parent->sons[i-1];
        if(!child||(parent->overlay&&parent->overlay!=child)||!layout_is(child,LAYOUT_PROHIBITION)||
            !child->enable||!child->active||child->suspended||child->delete_pending){
            continue;
        }
        layout_align((sublayout_t *)child);
        if((inside||layout_aligned_outside((sublayout_t *)child))&&layout_contains_mouse(child)){
            layout_dispatch(child,LAYOUT_EV_MOUSE_UPDATE);
            return 1;
        }
    }
    return 0;
}

/* 派发一个子布局的鼠标更新：
 * - 鼠标在子布局内：正常递归/调用 mouse
 * - 刚离开：额外调用一次，让 hover/按下状态能清掉
 * - 离开时左键仍按住：继续跟踪，直到松开；避免拖拽状态卡住
 * 其余情况不发送更新。 */
static void layout_mouse_dispatch(layout_t *son,int within_clip){
    if(sdlgui_current->state->mouse_owner||son==NULL||!layout_mouse_traversable(son)){
        return;
    }

    int was_inside=son->mouse_inside;
    int inside=within_clip&&layout_contains_mouse(son);
    son->mouse_inside=inside;

    if(layout_is(son,LAYOUT_PROHIBITION)){
        if(inside&&son->enable&&son->active){
            layout_dispatch(son,LAYOUT_EV_MOUSE_UPDATE);
        }
        return;
    }
    if(layout_prohibition_hit(son,inside,within_clip)){
        return;
    }
    int tracking=son->mouse_tracking;
    int button_down=sdlgui_get_mouse_left()!=0;
    int visit=inside||was_inside||tracking;
    for(size_t i=0;i<son->son_size;i++){
        layout_t *child=son->sons[i];
        if(child==NULL||(son->overlay&&child!=son->overlay)){
            continue;
        }
        int outside=layout_aligned_outside((sublayout_t *)child);
        if(visit||outside){
            layout_mouse_dispatch(child,outside?within_clip:inside);
        }
    }
    if(!visit||sdlgui_current->state->mouse_owner){
        return;
    }
    if(son->enable&&son->active&&!son->overlay){
        layout_dispatch(son,LAYOUT_EV_MOUSE_UPDATE);
    }

    if(inside){
        son->mouse_tracking=0;
    }else if(was_inside&&button_down){
        son->mouse_tracking=1;
    }else if(!button_down){
        son->mouse_tracking=0;
    }
}

/* (x,y) 下最内层的可滚动 list/tab；tab 的内容在 to_draw 里，单独递归。 */
static layout_t *layout_scroll_find(layout_t *l,float x,float y){
    if(l==NULL||l->suspended||!layout_traversable(l)||!l->enable){
        return NULL;
    }
    int inside=x>=l->x&&x<=l->x+l->width&&y>=l->y&&y<=l->y+l->height;
    if(!inside){
        return NULL;
    }

    if(layout_is(l,LAYOUT_TAB)){
        layout_tab_t *tab=(layout_tab_t *)l;
        layout_t *content=&tab->to_draw;
        for(size_t i=content->son_size;i>0;i--){
            layout_t *son=content->sons[i-1];
            if(son==NULL||son->delete_pending||!son->enable){
                continue;
            }
            layout_t *found=layout_scroll_find(son,x,y);
            if(found!=NULL){
                return found;
            }
        }
    }else if(!layout_is(l,LAYOUT_LIST)&&!layout_is(l,LAYOUT_VLIST)){
        for(size_t i=l->son_size;i>0;i--){
            layout_t *son=l->sons[i-1];
            if(son==NULL||son->delete_pending||!son->enable){
                continue;
            }
            layout_t *found=layout_scroll_find(son,x,y);
            if(found!=NULL){
                return found;
            }
        }
    }

    if(layout_is(l,WIDGET_TEXTBOX)){
        widget_slider_t *slider=((widget_textbox_t *)l)->slider;
        if(slider->all_height>slider->l.height){
            return l;
        }
    }
    if(layout_is(l,LAYOUT_LIST)&&((layout_list_t *)l)->can_be_slided){
        return l;
    }
    if(layout_is(l,LAYOUT_VLIST)&&((layout_vlist_t *)l)->can_be_slided){
        return l;
    }
    if(layout_is(l,LAYOUT_TAB)&&((layout_tab_t *)l)->can_be_slided){
        return l;
    }
    return NULL;
}

void layout_scroll_begin(float x,float y){
    sdlgui_current->state->scroll_gesture_target=layout_scroll_find(&sdlgui_current->l,x,y);
}

int layout_scroll_drag(float delta){
    layout_t *target=sdlgui_current->state->scroll_gesture_target;
    if(target==NULL||delta==0.0f){
        return 0;
    }
    /* 滚动前在原位置取消按压，避免移出可见区的卡片保留按下状态。 */
    if(sdlgui_get_mouse_left()){
        float x=sdlgui_get_mouse_x(),y=sdlgui_get_mouse_y();
        sdlgui_set_mouse_pos(-1,-1);
        sdlgui_set_mouse_button(0,0,0,0,0);
        layout_root_mouse();
        sdlgui_set_mouse_pos(x,y);
    }
    if(layout_is(target,WIDGET_TEXTBOX)){
        widget_slider_t *slider=((widget_textbox_t *)target)->slider;
        widget_slider_set(slider,slider->offset+delta);
        return 1;
    }
    if(layout_is(target,LAYOUT_LIST)){
        layout_list_t *list=(layout_list_t *)target;
        layout_list_set_slide(list,layout_list_get_slide(list)+delta);
        return 1;
    }
    if(layout_is(target,LAYOUT_VLIST)){
        layout_vlist_t *vlist=(layout_vlist_t *)target;
        layout_vlist_set_slide(vlist,layout_vlist_get_slide(vlist)+delta);
        return 1;
    }
    if(layout_is(target,LAYOUT_TAB)){
        layout_tab_t *tab=(layout_tab_t *)target;
        layout_tab_set_slide(tab,tab->now+delta);
        return 1;
    }
    return 0;
}

void layout_scroll_end(void){
    sdlgui_current->state->scroll_gesture_target=NULL;
}

int layout_scroll_at(float x,float y,float delta){
    layout_scroll_begin(x,y);
    int handled=layout_scroll_drag(delta);
    layout_scroll_end();
    return handled;
}

void layout_mouse(void *p){
    layout_t *l=p;
    if(l==NULL){
        return;
    }

    sdlgui_window_state_t *state=sdlgui_current->state;
    int left=sdlgui_get_mouse_left();
    state->mouse_left_pressed=left&&!state->mouse_last_left;
    state->mouse_last_left=left;
    layout_t *owner=state->mouse_owner;
    if(owner){
        if(layout_mouse_owner_valid(owner)){
            int result=layout_dispatch(owner,LAYOUT_EV_MOUSE_UPDATE);
            /* 回调可能已经删除控件或主动释放所有权。 */
            if(state->mouse_owner==owner&&(result==LAYOUT_EVENT_UNHANDLED||!layout_mouse_owner_valid(owner))){
                layout_mouse_release();
            }
            return;
        }
        layout_mouse_release();
    }
    if(!layout_mouse_traversable(l)){
        return;
    }
    if(layout_prohibition_hit(l,1,1)){
        return;
    }
    layout_t *selection_overlay=NULL;
    if(l==&sdlgui_current->l){
        sdlgui_current->state->mouse_captured=0;
        /* 把手控件优先接收鼠标，命中后本帧不再派发给其他根子节点。 */
        if(l->overlay==NULL&&sdlgui_current->state->selection_overlay!=NULL){
            selection_overlay=sdlgui_current->state->selection_overlay;
            layout_mouse_dispatch(selection_overlay,1);
            if(sdlgui_current->state->mouse_captured){
                return;
            }
        }
        layout_input_root_mouse();
    }

    for(size_t i=0;i<l->son_size;i++){
        if(l->sons[i]==selection_overlay){
            continue;
        }
        if(!l->overlay||l->sons[i]==l->overlay){
            layout_mouse_dispatch(l->sons[i],1);
        }
    }
}



void layout_set_animation(layout_t *layout,int enabled){
    if(layout==NULL){
        return;
    }
    layout->animating=enabled!=0;
    layout->animation_start=enabled?SDL_GetTicks():0;
}

void layout_update(void *p){
    layout_t *layout=p;
    if(layout==NULL){
        return;
    }
    layout_align((sublayout_t *)layout);
    if(layout->enable&&layout->animating){
        layout_dispatch(layout,LAYOUT_EV_ANIMATE);
    }
}

static int layout_rect_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: layout_rect_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_update(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t layout_rect_type[]={LAYOUT_RECT,LAYOUT_DEFAULT,TYPE_END};

layout_rect_t *layout_rect_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,uint32_t color){
    layout_t *p=parent?parent:&sdlgui_current->l;
    layout_rect_t *r=layout_create_typed(layout_rect_type,sizeof(layout_rect_t),p,w,h,layout_rect_event,align_pos,align_size);
    if(r){
        r->color=color;
    }
    return r;
}


/* label 的尺寸变化时，文字要按新的宽度重新换行、按新的高度裁剪。
 * 清掉旧缓存，下一次 draft_draw_text() 会用新限制重建。 */
static void layout_label_sync_limits(layout_label_t *label){
    if(label==NULL){
        return;
    }
    /* 单行渐隐使用完整纹理，宽度变化只改变可见范围，避免按词换行。 */
    float width=label->fade_end?0.0f:label->l.width;
    if(label->text.width_limit!=width||
       label->text.height_limit!=label->l.height){
        label->text.width_limit=width;
        label->text.height_limit=label->l.height;
        draft_text_clear(&label->text);
    }
}

static void layout_label_update(void *p){
    layout_label_t *label=p;
    if(label==NULL){
        return;
    }
    layout_update(&label->l);
    layout_label_sync_limits(label);
}

static void layout_label_draw_faded(layout_label_t *label){
    draft_text_t *text=&label->text;
    layout_align((sublayout_t *)text);
    float scale=sdlgui_get_scale();
    int width=(int)SDL_floorf(label->l.width*scale);
    if(width<=0){
        return;
    }

    /* 超宽时即使来源标签靠右对齐也保留开头。按物理像素切分尾部，
     * 直接调制文字透明度，避免用底色覆盖或在高分屏产生接缝。 */
    int fade=SDL_min(width,(int)SDL_ceilf(24.0f*scale));
    int solid=width-fade;
    float left=draft_snap_pixel(label->l.x);
    SDL_FRect src={.x=0,.y=text->cache_top,.w=solid,.h=text->height*scale};
    SDL_FRect dst={.x=left,.y=draft_snap_pixel(text->y),.w=solid/scale,.h=text->height};
    SDL_FRect box={left,dst.y,width/scale,dst.h};
    selection_text_draw(text,box);
    if(solid>0){
        SDL_RenderTexture(sdlgui_current->renderer,text->cache,&src,&dst);
    }
    src.w=1.0f;
    dst.w=1.0f/scale;
    for(int i=0;i<fade;i++){
        src.x=solid+i;
        dst.x=left+src.x/scale;
        SDL_SetTextureAlphaMod(text->cache,(uint8_t)(255*(fade-i-1)/fade));
        SDL_RenderTexture(sdlgui_current->renderer,text->cache,&src,&dst);
    }
    SDL_SetTextureAlphaMod(text->cache,255);
}

void layout_label_draw(void *p){
    layout_label_t *label=p;
    if(label==NULL||sdlgui_current->renderer==NULL){
        return;
    }

    layout_align((sublayout_t *)label);
    layout_label_sync_limits(label);
    /* 首次显示或缩放后，先取得新文字尺寸，再由 draft 按 text_align 定位。 */
    if(!label->text.can_change&&label->text.cache==NULL){
        draft_text_rebuild_cache(&label->text);
    }
    if(label->fade_end&&label->text.cache!=NULL&&label->text.width>label->l.width){
        layout_label_draw_faded(label);
    }else{
        draft_draw_text(&label->text);
    }
}

static void layout_label_clear(void *p){
    layout_label_t *label=p;
    if(label==NULL){
        return;
    }
    draft_text_clear(&label->text);
    free(label->text.context);
    label->text.context=NULL;
}

static int layout_label_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: layout_label_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_label_update(p);return 0;
    case LAYOUT_EV_CLEAR: layout_label_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t layout_label_type[]={LAYOUT_LABEL,LAYOUT_DEFAULT,TYPE_END};

layout_label_t *layout_label_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    align_pos_t text_align,TTF_Font *font,const char *context,uint32_t color){
    if(font==NULL||w<=0.0f||h<=0.0f){
        return NULL;
    }

    const char *text=context!=NULL?context:"";
    size_t length=strlen(text);
    char *copy=malloc(length+1);
    if(copy==NULL){
        return NULL;
    }
    memcpy(copy,text,length+1);

    layout_t *p=parent?parent:&sdlgui_current->l;
    layout_label_t *label=layout_create_typed(layout_label_type,
        sizeof(*label),
        p,
        w,
        h,
        layout_label_event,
        align_pos,align_size
    );
    if(label==NULL){
        free(copy);
        return NULL;
    }

    draft_text_init(&label->text,text_align,ALIGN_SIZE_FIXED,font,copy,w,h,color);
    label->text.parent=(sublayout_t *)&label->l;

    layout_label_update(label);
    return label;
}

int layout_button_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_UPDATE: layout_update(p);return 0;
    case LAYOUT_EV_CLEAR: layout_button_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: layout_button_mouse(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

/* 基础布局由 layout_create_typed 初始化。单个判定框和可变参数共用同一套状态。 */
static void layout_button_bind(layout_button_t *l,button_callback_func callback,void *data,bbox_t **boxes,size_t count){
    /* 默认要求按下和松开都命中按钮，拖出后松开只清除悬停状态。 */
    l->need_bounce=2;
    l->status=BUTTON_STATUS_OUT;
    l->callback=callback;
    l->data=data;
    l->sublayout_resizable=1;
    l->bboxes=boxes;
    l->bboxes_size=count;
    for(size_t i=0;i<count;i++){
        boxes[i]->parent=(sublayout_t *)l;
    }
}

int layout_button_init(layout_button_t *button,button_callback_func callback,void *data,bbox_t *bbox){
    if(!bbox){
        return 0;
    }
    bbox_t **boxes=malloc(sizeof(*boxes));
    if(!boxes){
        return 0;
    }
    boxes[0]=bbox;
    layout_button_bind(button,callback,data,boxes,1);
    return 1;
}

const layout_type_t layout_button_type[]={LAYOUT_BUTTON,LAYOUT_DEFAULT,TYPE_END};

layout_button_t *layout_button_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,button_callback_func callback,void *data,...){
    layout_t *p=parent?parent:&sdlgui_current->l;
    layout_button_t *l=layout_create_typed(layout_button_type,sizeof(layout_button_t),p,w,h,layout_button_event,align_pos,align_size);
    if(l==NULL){
        return NULL;
    }

    va_list arg;
    va_start(arg,data);
    darray_t(bbox_t*) bboxes;
    da_init(&bboxes);
    bbox_t *bbox=NULL;
    while((bbox=va_arg(arg,bbox_t*))!=NULL){
        if(da_add(sizeof(bbox),&bboxes,&bbox)!=0){
            va_end(arg);
            da_clear(&bboxes);
            layout_detach(&l->l);
            layout_delete(&l->l);
            return NULL;
        }
    }
    va_end(arg);
    layout_button_bind(l,callback,data,bboxes.arr,bboxes.size);
    return l;
}

layout_button_t *layout_button_create_rect(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    button_callback_func callback,void *data){
    bbox_default_t *bbox=bbox_create_default(
        bbox_check_rect,ALIGN_POS_CENTER,ALIGN_SIZE_FILL,w,h);
    if(bbox==NULL){
        return NULL;
    }
    layout_button_t *button=layout_button_create(
        parent,w,h,align_pos,align_size,callback,data,bbox,NULL);
    if(button==NULL){
        free(bbox);
        return NULL;
    }
    return button;
}

void layout_button_clear(void *p){
    layout_button_t *l=p;
    if(l->sublayout_resizable){
        for(size_t i=0;i<l->bboxes_size;i++){
            free(l->bboxes[i]);
        }
        free(l->bboxes);
        l->bboxes=NULL;
        l->bboxes_size=0;
    }
}

static void layout_button_update_status(layout_button_t *l,button_status_t status){
    if(l->status==status){
        return;
    }
    l->status=status;
    if(l->callback!=NULL){
        l->callback((int)status,l->data);
    }
}

/* 鼠标事件可能发生在 layout_update_sons() 之前，先把自身及祖先布局位置算对 */
static void layout_update_ancestors(sublayout_t *sl){
    if(sl->parent!=NULL){
        layout_update_ancestors(sl->parent);
    }
    layout_align(sl);
}

void layout_button_mouse(void *p){
    layout_button_t *l=p;

    layout_update_ancestors((sublayout_t *)&l->l);

    int hover=FALSE;
    for(size_t i=0;i<l->bboxes_size;i++){
        bbox_t *bbox=l->bboxes[i];
        if(bbox!=NULL&&bbox->check(bbox,sdlgui_get_mouse_x(),sdlgui_get_mouse_y())){
            hover=TRUE;
            break;
        }
    }

    int pressed=sdlgui_get_mouse_left()!=0;
    int was_pressed=l->left_last_state!=0;
    int was_hover=l->hover_last!=0;
    int trigger=FALSE;

    if(pressed&&!was_pressed){
        /* 只有按下那一刻鼠标已经在按钮内，才算按下按钮。
         * 按住左键从按钮外拖进来时 was_hover=0，不能产生 click/confirm。 */
        l->pressed_inside=(hover&&was_hover)?1u:0u;
        if(l->need_bounce==0&&hover&&was_hover){
            trigger=TRUE;
        }
    }else if(!pressed&&was_pressed){
        if(l->need_bounce==1&&l->pressed_inside){
            trigger=TRUE;
        }else if(l->need_bounce==2&&l->pressed_inside&&hover){
            trigger=TRUE;
        }
        l->pressed_inside=0;
    }

    l->left_last_state=pressed?1u:0u;
    l->hover_last=hover?1u:0u;

    if(trigger){
        layout_button_update_status(l,BUTTON_STATUS_TRIGGER);
    }else if(hover){
        layout_button_update_status(l,BUTTON_STATUS_HOVER);
    }else{
        layout_button_update_status(l,BUTTON_STATUS_OUT);
    }
    /* 子布局的鼠标遍历由 layout_mouse() 统一继续，这里不递归 */
}




#define LIST_WHEEL_STEP 32.0f

/* list 的子布局存放在自己的 sons 里，不进入 layout_t.sons，
 * 所以通用的 layout_update_sons()/layout_mouse()/layout_root_draw() 不会遍历它们。
 * 每个子布局的 parent 指向前一个子布局，第一个子布局的 parent 临时指向
 * list 自身；list 自己负责从当前起点开始按可见性更新/绘制/处理鼠标。 */

static float layout_list_item_extent(const layout_list_t *l,const layout_t *item){
    return l->direction?item->width:item->height;
}

static float layout_list_view_extent(const layout_list_t *l){
    return l->direction?l->l.width:l->l.height;
}

/* 内容总长度包含前/后留白，滚动范围和滑块都按这个长度计算。 */
static float layout_list_content_extent(const layout_list_t *l){
    float total=l->front_offset+l->back_offset;
    for(size_t i=0;i<l->sons.size;i++){
        total+=layout_list_item_extent(l,l->sons.arr[i]);
    }
    return total;
}

static float layout_list_scroll_offset(const layout_list_t *l){
    float offset=l->start;
    if(l->i>l->sons.size){
        return offset;
    }
    for(size_t i=0;i<l->i;i++){
        offset+=layout_list_item_extent(l,l->sons.arr[i]);
    }
    return offset;
}

/* 把绝对滚动量换算回 (i,start)：i 是第一个可见子布局，
 * start 是它相对 list 起点已经滚过去的距离。 */
static void layout_list_set_scroll_offset(layout_list_t *l,float offset){
    if(l->sons.size==0){
        l->i=0;
        l->start=0.0f;
        return;
    }
    if(offset<0.0f){
        offset=0.0f;
    }

    /* start 是相对当前 item 的滚动量；front_offset 由
     * layout_list_set_start_align() 负责把第 0 个 item 整体下移。 */
    size_t i=0;
    while(i+1<l->sons.size){
        float extent=layout_list_item_extent(l,l->sons.arr[i]);
        if(extent>0.0f&&offset>=extent){
            offset-=extent;
            i++;
        }else{
            break;
        }
    }
    l->i=i;
    l->start=offset;
}

static void layout_list_refresh_slidable(layout_list_t *l){
    float content=layout_list_content_extent(l);
    float view=layout_list_view_extent(l);
    l->can_be_slided=(content>view+0.5f)?1:0;
    if(!l->can_be_slided){
        l->i=0;
        l->start=0.0f;
    }
}

static void layout_list_clamp_scroll(layout_list_t *l,float offset){
    float content=layout_list_content_extent(l);
    float view=layout_list_view_extent(l);
    float max_offset=content-view;
    if(max_offset<0.0f){
        max_offset=0.0f;
    }
    if(offset<0.0f){
        offset=0.0f;
    }else if(offset>max_offset){
        offset=max_offset;
    }
    layout_list_set_scroll_offset(l,offset);
}

static int layout_list_item_after_view(const layout_list_t *l,const layout_t *item){
    if(l->direction){
        return item->x>=l->l.x+l->l.width;
    }
    return item->y>=l->l.y+l->l.height;
}

static int layout_list_item_before_view(const layout_list_t *l,const layout_t *item){
    if(l->direction){
        return item->x+item->width<=l->l.x;
    }
    return item->y+item->height<=l->l.y;
}

/* 第一个子布局对齐到 list：沿延伸方向再减去 start。 */
static void layout_list_set_start_align(layout_list_t *l,layout_t *item){
    float offset=l->front_offset-l->start;
    item->align_pos=ALIGN_POS(ALIGN_START,ALIGN_START,l->direction?offset:0,l->direction?0:offset);
}

/* 后续子布局对齐到前一个：横向排就放在右边，纵向排就放在下边。 */
static void layout_list_set_next_align(layout_list_t *l,layout_t *item){
    item->align_pos=l->direction?ALIGN_POS(ALIGN_AFTER,ALIGN_START,0,0):
        ALIGN_POS(ALIGN_START,ALIGN_AFTER,0,0);
}

int layout_list_add(layout_list_t *l,layout_t *item){
    if(!l||!item||layout_is(item,LAYOUT_WINDOW)||item->window_id!=l->l.window_id){
        return 0;
    }

    if(da_add(sizeof(item),&l->sons,&item)!=0){
        return 0;
    }

    layout_detach(item);
    size_t index=l->sons.size-1;
    if(index==0){
        item->parent=(sublayout_t *)&l->l;
        layout_list_set_start_align(l,item);
    }else{
        item->parent=(sublayout_t *)l->sons.arr[index-1];
        layout_list_set_next_align(l,item);
    }
    return 1;
}

static int layout_list_mouse_inside(const layout_list_t *l){
    float x=sdlgui_get_mouse_x();
    float y=sdlgui_get_mouse_y();
    return x>=l->l.x&&x<=l->l.x+l->l.width
        && y>=l->l.y&&y<=l->l.y+l->l.height;
}

static void layout_list_handle_wheel(layout_list_t *l){
    if(l->sons.size==0||!layout_list_mouse_inside(l)){
        return;
    }
    layout_list_refresh_slidable(l);
    if(!l->can_be_slided){
        return;
    }

    float delta;
    if(l->direction){
        /* 触摸板横向滚动优先；普通滚轮竖向滚动也映射为横向。 */
        delta=sdlgui_get_mouse_wheel_x()-sdlgui_get_mouse_wheel_y();
    }else{
        delta=-sdlgui_get_mouse_wheel_y();
    }
    if(delta==0.0f){
        return;
    }

    layout_list_clamp_scroll(l,layout_list_scroll_offset(l)+delta*LIST_WHEEL_STEP);
    sdlgui_consume_wheel();
}

/* 把从 i 开始的可见子布局排好。start 子布局的 parent 临时指向 list，
 * 后续子布局按 parent 链依次对齐；一旦某个子布局完全离开视口就停止。 */
static void layout_list_begin(layout_list_t *l){
    layout_update(&l->l);
    if(l->sons.size==0){
        return;
    }

    layout_list_refresh_slidable(l);
    if(l->i>=l->sons.size){
        l->i=l->sons.size-1;
    }
    layout_list_clamp_scroll(l,layout_list_scroll_offset(l));

    layout_t *prev=NULL;
    for(size_t i=l->i;i<l->sons.size;i++){
        layout_t *item=l->sons.arr[i];
        if(i==l->i){
            item->parent=(sublayout_t *)&l->l;
            layout_list_set_start_align(l,item);
        }else{
            item->parent=(sublayout_t *)prev;
            layout_list_set_next_align(l,item);
        }

        if(!item->enable){
            layout_align((sublayout_t *)item);
        }else{
            layout_dispatch(item,LAYOUT_EV_UPDATE);
        }
        layout_update_sons((sublayout_t *)item);
        prev=item;

        if(layout_list_item_after_view(l,item)){
            break;
        }
    }
}

/* start 子布局在正常链里的 parent 是前一个；操作结束后恢复，
 * 下次它作为后续子布局时仍能按链定位。 */
static void layout_list_end(layout_list_t *l){
    if(l->sons.size==0||l->i==0||l->i>=l->sons.size){
        return;
    }
    l->sons.arr[l->i]->parent=(sublayout_t *)l->sons.arr[l->i-1];
}

static int layout_list_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: layout_list_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_list_update(p);return 0;
    case LAYOUT_EV_CLEAR: layout_list_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: layout_list_mouse(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t layout_list_type[]={LAYOUT_LIST,LAYOUT_DEFAULT,TYPE_END};

layout_list_t *layout_list_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,int direction,...){
    layout_t *parent_layout=parent?parent:&sdlgui_current->l;
    layout_list_t *l=layout_create_typed(layout_list_type,
        sizeof(layout_list_t),parent_layout,w,h,layout_list_event,align_pos,align_size);
    if(l==NULL){
        return NULL;
    }

    l->direction=direction?1u:0u;
    l->can_be_slided=0;
    l->front_offset=0.0f;
    l->back_offset=0.0f;
    da_init(&l->sons);
    l->i=0;
    l->start=0.0f;

    va_list arg;
    va_start(arg,direction);

    layout_t *layout=NULL;
    while((layout=va_arg(arg,layout_t*))!=NULL){
        if(da_add(sizeof(layout_t*),&l->sons,&layout)!=0){
            break;
        }

        /* 子布局从原 parent 摘下，改由 list 自己持有；不再挂到 l->l.sons。 */
        layout_detach(layout);
        size_t index=l->sons.size-1;

        if(index==0){
            layout->parent=(sublayout_t *)&l->l;
            layout_list_set_start_align(l,layout);
        }else{
            layout->parent=(sublayout_t *)l->sons.arr[index-1];
            layout_list_set_next_align(l,layout);
        }
    }

    va_end(arg);
    layout_list_refresh_slidable(l);
    return l;
}

void layout_list_clear(void *p){
    layout_list_t *l=p;
    if(l==NULL){
        return;
    }
    /* 后一项借用前一项作为对齐父节点，输入框析构时仍须沿父链查找窗口。 */
    for(size_t i=l->sons.size;i>0;i--){
        layout_delete(l->sons.arr[i-1]);
    }
    da_clear(&l->sons);
    l->i=0;
    l->start=0.0f;
    l->can_be_slided=0;
}

void layout_list_slide(layout_list_t *l,float off){
    if(l==NULL||!l->can_be_slided||off==0.0f){
        return;
    }
    layout_list_clamp_scroll(l,layout_list_scroll_offset(l)+off);
}

float layout_list_get_slide(const layout_list_t *l){
    if(l==NULL||!l->can_be_slided){
        return 0.0f;
    }
    return layout_list_scroll_offset(l);
}

float layout_list_get_content_height(const layout_list_t *l){
    return l!=NULL?layout_list_content_extent(l):0.0f;
}

void layout_list_set_slide(layout_list_t *l,float offset){
    if(l==NULL||!l->can_be_slided){
        return;
    }
    layout_list_clamp_scroll(l,offset);
}

void layout_list_update(void *p){
    layout_list_t *l=p;
    if(l==NULL){
        return;
    }
    layout_list_begin(l);
    layout_list_end(l);
}

void layout_list_draw(void *p){
    layout_list_t *l=p;
    if(l==NULL||l->sons.size==0){
        return;
    }

    for(size_t i=l->i;i<l->sons.size;i++){
        layout_t *item=l->sons.arr[i];
        if(layout_list_item_after_view(l,item)){
            break;
        }
        if(!layout_list_item_before_view(l,item)){
            layout_sublayout_draw((sublayout_t *)item);
        }
    }
}

void layout_list_mouse(void *p){
    layout_list_t *l=p;
    if(l==NULL){
        return;
    }

    layout_update_ancestors((sublayout_t *)&l->l);

    int inside=layout_list_mouse_inside(l);
    if(inside){
        layout_list_handle_wheel(l);
    }

    layout_list_begin(l);

    for(size_t i=l->i;i<l->sons.size;i++){
        layout_t *item=l->sons.arr[i];
        if(layout_list_item_after_view(l,item)){
            break;
        }
        if(layout_list_item_before_view(l,item)){
            continue;
        }
        layout_mouse_dispatch(item,inside);
    }
    layout_list_end(l);

    /* 只有可滚动的 list 才消费滚轮；can_be_slided=0 时留给其他布局 */
    if(inside&&l->can_be_slided){
        sdlgui_consume_wheel();
    }
}

/* ---- 虚拟列表：只生成并保存视口附近的项目 ---- */

static float layout_vlist_view_extent(const layout_vlist_t *l){
    return l->direction?l->l.width:l->l.height;
}

static float layout_vlist_total_extent(const layout_vlist_t *l){
    if(l->offsets!=NULL){
        return l->offsets[l->count];
    }
    return (float)l->count*l->item_extent;
}

static float layout_vlist_item_offset(const layout_vlist_t *l,size_t index){
    if(l->offsets!=NULL){
        return l->offsets[index<l->count?index:l->count];
    }
    return (float)index*l->item_extent;
}

static float layout_vlist_content_extent(const layout_vlist_t *l){
    return l->front_offset+l->back_offset+layout_vlist_total_extent(l);
}

static float layout_vlist_max_slide(const layout_vlist_t *l){
    float max=layout_vlist_content_extent(l)-layout_vlist_view_extent(l);
    return max>0.0f?max:0.0f;
}

static void layout_vlist_refresh_slidable(layout_vlist_t *l){
    l->can_be_slided=layout_vlist_content_extent(l)>layout_vlist_view_extent(l)+0.5f;
    float max=layout_vlist_max_slide(l);
    if(l->slide<0.0f){
        l->slide=0.0f;
    }else if(l->slide>max){
        l->slide=max;
    }
}

/* 计算当前视口覆盖的逻辑索引范围；项目沿排列方向等长。 */
static int layout_vlist_visible_range(const layout_vlist_t *l,size_t *first,size_t *last){
    if(l==NULL||l->count==0){
        return 0;
    }
    if(l->offsets==NULL&&l->item_extent<=0.0f){
        return 0;
    }
    float view=layout_vlist_view_extent(l);
    if(view<=0.0f){
        return 0;
    }

    /* base 是逻辑内容起点在视口内的坐标（可能为负）。 */
    float base=l->slide-l->front_offset;
    size_t first_index=0;
    size_t last_index=0;
    if(l->offsets!=NULL){
        float end=base+view;
        size_t lo=0;
        size_t hi=l->count;
        while(lo<hi){
            size_t mid=lo+(hi-lo)/2;
            if(l->offsets[mid+1]>base){
                hi=mid;
            }else{
                lo=mid+1;
            }
        }
        if(lo>=l->count){
            return 0;
        }
        first_index=lo;
        lo=0;
        hi=l->count;
        while(lo<hi){
            size_t mid=lo+(hi-lo)/2;
            if(l->offsets[mid]>=end){
                hi=mid;
            }else{
                lo=mid+1;
            }
        }
        if(lo==0){
            return 0;
        }
        last_index=lo-1;
    }else{
        if(base>0.0f){
            float q=base/l->item_extent;
            if(q>=(float)l->count){
                return 0;
            }
            first_index=(size_t)SDL_floorf(q);
            if(first_index>=l->count){
                return 0;
            }
        }
        float end=(view+base)/l->item_extent;
        if(end<=0.0f){
            return 0;
        }
        last_index=(size_t)SDL_ceilf(end);
        if(last_index==0){
            return 0;
        }
        last_index--;
    }
    if(last_index>=l->count){
        last_index=l->count-1;
    }
    if(last_index<first_index){
        return 0;
    }

    *first=first_index;
    *last=last_index;
    return 1;
}

static int layout_vlist_find_slot(const layout_vlist_t *l,size_t index,size_t *pos){
    for(size_t i=0;i<l->generated;i++){
        if(l->slots[i].item!=NULL&&l->slots[i].index==index){
            if(pos!=NULL){
                *pos=i;
            }
            return 1;
        }
    }
    return 0;
}

static void layout_vlist_remove_slot(layout_vlist_t *l,size_t pos){
    if(l==NULL||pos>=l->generated){
        return;
    }
    layout_t *item=l->slots[pos].item;
    l->generated--;
    if(pos!=l->generated){
        l->slots[pos]=l->slots[l->generated];
    }
    l->slots[l->generated].item=NULL;
    l->slots[l->generated].index=0;
    if(item!=NULL){
        layout_delete(item);
    }
}

/* 淘汰一个不在当前可见范围内的缓存项，优先淘汰离视口最远的。 */
static int layout_vlist_evict(layout_vlist_t *l,int has_visible,size_t first,size_t last){
    int found=0;
    size_t best=0;
    float best_dist=0.0f;
    for(size_t i=0;i<l->generated;i++){
        size_t index=l->slots[i].index;
        if(has_visible&&index>=first&&index<=last){
            continue;
        }
        float dist=0.0f;
        if(has_visible){
            dist=index<first?(float)(first-index):(float)(index-last);
        }
        if(!found||dist>best_dist){
            found=1;
            best=i;
            best_dist=dist;
        }
    }
    if(!found){
        return 0;
    }
    layout_vlist_remove_slot(l,best);
    return 1;
}

static void layout_vlist_sync(layout_vlist_t *l){
    if(l==NULL){
        return;
    }
    layout_vlist_refresh_slidable(l);

    size_t first=0;
    size_t last=0;
    int has_visible=layout_vlist_visible_range(l,&first,&last);
    if(!has_visible){
        return;
    }

    for(size_t index=first;;index++){
        size_t pos=0;
        if(!layout_vlist_find_slot(l,index,&pos)){
            if(l->generated>=l->max_generated&&!layout_vlist_evict(l,1,first,last)){
                break;
            }
            if(l->create_item==NULL){
                break;
            }
            layout_t *item=l->create_item(index,l->data);
            if(item!=NULL){
                layout_detach(item);
                item->parent=(sublayout_t *)&l->l;
                l->slots[l->generated].item=item;
                l->slots[l->generated].index=index;
                l->generated++;
            }
        }
        if(index==last){
            break;
        }
    }

    for(size_t index=first;;index++){
        size_t pos=0;
        if(layout_vlist_find_slot(l,index,&pos)){
            layout_t *item=l->slots[pos].item;
            float offset=l->front_offset+layout_vlist_item_offset(l,index)-l->slide;
            item->parent=(sublayout_t *)&l->l;
            item->align_pos=l->direction?
                ALIGN_POS(ALIGN_START,ALIGN_START,offset,0.0f):
                ALIGN_POS(ALIGN_START,ALIGN_START,0.0f,offset);
            if(!item->enable){
                layout_align((sublayout_t *)item);
            }else{
                layout_dispatch(item,LAYOUT_EV_UPDATE);
            }
            layout_update_sons((sublayout_t *)item);
        }
        if(index==last){
            break;
        }
    }
}

void layout_vlist_update(void *p){
    layout_vlist_t *l=p;
    if(l==NULL){
        return;
    }
    layout_update(&l->l);
    layout_vlist_sync(l);
}

void layout_vlist_draw(void *p){
    layout_vlist_t *l=p;
    if(l==NULL){
        return;
    }
    size_t first=0;
    size_t last=0;
    if(!layout_vlist_visible_range(l,&first,&last)){
        return;
    }
    for(size_t index=first;;index++){
        size_t pos=0;
        if(layout_vlist_find_slot(l,index,&pos)){
            layout_sublayout_draw((sublayout_t *)l->slots[pos].item);
        }
        if(index==last){
            break;
        }
    }
}

static int layout_vlist_mouse_inside(const layout_vlist_t *l){
    float x=sdlgui_get_mouse_x();
    float y=sdlgui_get_mouse_y();
    return x>=l->l.x&&x<=l->l.x+l->l.width
        &&y>=l->l.y&&y<=l->l.y+l->l.height;
}

static void layout_vlist_handle_wheel(layout_vlist_t *l){
    if(l==NULL||!layout_vlist_mouse_inside(l)||!l->can_be_slided){
        return;
    }
    float delta;
    if(l->direction){
        delta=sdlgui_get_mouse_wheel_x()-sdlgui_get_mouse_wheel_y();
    }else{
        delta=-sdlgui_get_mouse_wheel_y();
    }
    if(delta==0.0f){
        return;
    }
    layout_vlist_set_slide(l,l->slide+delta*LIST_WHEEL_STEP);
    layout_vlist_sync(l);
    sdlgui_consume_wheel();
}

void layout_vlist_mouse(void *p){
    layout_vlist_t *l=p;
    if(l==NULL){
        return;
    }

    layout_update_ancestors((sublayout_t *)&l->l);
    layout_update(&l->l);
    layout_vlist_sync(l);

    int inside=layout_vlist_mouse_inside(l);
    if(inside){
        layout_vlist_handle_wheel(l);
    }

    size_t first=0;
    size_t last=0;
    if(layout_vlist_visible_range(l,&first,&last)){
        for(size_t index=first;;index++){
            size_t pos=0;
            if(layout_vlist_find_slot(l,index,&pos)){
                layout_mouse_dispatch(l->slots[pos].item,inside);
            }
            if(index==last){
                break;
            }
        }
    }

    if(inside&&l->can_be_slided){
        sdlgui_consume_wheel();
    }
}

static int layout_vlist_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: layout_vlist_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_vlist_update(p);return 0;
    case LAYOUT_EV_CLEAR: layout_vlist_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: layout_vlist_mouse(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t layout_vlist_type[]={LAYOUT_VLIST,LAYOUT_DEFAULT,TYPE_END};

layout_vlist_t *layout_vlist_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,
    int direction,size_t count,layout_vlist_item_func create_item,void *data,size_t max_generated){
    if(max_generated==0||(count>0&&create_item==NULL)){
        return NULL;
    }

    layout_t *parent_layout=parent?parent:&sdlgui_current->l;
    layout_vlist_t *l=layout_create_typed(layout_vlist_type,
        sizeof(layout_vlist_t),parent_layout,w,h,layout_vlist_event,align_pos,align_size);
    if(l==NULL){
        return NULL;
    }

    l->direction=direction?1u:0u;
    l->count=count;
    l->max_generated=max_generated;
    l->create_item=create_item;
    l->data=data;
    l->slots=calloc(max_generated,sizeof(*l->slots));
    if(l->slots==NULL){
        layout_detach(&l->l);
        layout_delete(&l->l);
        return NULL;
    }

    if(count>0){
        layout_t *item=create_item(0,data);
        if(item==NULL){
            layout_detach(&l->l);
            layout_delete(&l->l);
            return NULL;
        }
        layout_detach(item);
        l->item_extent=l->direction?item->width:item->height;
        if(l->item_extent<=0.0f){
            layout_delete(item);
            layout_detach(&l->l);
            layout_delete(&l->l);
            return NULL;
        }
        item->parent=(sublayout_t *)&l->l;
        l->slots[0].item=item;
        l->slots[0].index=0;
        l->generated=1;
    }

    layout_vlist_refresh_slidable(l);
    return l;
}

void layout_vlist_clear(void *p){
    layout_vlist_t *l=p;
    if(l==NULL){
        return;
    }
    for(size_t i=0;i<l->generated;i++){
        if(l->slots[i].item!=NULL){
            layout_delete(l->slots[i].item);
        }
    }
    free(l->slots);
    l->slots=NULL;
    free(l->offsets);
    l->offsets=NULL;
    l->generated=0;
    l->slide=0.0f;
    l->can_be_slided=0;
}

void layout_vlist_slide(layout_vlist_t *l,float off){
    if(l==NULL||!l->can_be_slided||off==0.0f){
        return;
    }
    layout_vlist_set_slide(l,l->slide+off);
}

float layout_vlist_get_slide(const layout_vlist_t *l){
    if(l==NULL||!l->can_be_slided){
        return 0.0f;
    }
    return l->slide;
}

float layout_vlist_get_content_height(const layout_vlist_t *l){
    return l!=NULL?layout_vlist_content_extent(l):0.0f;
}

void layout_vlist_set_slide(layout_vlist_t *l,float offset){
    if(l==NULL||!l->can_be_slided){
        return;
    }
    float max=layout_vlist_max_slide(l);
    if(offset<0.0f){
        offset=0.0f;
    }else if(offset>max){
        offset=max;
    }
    l->slide=offset;
}

size_t layout_vlist_get_generated(const layout_vlist_t *l){
    return l!=NULL?l->generated:0;
}

void layout_vlist_set_max_generated(layout_vlist_t *l,size_t max_generated){
    if(l==NULL||max_generated==0||max_generated==l->max_generated){
        return;
    }
    while(l->generated>max_generated){
        layout_vlist_remove_slot(l,l->generated-1);
    }
    void *slots=realloc(l->slots,max_generated*sizeof(*l->slots));
    if(slots==NULL){
        return;
    }
    l->slots=slots;
    if(max_generated>l->max_generated){
        memset(&l->slots[l->max_generated],0,
            (max_generated-l->max_generated)*sizeof(*l->slots));
    }
    l->max_generated=max_generated;
}

int layout_vlist_set_extent_func(layout_vlist_t *l,layout_vlist_extent_func func){
    if(l==NULL){
        return 0;
    }
    if(func==NULL){
        free(l->offsets);
        l->offsets=NULL;
        l->extent_func=NULL;
        return 1;
    }
    float *offsets=NULL;
    if(l->count>0){
        offsets=malloc((l->count+1)*sizeof(*offsets));
        if(offsets==NULL){
            return 0;
        }
        offsets[0]=0.0f;
        for(size_t i=0;i<l->count;i++){
            float extent=func(i,l->data);
            if(!(extent>0.0f)){
                extent=1.0f;
            }
            offsets[i+1]=offsets[i]+extent;
        }
    }
    free(l->offsets);
    l->offsets=offsets;
    l->extent_func=func;
    return 1;
}

int layout_vlist_reset(layout_vlist_t *l,size_t count){
    if(l==NULL){
        return 0;
    }
    float *offsets=NULL;
    if(l->extent_func!=NULL&&count>0){
        offsets=malloc((count+1)*sizeof(*offsets));
        if(offsets==NULL){
            return 0;
        }
        offsets[0]=0.0f;
        for(size_t i=0;i<count;i++){
            float extent=l->extent_func(i,l->data);
            if(!(extent>0.0f)){
                extent=1.0f;
            }
            offsets[i+1]=offsets[i]+extent;
        }
    }
    while(l->generated>0){
        layout_vlist_remove_slot(l,l->generated-1);
    }
    free(l->offsets);
    l->offsets=offsets;
    l->count=count;
    l->slide=0.0f;
    l->can_be_slided=0;
    return 1;
}

/* ---- 子窗口：覆盖父布局并带动画进入/退出 ---- */

static float layout_subwindow_ease(float t){
    t=SDL_clamp(t,0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}

static void layout_subwindow_place(layout_subwindow_t *subwindow){
    layout_t *l=&subwindow->l.l;
    if(l->parent==NULL){
        return;
    }
    layout_t *parent=(layout_t *)l->parent;
    float remain=1.0f-layout_subwindow_ease(subwindow->progress);
    l->x=parent->x;
    l->y=parent->y;
    switch(subwindow->enter){
    case LAYOUT_SUBWINDOW_ENTER_LEFT:
        l->x=parent->x-l->width*remain;
        break;
    case LAYOUT_SUBWINDOW_ENTER_RIGHT:
        l->x=parent->x+l->width*remain;
        break;
    case LAYOUT_SUBWINDOW_ENTER_TOP:
        l->y=parent->y-l->height*remain;
        break;
    case LAYOUT_SUBWINDOW_ENTER_BOTTOM:
        l->y=parent->y+l->height*remain;
        break;
    default:
        break;
    }
}

static void layout_subwindow_animation(void *p,uint64_t elapsed){
    layout_subwindow_t *subwindow=p;
    layout_t *l=&subwindow->l.l;
    layout_t *parent=(layout_t *)l->parent;
    float step=subwindow->duration?(float)elapsed/(float)subwindow->duration:1.0f;
    subwindow->progress=SDL_clamp(subwindow->from+(subwindow->opening?step:-step),0.0f,1.0f);
    if(subwindow->progress!=(float)subwindow->opening){
        return;
    }
    layout_set_animation(l,0);
    if(subwindow->opening){
        /* 子窗口是透明覆盖层，保留父布局及其页面继续绘制；鼠标仍由 overlay 独占。 */
        l->active=1;
    }else{
        l->enable=0;
        layout_set_overlay(parent,NULL);
        l->delete_pending=subwindow->delete_on_close;
    }
}

/* 子布局必须挂在第二层 content 上；更新时把误挂到背景层的子布局移进去。 */
static void layout_subwindow_adopt(layout_subwindow_t *subwindow){
    layout_t *root=&subwindow->l.l;
    layout_t *content=subwindow->content;
    if(content==NULL){
        return;
    }
    for(size_t i=0;i<root->son_size;){
        layout_t *child=root->sons[i];
        if(child==content){
            i++;
            continue;
        }
        if(layout_attach(child,content)){
            continue;
        }
        i++;
    }
}

static void layout_subwindow_update(void *p){
    layout_subwindow_t *subwindow=p;
    layout_t *l=&subwindow->l.l;
    layout_subwindow_adopt(subwindow);
    layout_update(l);
    layout_subwindow_place(subwindow);
    subwindow->l.color=theme_get_color("color.1");
}

/* 子窗口启用时登记到所属窗口，禁用时移除并保持数组紧凑。 */
static int layout_subwindow_window_add(layout_subwindow_t *subwindow){
    layout_window_t *window=layout_get_window(subwindow);
    if(window==NULL){
        return 0;
    }
    for(size_t i=0;i<window->state->subwindow_count;i++){
        if(window->state->subwindows[i]==subwindow){
            return 1;
        }
    }
    if(window->state->subwindow_count+2>window->state->subwindow_capacity){
        size_t capacity=window->state->subwindow_capacity?window->state->subwindow_capacity*2:4;
        layout_subwindow_t **subwindows=realloc(window->state->subwindows,capacity*sizeof(*subwindows));
        if(subwindows==NULL){
            SDL_OutOfMemory();
            return 0;
        }
        window->state->subwindows=subwindows;
        window->state->subwindow_capacity=capacity;
    }
    window->state->subwindows[window->state->subwindow_count++]=subwindow;
    window->state->subwindows[window->state->subwindow_count]=NULL;
    window->state->back_pressed=0;
    return 1;
}

static void layout_subwindow_window_remove(layout_subwindow_t *subwindow){
    if(subwindow==NULL){
        return;
    }
    layout_window_t *window=layout_get_window(subwindow);
    if(window==NULL||window->state->subwindow_count==0){
        return;
    }
    for(size_t i=0;i<window->state->subwindow_count;i++){
        if(window->state->subwindows[i]==subwindow){
            if(i+1<window->state->subwindow_count){
                memmove(&window->state->subwindows[i],&window->state->subwindows[i+1],
                    (window->state->subwindow_count-i-1)*sizeof(*window->state->subwindows));
            }
            window->state->subwindow_count--;
            window->state->subwindows[window->state->subwindow_count]=NULL;
            window->state->back_pressed=0;
            return;
        }
    }
}

static int layout_subwindow_is_last(const layout_subwindow_t *subwindow){
    const layout_window_t *window=layout_get_window(subwindow);
    return window!=NULL&&window->state->subwindow_count>0&&
        window->state->subwindows[window->state->subwindow_count-1]==subwindow;
}

static int layout_subwindow_background_hit(layout_subwindow_t *subwindow,float x,float y){
    if(subwindow->bbox==NULL||!subwindow->bbox->check(subwindow->bbox,x,y)){
        return 0;
    }
    layout_t *content=subwindow->content;
    if(content!=NULL){
        layout_align((sublayout_t *)content);
        if(x>=content->x&&x<=content->x+content->width&&
            y>=content->y&&y<=content->y+content->height){
            return 0;
        }
    }
    return 1;
}

static void layout_subwindow_mouse(void *p){
    layout_subwindow_t *subwindow=p;
    layout_t *l=&subwindow->l.l;
    layout_update_ancestors((sublayout_t *)l);
    layout_subwindow_place(subwindow);

    int pressed=sdlgui_get_mouse_left()!=0;
    int was_pressed=subwindow->left_last_state!=0;
    int hover=subwindow->dismiss!=LAYOUT_SUBWINDOW_DISMISS_NONE&&
        layout_subwindow_background_hit(subwindow,sdlgui_get_mouse_x(),sdlgui_get_mouse_y());
    if(pressed&&!was_pressed){
        subwindow->pressed_inside=hover?1u:0u;
    }else if(!pressed&&was_pressed){
        if(subwindow->pressed_inside&&hover){
            if(subwindow->dismiss==LAYOUT_SUBWINDOW_DISMISS_ALWAYS||
                (subwindow->dismiss==LAYOUT_SUBWINDOW_DISMISS_LAST&&layout_subwindow_is_last(subwindow))){
                layout_subwindow_disable(subwindow);
            }
        }
        subwindow->pressed_inside=0;
    }
    subwindow->left_last_state=pressed?1u:0u;
}

static void layout_subwindow_clear(void *p){
    layout_subwindow_t *subwindow=p;
    layout_subwindow_window_remove(subwindow);
    layout_t *l=&subwindow->l.l;
    if(l->parent!=NULL&&((layout_t *)l->parent)->overlay==l){
        layout_set_overlay((layout_t *)l->parent,NULL);
    }
    free(subwindow->bbox);
    subwindow->bbox=NULL;
}

static void layout_subwindow_draw_fade(layout_subwindow_t *subwindow){
    SDL_Renderer *renderer=sdlgui_current->renderer;
    if(renderer==NULL){
        return;
    }
    float t=layout_subwindow_ease(subwindow->progress);
    if(t<=0.0f){
        return;
    }
    float root_width=layout_root_width();
    float root_height=layout_root_height();
    int width=(int)SDL_ceilf(root_width);
    int height=(int)SDL_ceilf(root_height);
    if(width<=0||height<=0){
        return;
    }

    SDL_Texture *canvas=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_TARGET,width,height);
    if(canvas==NULL){
        return;
    }
    SDL_SetTextureBlendMode(canvas,SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(canvas,SDL_SCALEMODE_NEAREST);

    SDL_Texture *previous=SDL_GetRenderTarget(renderer);
    SDL_Rect old_viewport={0,0,0,0};
    SDL_GetRenderViewport(renderer,&old_viewport);
    float old_scale_x=1.0f,old_scale_y=1.0f;
    SDL_GetRenderScale(renderer,&old_scale_x,&old_scale_y);
    SDL_Rect old_clip={0,0,0,0};
    int had_clip=SDL_RenderClipEnabled(renderer)?1:0;
    if(had_clip&&!SDL_GetRenderClipRect(renderer,&old_clip)){
        had_clip=0;
    }
    float r=0.0f,g=0.0f,b=0.0f,a=0.0f;
    SDL_GetRenderDrawColorFloat(renderer,&r,&g,&b,&a);

    if(!SDL_SetRenderTarget(renderer,canvas)){
        SDL_DestroyTexture(canvas);
        return;
    }
    SDL_Rect full={0,0,width,height};
    SDL_SetRenderViewport(renderer,&full);
    SDL_SetRenderScale(renderer,1.0f,1.0f);
    SDL_SetRenderClipRect(renderer,NULL);
    SDL_SetRenderDrawColor(renderer,0,0,0,0);
    SDL_RenderClear(renderer);
    layout_sublayout_draw_ex((sublayout_t *)&subwindow->l.l,0);

    SDL_SetRenderTarget(renderer,previous);
    SDL_SetRenderViewport(renderer,&old_viewport);
    SDL_SetRenderScale(renderer,old_scale_x,old_scale_y);
    SDL_SetRenderClipRect(renderer,had_clip?&old_clip:NULL);
    SDL_SetRenderDrawColorFloat(renderer,r,g,b,a);

    Uint8 alpha=(Uint8)SDL_clamp((int)SDL_roundf(255.0f*t),0,255);
    SDL_SetTextureColorMod(canvas,alpha,alpha,alpha);
    SDL_SetTextureAlphaMod(canvas,alpha);
    SDL_FRect dst={0.0f,0.0f,root_width,root_height};
    SDL_RenderTexture(renderer,canvas,NULL,&dst);
    SDL_DestroyTexture(canvas);
}

static int layout_subwindow_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: return 0;
    case LAYOUT_EV_UPDATE: layout_subwindow_update(p);return 0;
    case LAYOUT_EV_ANIMATE:
        layout_subwindow_animation(p,SDL_GetTicks()-((layout_t *)p)->animation_start);
        return 0;
    case LAYOUT_EV_MOUSE_UPDATE: layout_subwindow_mouse(p);return 0;
    case LAYOUT_EV_CLEAR: layout_subwindow_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int layout_subwindow_init(layout_subwindow_t *subwindow,layout_t *host,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,uint64_t duration,
    float w,float h,align_pos_t align_pos,align_size_t align_size){
    subwindow->l.l.enable=0;
    subwindow->l.l.active=0;
    subwindow->l.l.draw_last=1;
    subwindow->l.l.x=host->x;
    subwindow->l.l.y=host->y;
    subwindow->l.color=theme_get_color("color.1");
    subwindow->enter=enter;
    subwindow->dismiss=dismiss;
    subwindow->duration=duration;

    subwindow->bbox=bbox_create_default(bbox_check_rect,
        ALIGN_POS(ALIGN_START,ALIGN_START,0,0),ALIGN_SIZE_FILL,host->width,host->height);
    if(subwindow->bbox==NULL){
        return 0;
    }
    subwindow->bbox->parent=(sublayout_t *)&subwindow->l.l;

    /* 内容作为第二层子布局挂到背景层，位置和大小可自由指定；
     * 子窗口本身不绘制背景，只渲染内容层里的控件。 */
    subwindow->content=(layout_t *)layout_create_typed(layout_type,sizeof(layout_t),
        &subwindow->l.l,w,h,layout_default_event,align_pos,align_size);
    if(subwindow->content==NULL){
        return 0;
    }
    return 1;
}

const layout_type_t layout_subwindow_type[]={LAYOUT_SUBWINDOW,LAYOUT_RECT,LAYOUT_DEFAULT,TYPE_END};

layout_subwindow_t *layout_subwindow_create(void *parent,layout_subwindow_enter_t enter,
    layout_subwindow_dismiss_t dismiss,uint64_t duration,
    float w,float h,align_pos_t align_pos,align_size_t align_size){
    layout_t *host=parent?(layout_t *)parent:&sdlgui_current->l;
    layout_subwindow_t *subwindow=(layout_subwindow_t *)layout_create_typed(layout_subwindow_type,
        sizeof(*subwindow),host,host->width,host->height,layout_subwindow_event,
        ALIGN_POS(ALIGN_FREE,ALIGN_FREE,0,0),ALIGN_SIZE_FILL
    );
    if(subwindow==NULL){
        return NULL;
    }
    if(!layout_subwindow_init(subwindow,host,enter,dismiss,duration,w,h,align_pos,align_size)){
        layout_detach(&subwindow->l.l);
        layout_delete(&subwindow->l.l);
        return NULL;
    }
    return subwindow;
}

layout_subwindow_t *layout_subwindow_create_in(void *storage,size_t size,void *parent,
    layout_subwindow_enter_t enter,layout_subwindow_dismiss_t dismiss,uint64_t duration,
    float w,float h,align_pos_t align_pos,align_size_t align_size){
    if(storage==NULL||size<sizeof(layout_subwindow_t)){
        return NULL;
    }
    layout_t *host=parent?(layout_t *)parent:&sdlgui_current->l;
    layout_subwindow_t *subwindow=(layout_subwindow_t *)layout_init_typed(layout_subwindow_type,
        storage,size,0,host,host->width,host->height,layout_subwindow_event,
        ALIGN_POS(ALIGN_FREE,ALIGN_FREE,0,0),ALIGN_SIZE_FILL
    );
    if(subwindow==NULL){
        return NULL;
    }
    if(!layout_subwindow_init(subwindow,host,enter,dismiss,duration,w,h,align_pos,align_size)){
        layout_detach(&subwindow->l.l);
        layout_delete(&subwindow->l.l);
        return NULL;
    }
    return subwindow;
}

layout_t *layout_subwindow_get_content(layout_subwindow_t *subwindow){
    return subwindow!=NULL?subwindow->content:NULL;
}

void layout_subwindow_set_dismiss(layout_subwindow_t *subwindow,layout_subwindow_dismiss_t dismiss){
    if(subwindow==NULL){
        return;
    }
    subwindow->dismiss=dismiss;
    subwindow->pressed_inside=0;
}

void layout_subwindow_enable(layout_subwindow_t *subwindow){
    if(subwindow==NULL||subwindow->l.l.parent==NULL||subwindow->opening){
        return;
    }
    layout_t *l=&subwindow->l.l;
    layout_t *parent=(layout_t *)l->parent;
    if(!layout_set_overlay(parent,l)){
        return;
    }
    if(!layout_subwindow_window_add(subwindow)){
        layout_set_overlay(parent,NULL);
        return;
    }
    layout_input_blur();
    l->delete_pending=0;
    l->enable=1;
    l->active=0;
    subwindow->opening=1;
    subwindow->from=subwindow->progress;
    layout_set_animation(l,1);
    layout_subwindow_update(subwindow);
}

void layout_subwindow_disable(layout_subwindow_t *subwindow){
    if(subwindow==NULL||!subwindow->opening||subwindow->l.l.parent==NULL){
        return;
    }
    layout_subwindow_window_remove(subwindow);
    layout_t *l=&subwindow->l.l;
    layout_t *parent=(layout_t *)l->parent;
    /* 先露出原页面，待覆盖层完全移出后再交还鼠标。 */
    parent->enable=1;
    l->active=0;
    subwindow->opening=0;
    subwindow->from=subwindow->progress;
    layout_input_blur();
    layout_set_animation(l,1);
    layout_subwindow_update(subwindow);
}

int layout_subwindow_back(void){
    layout_window_t *window=sdlgui_current;
    while(window!=NULL&&window->state->subwindow_count>0){
        layout_subwindow_t *subwindow=window->state->subwindows[window->state->subwindow_count-1];
        if(subwindow==NULL){
            window->state->subwindow_count--;
            window->state->subwindows[window->state->subwindow_count]=NULL;
            window->state->back_pressed=0;
            continue;
        }
        if(subwindow->opening&&subwindow->l.l.parent!=NULL){
            layout_subwindow_disable(subwindow);
            return 1;
        }
        /* 异常条目（已关闭或正在等待清理）移除后继续找上一层。 */
        layout_subwindow_window_remove(subwindow);
    }
    return 0;
}

/* ---- tab layout：整页内容可上下滚动 ---- */

#define TAB_WHEEL_STEP LIST_WHEEL_STEP

static float layout_tab_max_slide(const layout_tab_t *tab){
    if(tab==NULL){
        return 0.0f;
    }
    float total=tab->front_offset+tab->to_draw.height+tab->back_offset;
    float max=total-tab->l.height;
    return max>0.0f?max:0.0f;
}

/* 把整页内容放到当前滚动位置，并按 align 更新它的子布局。
 * 子布局的 parent 是 to_draw，所以宽度按页面、竖向按整页内容计算。 */
static void layout_tab_position_children(layout_tab_t *tab){
    layout_t *content=&tab->to_draw;
    float old_x=content->x;
    float old_y=content->y;
    content->x=tab->l.x;
    content->y=tab->l.y+tab->front_offset-tab->now;
    content->width=tab->l.width;

    /* align 0 的子布局使用自定义坐标，layout_update() 不会跟随父布局；
     * 对这类坐标补上整页内容的位移，让它们和滚动内容一起移动。 */
    float dx=content->x-old_x;
    float dy=content->y-old_y;

    for(size_t i=0;i<content->son_size;i++){
        layout_t *item=content->sons[i];
        if(item==NULL||!layout_traversable(item)){
            continue;
        }
        /* 先补偿 align 0 的自定义坐标，再让子布局自己 update，
         * 这样它内部的子控件也会按新位置重新计算。 */
        if(item->align_pos.horizon==ALIGN_FREE){
            item->x+=dx;
        }
        if(item->align_pos.vertical==ALIGN_FREE){
            item->y+=dy;
        }
        if(!item->enable){
            layout_align((sublayout_t *)item);
        }else{
            layout_dispatch(item,LAYOUT_EV_UPDATE);
        }
        layout_update_sons((sublayout_t *)item);
    }
}

/* 自动高度：子布局在整页坐标系里的最大下边界。 */
static float layout_tab_content_bottom(layout_tab_t *tab){
    float bottom=0.0f;
    layout_t *content=&tab->to_draw;
    for(size_t i=0;i<content->son_size;i++){
        layout_t *item=content->sons[i];
        if(item==NULL||!layout_traversable(item)){
            continue;
        }
        float item_bottom=item->y+item->height-content->y;
        if(item_bottom>bottom){
            bottom=item_bottom;
        }
    }
    return bottom;
}

void layout_tab_update(void *p){
    layout_tab_t *tab=p;
    if(tab==NULL){
        return;
    }

    layout_update(&tab->l);

    layout_t *content=&tab->to_draw;
    content->width=tab->l.width;
    if(tab->auto_height){
        content->height=tab->l.height;
    }
    if(content->height<1.0f){
        content->height=1.0f;
    }

    layout_tab_position_children(tab);

    if(tab->auto_height){
        float wanted=layout_tab_content_bottom(tab);
        if(wanted<tab->l.height){
            wanted=tab->l.height;
        }
        if(wanted<1.0f){
            wanted=1.0f;
        }
        if(SDL_fabsf(wanted-content->height)>0.5f){
            content->height=wanted;
            layout_tab_position_children(tab);

            float again=layout_tab_content_bottom(tab);
            if(again<tab->l.height){
                again=tab->l.height;
            }
            if(again<1.0f){
                again=1.0f;
            }
            if(SDL_fabsf(again-content->height)>0.5f){
                content->height=again;
                layout_tab_position_children(tab);
            }
        }
    }

    float max=layout_tab_max_slide(tab);
    tab->can_be_slided=max>0.01f?1u:0u;
    if(!tab->can_be_slided){
        tab->now=0.0f;
    }else if(tab->now<0.0f){
        tab->now=0.0f;
    }else if(tab->now>max){
        tab->now=max;
    }

    /* now 变化后重新把内容放到最终位置。 */
    layout_tab_position_children(tab);
}

void layout_tab_draw(void *p){
    layout_tab_t *tab=p;
    if(tab==NULL){
        return;
    }
    layout_sublayout_draw((sublayout_t *)&tab->to_draw);
}

void layout_tab_clear(void *p){
    layout_tab_t *tab=p;
    if(tab==NULL){
        return;
    }

    layout_t *content=&tab->to_draw;
    for(size_t i=0;i<content->son_size;i++){
        layout_delete(content->sons[i]);
    }
    free(content->sons);
    content->sons=NULL;
    content->son_size=0;

    tab->now=0.0f;
    tab->can_be_slided=0;
}

int layout_tab_add(layout_tab_t *tab,layout_t *item){
    if(tab==NULL||item==NULL){
        return 0;
    }
    return layout_attach(item,(layout_t *)&tab->to_draw)?1:0;
}

static int layout_tab_mouse_inside(const layout_tab_t *tab){
    float x=sdlgui_get_mouse_x();
    float y=sdlgui_get_mouse_y();
    return x>=tab->l.x&&x<=tab->l.x+tab->l.width
        &&y>=tab->l.y&&y<=tab->l.y+tab->l.height;
}

static void layout_tab_handle_wheel(layout_tab_t *tab){
    if(!layout_tab_mouse_inside(tab)||!tab->can_be_slided){
        return;
    }
    float delta=-sdlgui_get_mouse_wheel_y();
    if(delta==0.0f){
        return;
    }
    layout_tab_set_slide(tab,tab->now+delta*TAB_WHEEL_STEP);
    sdlgui_consume_wheel();
}

void layout_tab_mouse(void *p){
    layout_tab_t *tab=p;
    if(tab==NULL){
        return;
    }

    layout_update_ancestors((sublayout_t *)&tab->l);
    layout_tab_update(tab);

    int inside=layout_tab_mouse_inside(tab);
    layout_t *content=&tab->to_draw;
    for(size_t i=0;i<content->son_size;i++){
        layout_t *item=content->sons[i];
        if(item==NULL||!layout_traversable(item)){
            continue;
        }
        /* 完全在视口外的子布局不参与鼠标命中/悬停。 */
        if(item->y+item->height<=tab->l.y||item->y>=tab->l.y+tab->l.height){
            continue;
        }
        layout_mouse_dispatch(item,inside);
    }

    /* 子布局先处理滚轮；没人消费时再由 tab 自己滚动。 */
    if(inside&&tab->can_be_slided){
        layout_tab_handle_wheel(tab);
    }
}

void layout_tab_set_slide(layout_tab_t *tab,float offset){
    if(tab==NULL||!tab->can_be_slided){
        return;
    }
    float max=layout_tab_max_slide(tab);
    if(offset<0.0f){
        offset=0.0f;
    }else if(offset>max){
        offset=max;
    }
    tab->now=offset;
}

void layout_tab_slide(layout_tab_t *tab,float off){
    if(tab==NULL||!tab->can_be_slided||off==0.0f){
        return;
    }
    layout_tab_set_slide(tab,tab->now+off);
}

float layout_tab_get_slide(const layout_tab_t *tab){
    if(tab==NULL||!tab->can_be_slided){
        return 0.0f;
    }
    return tab->now;
}

float layout_tab_get_content_height(const layout_tab_t *tab){
    if(tab==NULL){
        return 0.0f;
    }
    return tab->front_offset+tab->to_draw.height+tab->back_offset;
}

void layout_tab_set_content_height(layout_tab_t *tab,float height){
    if(tab==NULL){
        return;
    }
    if(height>0.0f){
        tab->auto_height=0;
        tab->to_draw.height=height;
    }else{
        tab->auto_height=1;
    }
}

static int layout_tab_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: layout_tab_draw(p);return 0;
    case LAYOUT_EV_UPDATE: layout_tab_update(p);return 0;
    case LAYOUT_EV_CLEAR: layout_tab_clear(p);return 0;
    case LAYOUT_EV_MOUSE_UPDATE: layout_tab_mouse(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t layout_tab_type[]={LAYOUT_TAB,LAYOUT_DEFAULT,TYPE_END};

layout_tab_t *layout_tab_create(void *parent,float w,float h,align_pos_t align_pos,align_size_t align_size,double content_height,...){
    if(w<=0.0f||h<=0.0f){
        return NULL;
    }

    layout_t *parent_layout=parent!=NULL?(layout_t *)parent:&sdlgui_current->l;
    layout_tab_t *tab=(layout_tab_t *)layout_create_typed(layout_tab_type,
        sizeof(*tab),
        parent_layout,
        w,
        h,
        layout_tab_event,
        align_pos,align_size
    );
    if(tab==NULL){
        return NULL;
    }

    /* 整页内容布局：不走 layout_t.sons，由 tab 自己 update/draw/mouse。 */
    layout_t *content=&tab->to_draw;
    memset(content,0,sizeof(*content));
    content->enable=1;
    content->active=1;
    content->son_resizable=1;
    content->need_free=0;
    content->align_pos=ALIGN_POS_FREE;
    content->align_size=ALIGN_SIZE_FIXED;
    content->window_id=tab->l.window_id;
    content->type=layout_type;
    content->parent=(sublayout_t *)&tab->l;
    content->x=tab->l.x;
    content->y=tab->l.y;
    content->width=w;
    content->height=(float)(content_height>0.0?content_height:(double)h);

    tab->now=0.0f;
    tab->front_offset=0.0f;
    tab->back_offset=0.0f;
    tab->auto_height=content_height>0.0?0u:1u;
    tab->can_be_slided=0;

    va_list arg;
    va_start(arg,content_height);
    layout_t *child=NULL;
    while((child=va_arg(arg,layout_t *))!=NULL){
        if(!layout_tab_add(tab,child)){
            va_end(arg);
            layout_delete((layout_t *)tab);
            return NULL;
        }
    }
    va_end(arg);

    return tab;
}


void layout_quit(void){
    layout_delete(&sdlgui_current->l);
    sdlgui_current->l.son_size=0;
    sdlgui_current->window_mode=LAYOUT_WINDOW_NARROW;
    sdlgui_current->forced_window_mode=LAYOUT_WINDOW_AUTO;
    sdlgui_current->state->wide_width=LAYOUT_DEFAULT_WIDE_WIDTH;
}

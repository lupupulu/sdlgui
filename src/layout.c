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
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"
#include "sdlgui.h"
#include "sdlgui_internal.h"
#include "sdlgui_i18n.h"

#define TRUE 1
#define FALSE 0
#include "theme.h"
#include "input.h"
#include "CDS/darray.h"

static void layout_align(sublayout_t *l);

static int layout_traversable(const layout_t *l){
    return l->enable||l->children_when_disabled;
}

static int layout_mouse_traversable(const layout_t *l){
    return layout_traversable(l)&&(l->active||l->children_when_inactive);
}

static void draft_text_init(draft_text_t *d,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,char *context,float wl,float hl,uint32_t color);

static int layout_tab_event(void *p,layout_event_t ev,...);
static int layout_list_event(void *p,layout_event_t ev,...);
static int layout_vlist_event(void *p,layout_event_t ev,...);

int layout_dispatch(void *p,layout_event_t ev){
    sublayout_t *sl=p;
    if(!sl||!sl->event){
        return LAYOUT_EVENT_UNHANDLED;
    }
    layout_window_t *previous=sdlgui_current;
    int result=sl->event(p,ev);
    sdlgui_current=previous;
    return result;
}

int layout_default_event(void *p,layout_event_t ev,...){
    if(ev!=LAYOUT_EV_UPDATE){
        return LAYOUT_EVENT_UNHANDLED;
    }
    layout_update(p);
    return 0;
}

#define SDLGUI_TYPE_ARRAY(id,value,name,...) const layout_type_t name##_type[]={id,__VA_ARGS__};
SDLGUI_LAYOUT_TYPES(SDLGUI_TYPE_ARRAY)
#undef SDLGUI_TYPE_ARRAY

const char *layout_type_name(layout_type_t type){
    switch(type){
#define SDLGUI_TYPE_NAME(id,value,name,...) case id: return #name;
    SDLGUI_LAYOUT_TYPES(SDLGUI_TYPE_NAME)
#undef SDLGUI_TYPE_NAME
    default:
        return type>=TYPE_USER?"user":"?";
    }
}

int layout_is(const void *node,layout_type_t type){
    const sublayout_t *l=node;
    if(!l||!l->type||type==TYPE_END){
        return 0;
    }
    for(const layout_type_t *t=l->type;*t!=TYPE_END;t++){
        if(*t==type){
            return 1;
        }
    }
    return 0;
}

sublayout_t *layout_find_parent(const void *node,layout_type_t type){
    const sublayout_t *l=node;
    for(sublayout_t *p=l?l->parent:NULL;p;p=p->parent){
        if(layout_is(p,type)){
            return p;
        }
    }
    return NULL;
}


layout_window_mode_t layout_window_mode(void){
    return sdlgui_current->window_mode;
}

void layout_set_wide_width(int width){
    sdlgui_current->wide_width=width>0?width:LAYOUT_DEFAULT_WIDE_WIDTH;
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
    layout_window_mode_t next=w>=sdlgui_current->wide_width?LAYOUT_WINDOW_WIDE:LAYOUT_WINDOW_NARROW;
    if(next!=sdlgui_current->window_mode){
        sdlgui_current->window_mode=next;
        layout_walk(&sdlgui_current->l,layout_broadcast_mode,0,NULL);
    }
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

    selection_mouse_frame_begin();
    layout_mouse(&sdlgui_current->l);
    sdlgui_consume_wheel();   /* 滚轮增量只在本帧的鼠标遍历中生效 */
    layout_dispatch(&sdlgui_current->l,LAYOUT_EV_UPDATE);
    layout_update_sons((sublayout_t *)&sdlgui_current->l);
    widget_messages_update();
}
const layout_t *layout_root_get(void){
    return &sdlgui_current->l;
}
layout_t *layout_root_get_layout(void){
    return &sdlgui_current->l;
}

float layout_root_width(void){
    return sdlgui_current->l.width;
}
float layout_root_height(void){
    return sdlgui_current->l.height;
}


/* 把绘制限制在 [x,x+w) x [y,y+h) 内；已有裁剪区时取交集。
 * 成功返回 1，old/had_clip 用于 layout_clip_end() 恢复原来的裁剪状态。 */
static int layout_clip_begin(float x,float y,float w,float h,SDL_Rect *old,int *had_clip){
    if(sdlgui_current->renderer==NULL){
        return 0;
    }
    if(w<0.0f){
        x+=w;
        w=-w;
    }
    if(h<0.0f){
        y+=h;
        h=-h;
    }

    SDL_Rect clip={
        (int)SDL_floorf(x),(int)SDL_floorf(y),
        (int)SDL_ceilf(x+w)-(int)SDL_floorf(x),
        (int)SDL_ceilf(y+h)-(int)SDL_floorf(y)
    };
    if(clip.w<=0||clip.h<=0){
        return 0;
    }

    *had_clip=SDL_RenderClipEnabled(sdlgui_current->renderer)?1:0;
    *old=(SDL_Rect){0,0,0,0};
    if(*had_clip){
        if(!SDL_GetRenderClipRect(sdlgui_current->renderer,old)){
            return 0;
        }
        int left=clip.x>old->x?clip.x:old->x;
        int top=clip.y>old->y?clip.y:old->y;
        int right=clip.x+clip.w<old->x+old->w?clip.x+clip.w:old->x+old->w;
        int bottom=clip.y+clip.h<old->y+old->h?clip.y+clip.h:old->y+old->h;
        if(right<=left||bottom<=top){
            return 0;
        }
        clip=(SDL_Rect){left,top,right-left,bottom-top};
    }

    return SDL_SetRenderClipRect(sdlgui_current->renderer,&clip)?1:0;
}

static void layout_clip_end(const SDL_Rect *old,int had_clip){
    SDL_SetRenderClipRect(sdlgui_current->renderer,had_clip?old:NULL);
}

static int layout_aligned_outside(const sublayout_t *l){
    return l->align_pos.horizon==ALIGN_BEFORE||l->align_pos.horizon==ALIGN_AFTER||
        l->align_pos.vertical==ALIGN_BEFORE||l->align_pos.vertical==ALIGN_AFTER;
}

/* 外侧子布局沿用祖先的裁剪区；普通子布局额外受当前布局边界裁剪。 */
static void layout_sublayout_draw(sublayout_t *sl){
    if(sl==NULL){
        return;
    }
    layout_t *l=(layout_t *)sl;
    if(!layout_traversable(l)){
        return;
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
                layout_sublayout_draw((sublayout_t *)child);
                if(visible){
                    visible=layout_clip_begin(l->x,l->y,l->width,l->height,&old,&had_clip);
                }
            }else if(visible){
                layout_sublayout_draw((sublayout_t *)child);
            }
        }
    }

    if(visible){
        layout_clip_end(&old,had_clip);
    }
}

void layout_root_draw(void){
    selection_frame_begin();
    layout_sublayout_draw((sublayout_t *)&sdlgui_current->l);
    selection_frame_end();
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
}

void *layout_create(size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size){
    return layout_create_typed(layout_type,siz,parent,w,h,event,align_pos,align_size);
}

void *layout_create_typed(const layout_type_t *type,size_t siz,layout_t *parent,float w,float h,layout_event_func event,align_pos_t align_pos,align_size_t align_size){
    if(siz<sizeof(layout_t)){
        return NULL;
    }
    if(parent&&(!parent->son_resizable||parent->window_id!=sdlgui_current->l.window_id)){
        return NULL;
    }

    layout_t *new=malloc(siz);
    if(new==NULL){
        return NULL;
    }

    memset(new,0,siz);

    if(parent){
        layout_t **sons=realloc(parent->sons,(parent->son_size+1)*sizeof(layout_t*));
        if(sons==NULL){
            free(new);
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
    new->need_free=1;      // 本结构体是 malloc 出来的，layout_delete 时要 free
    new->align_pos=align_pos;
    new->align_size=align_size;
    new->parent=(sublayout_t*)parent;   /* layout_t 与 sublayout_t 前缀相同，可互转 */
    new->width=w;
    new->height=h;
    new->event=event?event:layout_default_event;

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

void layout_detach(layout_t *child){
    if(child==NULL||child->parent==NULL){
        return;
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
    if(!child||!parent||!parent->son_resizable||layout_is(child,LAYOUT_WINDOW)||
        child->window_id!=parent->window_id){
        return 0;
    }
    for(sublayout_t *p=(sublayout_t *)parent;p;p=p->parent){
        if(p==(sublayout_t *)child){
            return 0;
        }
    }
    if(child->window_id!=sdlgui_current->l.window_id){
        return 0;
    }
    if(child->parent==(sublayout_t *)parent){
        return 1;
    }

    layout_t **sons=realloc(parent->sons,(parent->son_size+1)*sizeof(*parent->sons));
    if(sons==NULL){
        return 0;
    }
    parent->sons=sons;
    layout_detach(child);
    parent->sons[parent->son_size++]=child;
    child->parent=(sublayout_t *)parent;
    layout_dispatch(child,LAYOUT_EV_PARENT_UPDATE);
    return 1;
}

void layout_delete(layout_t *l){
    if(sdlgui_current->scroll_gesture_target==l){
        sdlgui_current->scroll_gesture_target=NULL;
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

/* 派发一个子布局的鼠标更新：
 * - 鼠标在子布局内：正常递归/调用 mouse
 * - 刚离开：额外调用一次，让 hover/按下状态能清掉
 * - 离开时左键仍按住：继续跟踪，直到松开；避免拖拽状态卡住
 * 其余情况不发送更新。 */
static void layout_mouse_dispatch(layout_t *son,int within_clip){
    if(son==NULL||!layout_mouse_traversable(son)){
        return;
    }

    int was_inside=son->mouse_inside;
    int inside=within_clip&&layout_contains_mouse(son);
    son->mouse_inside=inside;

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
    if(!visit){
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
    if(l==NULL||!layout_traversable(l)||!l->enable){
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
    sdlgui_current->scroll_gesture_target=layout_scroll_find(&sdlgui_current->l,x,y);
}

int layout_scroll_drag(float delta){
    layout_t *target=sdlgui_current->scroll_gesture_target;
    if(target==NULL||delta==0.0f){
        return 0;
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
    sdlgui_current->scroll_gesture_target=NULL;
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

    if(!layout_mouse_traversable(l)){
        return;
    }
    if(l==&sdlgui_current->l){
        layout_input_root_mouse();
    }

    for(size_t i=0;i<l->son_size;i++){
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

static float align_position(align_axis_t mode,float origin,float extent,float child,float offset,float current){
    switch(mode){
    case ALIGN_START: return origin+offset;
    case ALIGN_END: return origin+extent-child+offset;
    case ALIGN_CENTER: return origin+(extent-child)/2.0f+offset;
    case ALIGN_BEFORE: return origin-child+offset;
    case ALIGN_AFTER: return origin+extent+offset;
    default: return current;
    }
}

static float align_extent(align_extent_t mode,float parent,float value,float current){
    switch(mode){
    case ALIGN_SCALE: return parent*value;
    case ALIGN_OFFSET: return parent+value;
    default: return current;
    }
}

static void layout_align(sublayout_t *l){
    if(l==NULL||l->parent==NULL){
        return;
    }
    sublayout_t *parent=l->parent;
    align_size_t size=l->align_size;
    align_pos_t pos=l->align_pos;
    l->width=align_extent(size.width,parent->width,size.width_offset,l->width);
    l->height=align_extent(size.height,parent->height,size.height_offset,l->height);
    l->x=align_position(pos.horizon,parent->x,parent->width,l->width,pos.horizon_offset,l->x);
    l->y=align_position(pos.vertical,parent->y,parent->height,l->height,pos.vertical_offset,l->y);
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

static float draft_snap_pixel(float value);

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
    selection_text_draw(text,(SDL_FRect){left,dst.y,width/scale,dst.h});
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



/* ---- 绘制草稿（draft） ----
   draft 不是 layout，不进入 layout 的 sons 树；它以 sublayout_t 开头，
   带有 draw/update 回调，容器可以直接按 draw 函数指针调用。parent 留给
   容器挂接时填写，未挂接时按根布局定位；draw 里会用 align 重新算一次
   x/y/宽高。 */

#define DRAFT_SUBLAYOUT(d) ((sublayout_t *)(d))

int draft_text_rebuild_cache(draft_text_t *d);

static void draft_update_layout(sublayout_t *sl){
    if(sl->parent==NULL){
        sl->parent=(sublayout_t *)&sdlgui_current->l;
    }
    layout_align(sl);
}

static SDL_Color draft_color(uint32_t color){
    SDL_Color c={
        .r=(uint8_t)((color>>24)&0xFF),
        .g=(uint8_t)((color>>16)&0xFF),
        .b=(uint8_t)((color>>8)&0xFF),
        .a=(uint8_t)(color&0xFF)
    };
    return c;
}

static SDL_FColor draft_fcolor(uint32_t color){
    SDL_Color c=draft_color(color);
    SDL_FColor f={
        .r=c.r/255.0f,
        .g=c.g/255.0f,
        .b=c.b/255.0f,
        .a=c.a/255.0f
    };
    return f;
}

/* 逻辑坐标对齐到物理像素网格，避免半像素位置让文字/边缘发虚。 */
static float draft_snap_pixel(float value){
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    return SDL_roundf(value*scale)/scale;
}

static int draft_has_border(uint32_t color){
    return (color&0xFF)!=0;
}

static void draft_set_draw_color(uint32_t color){
    SDL_Color c=draft_color(color);
    SDL_SetRenderDrawColor(sdlgui_current->renderer,c.r,c.g,c.b,c.a);
}

#define DRAFT_CIRCLE_MAX_SEGMENTS 96

/* 用三角扇画实心圆：比逐行 sqrt 更贴合圆形轮廓，圆角处不会出现台阶 */
static void draft_fill_circle_geometry(float cx,float cy,float radius,SDL_Color color){
    if(radius<=0.0f){
        return;
    }

    int segments=(int)(radius*3.0f);
    if(segments<16){
        segments=16;
    }else if(segments>DRAFT_CIRCLE_MAX_SEGMENTS){
        segments=DRAFT_CIRCLE_MAX_SEGMENTS;
    }

    SDL_Vertex vertices[DRAFT_CIRCLE_MAX_SEGMENTS+1];
    int indices[DRAFT_CIRCLE_MAX_SEGMENTS*3];
    SDL_FColor fcolor={
        .r=(float)color.r/255.0f,
        .g=(float)color.g/255.0f,
        .b=(float)color.b/255.0f,
        .a=(float)color.a/255.0f
    };

    vertices[0]=(SDL_Vertex){
        .position={cx,cy},
        .color=fcolor,
        .tex_coord={0.0f,0.0f}
    };
    for(int i=0;i<segments;i++){
        float angle=(float)i*2.0f*SDL_PI_F/(float)segments;
        vertices[i+1]=(SDL_Vertex){
            .position={cx+SDL_cosf(angle)*radius,cy+SDL_sinf(angle)*radius},
            .color=fcolor,
            .tex_coord={0.0f,0.0f}
        };

        indices[i*3]=0;
        indices[i*3+1]=i+1;
        indices[i*3+2]=(i+1==segments)?1:i+2;
    }

    SDL_RenderGeometry(sdlgui_current->renderer,NULL,vertices,segments+1,indices,segments*3);
}

/* 实心圆 */
static void draft_fill_circle(float cx,float cy,float radius,SDL_Color color){
    draft_fill_circle_geometry(cx,cy,radius,color);
}

/* 圆角矩形的抗锯齿填充：
 * - 直边对齐到物理像素，保证 1px 边框和长边完全锐利；
 * - 圆角按每一行的解析覆盖率绘制，边缘像素带部分 alpha，
 *   不再用三角扇直接切出 1px 台阶。
 * 坐标全部先换算到物理像素，避免 ui_scale 不是整数时出现半像素偏差。 */
static void draft_fill_pixel_rect(int x,int y,int w,int h,SDL_Color color,float coverage){
    if(w<=0||h<=0||coverage<=0.0f){
        return;
    }
    if(coverage>1.0f){
        coverage=1.0f;
    }

    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }

    SDL_FRect rect={
        .x=(float)x/scale,
        .y=(float)y/scale,
        .w=(float)w/scale,
        .h=(float)h/scale
    };
    SDL_SetRenderDrawColor(sdlgui_current->renderer,color.r,color.g,color.b,
        (uint8_t)SDL_roundf((float)color.a*coverage));
    SDL_RenderFillRect(sdlgui_current->renderer,&rect);
}

static void draft_fill_rrect(float x,float y,float w,float h,float r,SDL_Color color){
    if(w<=0.0f||h<=0.0f||color.a==0){
        return;
    }

    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }

    int px=(int)SDL_roundf(x*scale);
    int py=(int)SDL_roundf(y*scale);
    int pw=(int)SDL_roundf(w*scale);
    int ph=(int)SDL_roundf(h*scale);
    if(pw<=0||ph<=0){
        return;
    }

    float pr=r*scale;
    float max_r=(float)(pw<ph?pw:ph)*0.5f;
    if(pr>max_r){
        pr=max_r;
    }
    if(pr<0.0f){
        pr=0.0f;
    }

    SDL_SetRenderDrawBlendMode(sdlgui_current->renderer,SDL_BLENDMODE_BLEND);

    /* 中间没有圆角的行合并成一条矩形，避免高控件产生大量绘制调用 */
    int band_start=-1;
    for(int j=0;j<ph;j++){
        float yc=(float)py+(float)j+0.5f;
        float left=(float)px;
        float right=(float)(px+pw);
        int rounded=0;

        if(pr>0.0f&&yc<(float)py+pr){
            float dy=(float)py+pr-yc;
            float dx=SDL_sqrtf(pr*pr-dy*dy);
            left=(float)px+pr-dx;
            right=(float)(px+pw)-pr+dx;
            rounded=1;
        }else if(pr>0.0f&&yc>(float)(py+ph)-pr){
            float dy=yc-((float)(py+ph)-pr);
            float dx=SDL_sqrtf(pr*pr-dy*dy);
            left=(float)px+pr-dx;
            right=(float)(px+pw)-pr+dx;
            rounded=1;
        }

        if(!rounded){
            if(band_start<0){
                band_start=j;
            }
            continue;
        }

        if(band_start>=0){
            draft_fill_pixel_rect(px,py+band_start,pw,j-band_start,color,1.0f);
            band_start=-1;
        }

        int il=(int)SDL_floorf(left);
        int ir=(int)SDL_floorf(right);
        if(il<px){
            il=px;
        }
        if(ir>px+pw-1){
            ir=px+pw-1;
        }
        if(il>ir){
            continue;
        }

        if(il==ir){
            /* 整行落在一个像素里：直接按覆盖长度取 alpha */
            draft_fill_pixel_rect(il,py+j,1,1,color,right-left);
            continue;
        }

        float lcov=(float)(il+1)-left;
        float rcov=right-(float)ir;
        if(lcov>1.0f){
            lcov=1.0f;
        }
        if(lcov<0.0f){
            lcov=0.0f;
        }
        if(rcov>1.0f){
            rcov=1.0f;
        }
        if(rcov<0.0f){
            rcov=0.0f;
        }

        draft_fill_pixel_rect(il,py+j,1,1,color,lcov);
        if(ir-il>1){
            draft_fill_pixel_rect(il+1,py+j,ir-il-1,1,color,1.0f);
        }
        draft_fill_pixel_rect(ir,py+j,1,1,color,rcov);
    }

    if(band_start>=0){
        draft_fill_pixel_rect(px,py+band_start,pw,ph-band_start,color,1.0f);
    }
}

static int draft_icon_text_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_icon_text(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    case LAYOUT_EV_CLEAR: draft_icon_text_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int draft_rect_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_rect(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int draft_rrect_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_rrect(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int draft_text_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_text(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    case LAYOUT_EV_CLEAR: draft_text_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int draft_texture_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_texture(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    case LAYOUT_EV_CLEAR: draft_texture_clear(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

static int draft_triangle_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_triangle(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

draft_default_t *draft_create_default(layout_event_func event,align_pos_t align_pos,align_size_t align_size,float w,float h,uint32_t color,uint32_t border_color){
    draft_default_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }
    d->type=draft_default_type;
    d->event=event?event:draft_rect_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->width=w;
    d->height=h;
    d->color=color;
    d->border_color=border_color;
    return d;
}

void draft_draw_rect(void *p){
    draft_default_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    if(d->width<=0.0f||d->height<=0.0f){
        return;
    }

    SDL_FRect box={.x=d->x,.y=d->y,.w=d->width,.h=d->height};
    if(draft_has_border(d->border_color)){
        draft_set_draw_color(d->border_color);
        SDL_RenderFillRect(sdlgui_current->renderer,&box);
        if(d->width>2.0f&&d->height>2.0f){
            SDL_FRect inner={
                .x=d->x+1.0f,.y=d->y+1.0f,
                .w=d->width-2.0f,.h=d->height-2.0f
            };
            draft_set_draw_color(d->color);
            SDL_RenderFillRect(sdlgui_current->renderer,&inner);
        }
    }else{
        draft_set_draw_color(d->color);
        SDL_RenderFillRect(sdlgui_current->renderer,&box);
    }
}

void draft_draw_circle_w(void *p){
    draft_default_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    float radius=d->width/2.0f;
    float cx=d->x+d->width/2.0f;
    float cy=d->y+d->height/2.0f;

    if(draft_has_border(d->border_color)){
        draft_fill_circle(cx,cy,radius,draft_color(d->border_color));
        if(radius>1.0f){
            draft_fill_circle(cx,cy,radius-1.0f,draft_color(d->color));
        }
    }else{
        draft_fill_circle(cx,cy,radius,draft_color(d->color));
    }
}

void draft_draw_circle_h(void *p){
    draft_default_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    float radius=d->height/2.0f;
    float cx=d->x+d->width/2.0f;
    float cy=d->y+d->height/2.0f;

    if(draft_has_border(d->border_color)){
        draft_fill_circle(cx,cy,radius,draft_color(d->border_color));
        if(radius>1.0f){
            draft_fill_circle(cx,cy,radius-1.0f,draft_color(d->color));
        }
    }else{
        draft_fill_circle(cx,cy,radius,draft_color(d->color));
    }
}

draft_triangle_t *draft_create_triangle(align_pos_t align_pos,align_size_t align_size,float *vertex,uint32_t color,uint32_t border_color){
    if(vertex==NULL){
        return NULL;
    }
    draft_triangle_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }
    d->type=draft_triangle_type;
    d->event=draft_triangle_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;

    float min_x=vertex[0], min_y=vertex[1];
    float max_x=min_x, max_y=min_y;
    for(size_t i=1;i<3;i++){
        float x=vertex[i*2], y=vertex[i*2+1];
        if(x<min_x){ min_x=x; }
        if(x>max_x){ max_x=x; }
        if(y<min_y){ min_y=y; }
        if(y>max_y){ max_y=y; }
    }

    d->x=min_x;
    d->y=min_y;
    d->width=max_x-min_x;
    d->height=max_y-min_y;
    for(size_t i=0;i<3;i++){
        d->points[i][0]=vertex[i*2]-min_x;
        d->points[i][1]=vertex[i*2+1]-min_y;
    }
    d->color=color;
    d->border_color=border_color;
    return d;
}

void draft_draw_triangle(void *p){
    draft_triangle_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));

    SDL_Vertex v[3];
    SDL_FColor color=draft_fcolor(d->color);
    for(size_t i=0;i<3;i++){
        v[i].position=(SDL_FPoint){
            .x=d->x+d->points[i][0],
            .y=d->y+d->points[i][1]
        };
        v[i].color=color;
        v[i].tex_coord=(SDL_FPoint){.x=0,.y=0};
    }
    SDL_RenderGeometry(sdlgui_current->renderer,NULL,v,3,NULL,0);

    if(draft_has_border(d->border_color)){
        SDL_FPoint points[4];
        for(size_t i=0;i<3;i++){
            points[i]=v[i].position;
        }
        points[3]=v[0].position;
        draft_set_draw_color(d->border_color);
        SDL_RenderLines(sdlgui_current->renderer,points,4);
    }
}

draft_rrect_t *draft_create_rrect(align_pos_t align_pos,align_size_t align_size,float w,float h,float r,uint32_t color,uint32_t border_color){
    draft_rrect_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }
    int auto_radius=0;
    if(r<0.0f){
        auto_radius=1;
        r=(w<h?w:h)/2.0f;
        if(r<0.0f){
            r=0.0f;
        }
    }
    d->type=draft_rrect_type;
    d->event=draft_rrect_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->width=w;
    d->height=h;
    d->r=r;
    d->auto_radius=auto_radius?1u:0u;
    d->color=color;
    d->border_color=border_color;
    return d;
}

static void draft_paint_rrect(const draft_rrect_t *d,uint32_t color,uint32_t border,int fill_only){
    if(d->width<=0.0f||d->height<=0.0f){
        return;
    }

    /* 负半径（auto_radius）表示“全圆角”：按当前短边的一半计算 */
    float r=d->r;
    float max_r=(d->width<d->height?d->width:d->height)/2.0f;
    if(d->auto_radius||r<0.0f){
        r=max_r;
    }else if(r>max_r){
        r=max_r;
    }

    /* 局部高亮复用背景的内沿，避免重复叠加半透明边框和圆角。 */
    if(draft_has_border(border)&&(fill_only||border!=color)){
        if(!fill_only){
            draft_fill_rrect(d->x,d->y,d->width,d->height,r,draft_color(border));
        }
        if(d->width>2.0f&&d->height>2.0f){
            float inner_r=(r>1.0f)?r-1.0f:0.0f;
            draft_fill_rrect(d->x+1.0f,d->y+1.0f,d->width-2.0f,d->height-2.0f,inner_r,draft_color(color));
        }
    }else{
        draft_fill_rrect(d->x,d->y,d->width,d->height,r,draft_color(color));
    }
}

void draft_draw_rrect(void *p){
    draft_rrect_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    draft_paint_rrect(d,d->color,d->border_color,0);
}

static int draft_rrect_part_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_rrect_part(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

draft_rrect_part_t *draft_create_rrect_part(draft_rrect_t *rrect,SDL_FRect rect){
    if(rrect==NULL){
        return NULL;
    }
    draft_rrect_part_t *part=calloc(1,sizeof(*part));
    if(part==NULL){
        return NULL;
    }
    part->type=draft_rrect_part_type;
    part->event=draft_rrect_part_event;
    part->parent=NULL;
    part->align_pos=ALIGN_POS_FREE;
    part->align_size=ALIGN_SIZE_FIXED;
    part->rrect=rrect;
    part->rect=rect;
    part->x=rect.x;
    part->y=rect.y;
    part->width=rect.w;
    part->height=rect.h;
    return part;
}

draft_rrect_part_t *draft_create_rrect_part_xywh(draft_rrect_t *rrect,float x,float y,float w,float h){
    return draft_create_rrect_part(rrect,(SDL_FRect){.x=x,.y=y,.w=w,.h=h});
}

draft_rrect_part_t *draft_create_rrect_part_color(draft_rrect_t *rrect,float x,float y,float w,float h,uint32_t color){
    draft_rrect_part_t *part=draft_create_rrect_part(rrect,(SDL_FRect){.x=x,.y=y,.w=w,.h=h});
    if(part!=NULL){
        part->color=color;
    }
    return part;
}

static void draft_paint_rrect_part(draft_rrect_part_t *part,int fill_only){
    if(part==NULL||part->rrect==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_rrect_t *full=part->rrect;
    draft_update_layout(DRAFT_SUBLAYOUT(full));
    if(part->rect.w<=0.0f||part->rect.h<=0.0f||full->width<=0.0f||full->height<=0.0f){
        return;
    }

    SDL_Rect old;
    int had_clip=0;
    if(!layout_clip_begin(part->rect.x,part->rect.y,part->rect.w,part->rect.h,&old,&had_clip)){
        return;
    }
    uint32_t color=part->color?part->color:full->color;
    uint32_t border=part->border_color?part->border_color:full->border_color;
    draft_paint_rrect(full,color,border,fill_only);
    layout_clip_end(&old,had_clip);
}

void draft_draw_rrect_part(void *p){
    draft_paint_rrect_part(p,0);
}

void draft_draw_rrect_part_fill(draft_rrect_part_t *part){
    draft_paint_rrect_part(part,1);
}

/* 初始化一块已经是零值的内存；嵌入到其它 draft 时也复用这里。 */
static void draft_text_init(draft_text_t *d,align_pos_t align_pos,align_size_t align_size,
    TTF_Font *font,char *context,float wl,float hl,uint32_t color){
    d->type=draft_text_type;
    d->event=draft_text_event;
    d->selection=NULL;
    d->selectable=d->url_highlight=d->url_jump=d->url_ctrl_jump=0;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->can_enter=1;
    d->can_change=0;
    d->font=font;
    d->context=context;
    d->width_limit=wl;
    d->height_limit=hl;
    d->color=color;

    /* 不可变文字在 create 时直接测量并建立缓存；失败时绘制阶段会重试 */
    if(d->font!=NULL&&d->context!=NULL&&d->context[0]!='\0'&&sdlgui_current->renderer!=NULL){
        draft_text_rebuild_cache(d);
    }
}

draft_text_t *draft_create_text(align_pos_t align_pos,align_size_t align_size,TTF_Font *font,char *context,float wl,float hl,uint32_t color){
    draft_text_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }
    draft_text_init(d,align_pos,align_size,font,context,wl,hl,color);
    return d;
}

/* 释放 can_change=0 时缓存的整段纹理 */
void draft_text_clear(void *p){
    draft_text_t *d=p;
    if(d==NULL){
        return;
    }
    selection_text_clear(d);
    if(d->cache!=NULL){
        SDL_DestroyTexture(d->cache);
        d->cache=NULL;
    }
    d->cache_width=0.0f;
    d->cache_height=0.0f;
    d->cache_top=0.0f;
}

/* can_enter=0：把换行压成空格，整段按单行处理 */
static char *draft_text_single_line(const char *context){
    size_t length=strlen(context);
    char *copy=malloc(length+1);
    if(copy==NULL){
        return NULL;
    }
    for(size_t i=0;i<length;i++){
        char c=context[i];
        copy[i]=(c=='\n'||c=='\r')?' ':c;
    }
    copy[length]='\0';
    return copy;
}

/* 抬高字形边缘覆盖率的对比度：小字号在 1x 屏幕上会有一圈很淡的灰边，
 * 把 0~1 之间的覆盖率再加一点，笔画更实，视觉上更锐利。
 * 全透明和全不透明的像素保持不变。 */
SDL_Surface *draft_text_sharpen(SDL_Surface *surface){
    if(surface==NULL){
        return NULL;
    }
    const SDL_PixelFormatDetails *details=SDL_GetPixelFormatDetails(surface->format);
    if(details==NULL||!SDL_LockSurface(surface)){
        return surface;
    }
    SDL_Palette *palette=SDL_GetSurfacePalette(surface);

    uint8_t *base=(uint8_t *)surface->pixels;
    for(int y=0;y<surface->h;y++){
        uint32_t *row=(uint32_t *)(base+(size_t)y*(size_t)surface->pitch);
        for(int x=0;x<surface->w;x++){
            uint8_t r=0,g=0,b=0,a=0;
            SDL_GetRGBA(row[x],details,palette,&r,&g,&b,&a);
            float coverage=(float)a/255.0f;
            coverage=coverage+0.35f*coverage*(1.0f-coverage);
            a=(uint8_t)SDL_roundf(coverage*255.0f);
            row[x]=SDL_MapRGBA(details,palette,r,g,b,a);
        }
    }

    SDL_UnlockSurface(surface);
    return surface;
}

static SDL_Surface *draft_text_render_segment(draft_text_t *d,const char *text,size_t length,SDL_Color color){
    if(length==0){
        return NULL;
    }
    SDL_Surface *surface=NULL;
    if(d->width_limit>0.0f&&!d->center_ink){
        /* 宽度限制是逻辑坐标，换行宽度要换算成物理像素 */
        int wrap=(int)(d->width_limit*sdlgui_get_scale()+0.5f);
        if(wrap<1){
            wrap=1;
        }
        surface=TTF_RenderText_Blended_Wrapped(d->font,text,length,color,wrap);
    }else{
        surface=TTF_RenderText_Blended(d->font,text,length,color);
    }
    return draft_text_sharpen(surface);
}

/* 计算最终渲染宽高（逻辑坐标）；height_limit>0 时高度按裁剪后的结果算 */
static int draft_text_measure_size(draft_text_t *d,float *out_width,float *out_height){
    if(d->font==NULL||d->context==NULL||d->context[0]=='\0'){
        return 0;
    }
    float scale=sdlgui_get_scale();
    int line_height=TTF_GetFontHeight(d->font);
    if(line_height<=0){
        return 0;
    }

    SDL_Color color=draft_color(d->color);
    const char *context=d->context;
    char *single_line=NULL;
    if(!d->can_enter){
        single_line=draft_text_single_line(context);
        if(single_line==NULL){
            return 0;
        }
        context=single_line;
    }

    int max_width=0;
    int total_height=0;
    const char *start=context;
    while(start!=NULL&&*start!='\0'){
        const char *end=d->can_enter?strchr(start,'\n'):NULL;
        size_t length=end?(size_t)(end-start):strlen(start);

        SDL_Surface *surface=draft_text_render_segment(d,start,length,color);
        if(surface!=NULL){
            if(surface->w>max_width){
                max_width=surface->w;
            }
            total_height+=(d->width_limit>0.0f)?surface->h:line_height;
            SDL_DestroySurface(surface);
        }else{
            total_height+=line_height;
        }

        if(end==NULL||end[1]=='\0'){
            break;
        }
        start=end+1;
    }
    free(single_line);

    if(max_width<=0||total_height<=0){
        return 0;
    }

    float final_height=(float)total_height/scale;
    if(d->height_limit>0.0f&&final_height>d->height_limit){
        final_height=d->height_limit;
    }
    if(final_height<=0.0f){
        return 0;
    }

    *out_width=(float)max_width/scale;
    *out_height=final_height;
    return 1;
}

static int draft_text_row_visible(SDL_Surface *surface,int y,int width){
    for(int x=0;x<width;x++){
        uint8_t alpha=0;
        if(SDL_ReadSurfacePixel(surface,x,y,NULL,NULL,NULL,&alpha)&&alpha!=0){
            return 1;
        }
    }
    return 0;
}

static int draft_text_cache_surface(draft_text_t *d,SDL_Surface *surface){
    float scale=sdlgui_get_scale();
    int max_width=surface->w;
    int top=0;
    int bottom=surface->h;
    if(d->center_ink){
        if(d->width_limit>0.0f&&d->width_limit*scale<max_width){
            max_width=SDL_max(1,(int)SDL_ceilf(d->width_limit*scale));
        }
        /* 字体行框上下的透明留白可能不对称，居中时只度量可见行。 */
        while(top<bottom&&!draft_text_row_visible(surface,top,max_width)){
            top++;
        }
        while(bottom>top&&!draft_text_row_visible(surface,bottom-1,max_width)){
            bottom--;
        }
    }

    SDL_Texture *cache=SDL_CreateTextureFromSurface(sdlgui_current->renderer,surface);
    if(cache==NULL){
        return 0;
    }
    SDL_SetTextureScaleMode(cache,SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(cache,SDL_BLENDMODE_BLEND);

    d->cache=cache;
    d->cache_width=(float)max_width;     /* 物理像素 */
    d->cache_height=(float)(bottom-top);
    d->cache_top=(float)top;

    d->width=(float)max_width/scale;     /* 逻辑坐标 */
    d->height=d->cache_height/scale;
    if(d->height_limit>0.0f&&d->height>d->height_limit){
        d->height=d->height_limit;
    }
    return 1;
}

/* can_change=0：把整段文本合成为一张纹理，之后只做 blit。
 * 合成表面用物理像素，d->width/height 存逻辑尺寸。 */
int draft_text_rebuild_cache(draft_text_t *d){
    int line_height=TTF_GetFontHeight(d->font);
    if(line_height<=0){
        return 0;
    }

    SDL_Color color=draft_color(d->color);
    const char *context=d->context;
    char *single_line=NULL;
    if(!d->can_enter||d->center_ink){
        single_line=draft_text_single_line(context);
        if(single_line==NULL){
            return 0;
        }
        context=single_line;
    }
    if(d->center_ink){
        SDL_Surface *surface=draft_text_render_segment(d,context,strlen(context),color);
        free(single_line);
        if(surface==NULL){
            return 0;
        }
        int cached=draft_text_cache_surface(d,surface);
        SDL_DestroySurface(surface);
        return cached;
    }

    /* 第一遍：算总宽高（物理像素） */
    int max_width=0;
    int total_height=0;
    const char *start=context;
    while(start!=NULL&&*start!='\0'){
        const char *end=d->can_enter?strchr(start,'\n'):NULL;
        size_t length=end?(size_t)(end-start):strlen(start);

        SDL_Surface *surface=draft_text_render_segment(d,start,length,color);
        if(surface!=NULL){
            if(surface->w>max_width){
                max_width=surface->w;
            }
            total_height+=(d->width_limit>0.0f)?surface->h:line_height;
            SDL_DestroySurface(surface);
        }else{
            total_height+=line_height;
        }

        if(end==NULL||end[1]=='\0'){
            break;
        }
        start=end+1;
    }

    if(max_width<=0||total_height<=0){
        free(single_line);
        return 0;
    }

    SDL_Surface *composite=SDL_CreateSurface(max_width,total_height,SDL_PIXELFORMAT_RGBA32);
    if(composite==NULL){
        free(single_line);
        return 0;
    }
    SDL_ClearSurface(composite,0.0f,0.0f,0.0f,0.0f);

    /* 第二遍：把每段文字画到合成表面上 */
    int y=0;
    start=context;
    while(start!=NULL&&*start!='\0'){
        const char *end=d->can_enter?strchr(start,'\n'):NULL;
        size_t length=end?(size_t)(end-start):strlen(start);

        SDL_Surface *surface=draft_text_render_segment(d,start,length,color);
        if(surface!=NULL){
            SDL_Rect dst={.x=0,.y=y,.w=surface->w,.h=surface->h};
            /* TTF 表面是直通 alpha；用 NONE 复制才能保持直通 alpha，
             * 否则 BLEND 到透明合成表面会把颜色预乘，绘制时产生深色描边。 */
            SDL_SetSurfaceBlendMode(surface,SDL_BLENDMODE_NONE);
            SDL_BlitSurface(surface,NULL,composite,&dst);
            y+=(d->width_limit>0.0f)?surface->h:line_height;
            SDL_DestroySurface(surface);
        }else{
            y+=line_height;
        }

        if(end==NULL||end[1]=='\0'){
            break;
        }
        start=end+1;
    }

    int cached=draft_text_cache_surface(d,composite);
    SDL_DestroySurface(composite);
    free(single_line);
    return cached;
}

/* can_change!=0：每帧重新画，不保留缓存 */
static void draft_text_draw_direct(draft_text_t *d){
    float scale=sdlgui_get_scale();
    int line_height_px=TTF_GetFontHeight(d->font);
    if(line_height_px<=0){
        return;
    }
    float line_height=(float)line_height_px/scale;

    SDL_Color color=draft_color(d->color);
    const char *context=d->context;
    char *single_line=NULL;
    if(!d->can_enter){
        single_line=draft_text_single_line(context);
        if(single_line==NULL){
            return;
        }
        context=single_line;
    }

    float y=d->y;
    float used=0.0f;
    const char *start=context;
    while(start!=NULL&&*start!='\0'){
        const char *end=d->can_enter?strchr(start,'\n'):NULL;
        size_t length=end?(size_t)(end-start):strlen(start);

        SDL_Surface *surface=draft_text_render_segment(d,start,length,color);
        float advance=line_height;
        if(surface!=NULL){
            float draw_height=(float)surface->h/scale;
            if(d->height_limit>0.0f){
                float remain=d->height_limit-used;
                if(remain<=0.0f){
                    SDL_DestroySurface(surface);
                    break;
                }
                if(draw_height>remain){
                    draw_height=remain;
                }
            }

            SDL_Texture *tex=SDL_CreateTextureFromSurface(sdlgui_current->renderer,surface);
            if(tex!=NULL){
                SDL_SetTextureScaleMode(tex,SDL_SCALEMODE_NEAREST);
                SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);
                float src_height=draw_height*scale;
                if(src_height>(float)surface->h){
                    src_height=(float)surface->h;
                }
                SDL_FRect src={.x=0,.y=0,.w=(float)surface->w,.h=src_height};
                SDL_FRect dst={.x=draft_snap_pixel(d->x),.y=draft_snap_pixel(y),
                               .w=(float)surface->w/scale,.h=draw_height};
                SDL_RenderTexture(sdlgui_current->renderer,tex,&src,&dst);
                SDL_DestroyTexture(tex);
            }
            if(d->width_limit>0.0f){
                advance=(float)surface->h/scale;
            }
            SDL_DestroySurface(surface);
        }

        used+=advance;
        y+=advance;
        if(d->height_limit>0.0f&&used>=d->height_limit){
            break;
        }
        if(end==NULL||end[1]=='\0'){
            break;
        }
        start=end+1;
    }

    free(single_line);
}

void draft_draw_text(void *p){
    draft_text_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    if(d->font==NULL||d->context==NULL||d->context[0]=='\0'){
        draft_text_clear(d);
        return;
    }

    if(d->can_change){
        if(d->cache!=NULL){
            draft_text_clear(d);
        }
        float width=0.0f;
        float height=0.0f;
        if(!draft_text_measure_size(d,&width,&height)){
            return;
        }
        d->width=width;
        d->height=height;
        draft_update_layout(DRAFT_SUBLAYOUT(d));
        selection_text_draw(d,(SDL_FRect){d->x,d->y,d->width,d->height});
        draft_text_draw_direct(d);
        return;
    }

    if(d->cache==NULL&&!draft_text_rebuild_cache(d)){
        return;
    }

    draft_update_layout(DRAFT_SUBLAYOUT(d));

    float width=d->width;
    float height=d->height;
    if(width<=0.0f||height<=0.0f){
        return;
    }

    /* 纹理按物理像素缓存，dst 用逻辑尺寸；两者相差 ui_scale 倍 */
    float src_height=height*sdlgui_get_scale();
    if(src_height>d->cache_height){
        src_height=d->cache_height;
    }
    SDL_FRect src={.x=0,.y=d->cache_top,.w=d->cache_width,.h=src_height};
    SDL_FRect dst={.x=draft_snap_pixel(d->x),.y=draft_snap_pixel(d->y),.w=width,.h=height};
    selection_text_draw(d,dst);
    SDL_RenderTexture(sdlgui_current->renderer,d->cache,&src,&dst);
}

void draft_texture_clear(void *p){
    draft_texture_t *d=p;
    if(d==NULL){
        return;
    }
    if(d->tex!=NULL){
        if(d->owns_texture){
            SDL_DestroyTexture(d->tex);
        }
        d->tex=NULL;
    }
    d->owns_texture=0;
}

/* 解析纹理目标尺寸：w/h 都 <=0 时用原尺寸；只有一个 <=0 时按原宽高比缩放。 */
static int draft_texture_size(SDL_Texture *tex,float w,float h,float *out_w,float *out_h){
    float tex_w=0.0f;
    float tex_h=0.0f;
    if(!SDL_GetTextureSize(tex,&tex_w,&tex_h)||tex_w<=0.0f||tex_h<=0.0f){
        return 0;
    }

    if(w<=0.0f&&h<=0.0f){
        w=tex_w;
        h=tex_h;
    }else if(w<=0.0f){
        w=tex_w*(h/tex_h);
    }else if(h<=0.0f){
        h=tex_h*(w/tex_w);
    }

    *out_w=w;
    *out_h=h;
    return 1;
}

/* 公共入口只接收用户已有的纹理，不接管所有权；失败时 tex 仍归调用方。
 * w/h 任一 <=0 时按原图比例缩放；都为 <=0 时使用原尺寸。 */
draft_texture_t *draft_create_texture(align_pos_t align_pos,align_size_t align_size,SDL_Texture *tex,float w,float h){
    if(tex==NULL){
        return NULL;
    }

    draft_texture_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }
    d->type=draft_texture_type;
    d->event=draft_texture_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->tex=tex;
    d->owns_texture=0;

    if(!draft_texture_size(tex,w,h,&d->width,&d->height)){
        d->tex=NULL;
        free(d);
        return NULL;
    }
    return d;
}

/* 图片加载路径自己创建纹理，也由自己释放，所以不经过 draft_create_texture。 */
static draft_texture_t *draft_create_texture_from_surface(align_pos_t align_pos,align_size_t align_size,SDL_Surface *surface,float w,float h){
    if(surface==NULL){
        return NULL;
    }
    if(sdlgui_current->renderer==NULL){
        SDL_DestroySurface(surface);
        return NULL;
    }

    SDL_Texture *tex=SDL_CreateTextureFromSurface(sdlgui_current->renderer,surface);
    SDL_DestroySurface(surface);
    if(tex==NULL){
        return NULL;
    }

    draft_texture_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        SDL_DestroyTexture(tex);
        return NULL;
    }
    d->type=draft_texture_type;
    d->event=draft_texture_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->tex=tex;
    d->owns_texture=1;   /* 图片路径创建的纹理由 draft 释放 */

    if(!draft_texture_size(tex,w,h,&d->width,&d->height)){
        SDL_DestroyTexture(tex);
        free(d);
        return NULL;
    }
    return d;
}

draft_texture_t *draft_create_picture_from_memory(align_pos_t align_pos,align_size_t align_size,const char *file,size_t size,float w,float h){
    if(file==NULL||size==0){
        return NULL;
    }
    SDL_IOStream *io=SDL_IOFromConstMem(file,size);
    if(io==NULL){
        return NULL;
    }
    SDL_Surface *surface=IMG_Load_IO(io,true);
    return draft_create_texture_from_surface(align_pos,align_size,surface,w,h);
}

draft_texture_t *draft_create_picture(align_pos_t align_pos,align_size_t align_size,const char *path,float w,float h){
    if(path==NULL){
        return NULL;
    }
    SDL_Surface *surface=IMG_Load(path);
    return draft_create_texture_from_surface(align_pos,align_size,surface,w,h);
}

/* ---- 图标 + 文字 ---- */

typedef struct {
    int is_icon;
    SDL_Surface *surface;   /* 文字段；图标段为 NULL，由本函数释放 */
    SDL_Texture *icon;      /* 图标段；借用主题纹理，不释放 */
    int width;
    int height;
}icon_text_part_t;

typedef darray_t(icon_text_part_t) icon_text_parts_t;

static int draft_icon_text_name_start(char c){
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_';
}

static int draft_icon_text_name_char(char c){
    return draft_icon_text_name_start(c)||(c>='0'&&c<='9');
}

/* 文字段按单行处理：换行符替换成空格，绝不调用 Wrapped 版本 */
static SDL_Surface *draft_icon_text_render_segment(TTF_Font *font,const char *text,size_t length,SDL_Color color){
    if(length==0){
        return NULL;
    }

    char *copy=malloc(length+1);
    if(copy==NULL){
        return NULL;
    }
    for(size_t i=0;i<length;i++){
        char c=text[i];
        copy[i]=(c=='\n'||c=='\r')?' ':c;
    }
    copy[length]='\0';

    SDL_Surface *surface=TTF_RenderText_Blended(font,copy,length,color);
    free(copy);
    return draft_text_sharpen(surface);
}

static int draft_icon_text_add_segment(icon_text_parts_t *parts,TTF_Font *font,const char *text,size_t length,SDL_Color color){
    SDL_Surface *surface=draft_icon_text_render_segment(font,text,length,color);
    if(surface==NULL){
        return 0;
    }

    icon_text_part_t part={
        .is_icon=0,
        .surface=surface,
        .icon=NULL,
        .width=surface->w,
        .height=surface->h
    };
    if(da_add(sizeof(part),parts,&part)!=0){
        SDL_DestroySurface(surface);
        return 0;
    }
    return 1;
}

static int draft_icon_text_add_icon(icon_text_parts_t *parts,SDL_Texture *icon,int icon_height){
    if(icon==NULL){
        return 1;   /* 没有可用图标时跳过这个占位符 */
    }

    float texture_w=0.0f;
    float texture_h=0.0f;
    if(!SDL_GetTextureSize(icon,&texture_w,&texture_h)||texture_w<=0.0f||texture_h<=0.0f){
        return 1;
    }

    int height=icon_height;
    int width=(int)SDL_roundf(texture_w*(float)height/texture_h);
    if(width<1){
        width=1;
    }

    icon_text_part_t part={
        .is_icon=1,
        .surface=NULL,
        .icon=icon,
        .width=width,
        .height=height
    };
    return da_add(sizeof(part),parts,&part)==0?1:0;
}

static void draft_icon_text_free_parts(icon_text_parts_t *parts){
    for(size_t i=0;i<parts->size;i++){
        if(parts->arr[i].surface!=NULL){
            SDL_DestroySurface(parts->arr[i].surface);
        }
    }
    da_clear(parts);
}

/* 把 context 拆成文字段和图标段。
 * - \字母/下划线 开头：取最长的 [A-Za-z0-9_]* 作为 name，换成图标
 * - \\：输出一个反斜杠
 * - 末尾单独的 \：忽略
 * - 其他 \x：保留反斜杠，继续当普通文字处理
 * 文字段内部如果有换行符，渲染时替换为空格，保证单行。 */
draft_texture_t *draft_create_icon_with_text(align_pos_t align_pos,align_size_t align_size,TTF_Font *font,char *context,float wl,float hl,uint32_t color){
    if(font==NULL||context==NULL||context[0]=='\0'||sdlgui_current->renderer==NULL){
        return NULL;
    }

    int line_height=TTF_GetFontHeight(font);
    if(line_height<=0){
        return NULL;
    }

    SDL_Color text_color=draft_color(color);
    float scale=sdlgui_get_scale();

    /* 图标高度取 hl（逻辑坐标）；hl<=0 时退回字体行高 */
    int icon_height=line_height;
    if(hl>0.0f){
        icon_height=(int)SDL_roundf(hl*scale);
        if(icon_height<1){
            icon_height=1;
        }
    }

    icon_text_parts_t parts;
    da_init(&parts);
    int has_icon=0;

    const char *p=context;
    const char *literal=p;
    while(*p!='\0'){
        if(*p!='\\'){
            p++;
            continue;
        }

        /* 先把反斜杠之前的文字冲出来 */
        if(p>literal){
            if(!draft_icon_text_add_segment(&parts,font,literal,(size_t)(p-literal),text_color)){
                draft_icon_text_free_parts(&parts);
                return NULL;
            }
        }

        if(p[1]=='\0'){
            /* 末尾单独的反斜杠：跳过 */
            p++;
            literal=p;
            break;
        }

        if(p[1]=='\\'){
            /* 转义反斜杠：只保留一个 */
            if(!draft_icon_text_add_segment(&parts,font,p,1,text_color)){
                draft_icon_text_free_parts(&parts);
                return NULL;
            }
            p+=2;
            literal=p;
            continue;
        }

        if(draft_icon_text_name_start(p[1])){
            const char *name=p+1;
            const char *end=name+1;
            while(draft_icon_text_name_char(*end)){
                end++;
            }
            size_t length=(size_t)(end-name);

            char small[64];
            char *copy=(length<sizeof(small))?small:malloc(length+1);
            if(copy==NULL){
                draft_icon_text_free_parts(&parts);
                return NULL;
            }
            memcpy(copy,name,length);
            copy[length]='\0';

            SDL_Texture *icon=theme_obtain_icon(copy,hl>0.0f?hl:(float)line_height/scale);
            if(copy!=small){
                free(copy);
            }

            size_t before=parts.size;
            if(!draft_icon_text_add_icon(&parts,icon,icon_height)){
                draft_icon_text_free_parts(&parts);
                return NULL;
            }
            if(parts.size>before){
                has_icon=1;
            }

            p=end;
            literal=p;
            continue;
        }

        /* 其他 \x：保留反斜杠，继续按普通文字扫描 */
        p++;
    }

    if(p>literal){
        if(!draft_icon_text_add_segment(&parts,font,literal,(size_t)(p-literal),text_color)){
            draft_icon_text_free_parts(&parts);
            return NULL;
        }
    }

    if(parts.size==0){
        draft_icon_text_free_parts(&parts);
        return NULL;
    }

    float natural_width=0.0f;
    for(size_t i=0;i<parts.size;i++){
        natural_width+=(float)parts.arr[i].width;
    }
    if(natural_width<1.0f){
        draft_icon_text_free_parts(&parts);
        return NULL;
    }

    int target_width=(int)SDL_ceilf(natural_width);
    int target_height=line_height;
    if(has_icon&&icon_height>target_height){
        target_height=icon_height;
    }

    /* wl 仍然限制宽度；不换行，超过时裁剪 */
    if(wl>0.0f){
        float limit=wl*scale;
        if(limit<1.0f){
            limit=1.0f;
        }
        if((float)target_width>limit){
            target_width=(int)SDL_ceilf(limit);
        }
    }
    if(target_width<1||target_height<1){
        draft_icon_text_free_parts(&parts);
        return NULL;
    }

    SDL_Texture *canvas=SDL_CreateTexture(sdlgui_current->renderer,SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_TARGET,target_width,target_height);
    if(canvas==NULL){
        draft_icon_text_free_parts(&parts);
        return NULL;
    }
    /* 图标/文字以直通 alpha 绘制到透明目标上，目标内容因此是预乘 alpha；
     * 之后按预乘方式混合，避免文字和图标边缘出现深色描边。 */
    SDL_SetTextureBlendMode(canvas,SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(canvas,SDL_SCALEMODE_NEAREST);

    SDL_Texture *previous=SDL_GetRenderTarget(sdlgui_current->renderer);
    if(!SDL_SetRenderTarget(sdlgui_current->renderer,canvas)){
        SDL_DestroyTexture(canvas);
        draft_icon_text_free_parts(&parts);
        return NULL;
    }

    SDL_SetRenderDrawColor(sdlgui_current->renderer,0,0,0,0);
    SDL_RenderClear(sdlgui_current->renderer);

    float x=0.0f;
    for(size_t i=0;i<parts.size;i++){
        icon_text_part_t *part=&parts.arr[i];
        if(part->is_icon){
            /* 合成目标是物理像素，垂直居中取整，避免 0.5px 偏移 */
            SDL_FRect dst={
                .x=SDL_roundf(x),
                .y=SDL_roundf(((float)target_height-(float)part->height)*0.5f),
                .w=(float)part->width,
                .h=(float)part->height
            };
            SDL_RenderTexture(sdlgui_current->renderer,part->icon,NULL,&dst);
        }else if(part->surface!=NULL){
            SDL_Texture *tex=SDL_CreateTextureFromSurface(sdlgui_current->renderer,part->surface);
            if(tex!=NULL){
                SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);
                /* 文字段按原始像素 1:1 画进合成纹理，不参与线性缩放 */
                SDL_SetTextureScaleMode(tex,SDL_SCALEMODE_NEAREST);
                SDL_FRect dst={
                    .x=SDL_roundf(x),
                    .y=SDL_roundf(((float)target_height-(float)part->surface->h)*0.5f),
                    .w=(float)part->surface->w,
                    .h=(float)part->surface->h
                };
                SDL_RenderTexture(sdlgui_current->renderer,tex,NULL,&dst);
                SDL_DestroyTexture(tex);
            }
        }
        x+=(float)part->width;
    }

    SDL_SetRenderTarget(sdlgui_current->renderer,previous);
    draft_icon_text_free_parts(&parts);

    draft_texture_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        SDL_DestroyTexture(canvas);
        return NULL;
    }
    d->type=draft_texture_type;
    d->event=draft_texture_event;
    d->parent=NULL;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->tex=canvas;
    d->owns_texture=1;
    d->width=(float)target_width/scale;
    d->height=(float)target_height/scale;
    return d;
}

void draft_draw_texture(void *p){
    draft_texture_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    if(d->tex==NULL){
        return;
    }

    float w=d->width;
    float h=d->height;
    if(w<=0.0f||h<=0.0f){
        SDL_GetTextureSize(d->tex,&w,&h);
    }

    /* 纹理按物理像素对齐，避免 0.5px 的居中偏移把文字采样糊 */
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    float x=SDL_roundf(d->x*scale)/scale;
    float y=SDL_roundf(d->y*scale)/scale;
    w=SDL_roundf(w*scale)/scale;
    h=SDL_roundf(h*scale)/scale;
    SDL_FRect dst={.x=x,.y=y,.w=w,.h=h};
    SDL_RenderTexture(sdlgui_current->renderer,d->tex,NULL,&dst);
}



/* ---- 单个图标 + 一段文字的草稿 ---- */

/* 按 show_text 重新计算草稿的自然尺寸：隐藏文字时只保留图标。 */
static void draft_icon_text_measure(draft_icon_text_t *d){
    float icon_extent=d->icon!=NULL?d->icon_size:0.0f;
    float text_width=0.0f;
    float text_height=0.0f;
    if(d->show_text){
        if(d->icon!=NULL){
            icon_extent+=d->gap;
        }
        text_width=d->text.width;
        text_height=d->text.height;
    }
    d->width=icon_extent+text_width;
    d->height=SDL_max(d->icon!=NULL?d->icon_size:0.0f,text_height);
}

draft_icon_text_t *draft_create_icon_text(align_pos_t align_pos,align_size_t align_size,
    SDL_Texture *icon,float icon_size,float gap,TTF_Font *font,const char *context,uint32_t color){
    if(icon_size<0.0f||gap<0.0f){
        return NULL;
    }
    draft_icon_text_t *d=calloc(1,sizeof(*d));
    if(d==NULL){
        return NULL;
    }

    char *copy=SDL_strdup(context!=NULL?context:"");
    if(copy==NULL){
        free(d);
        return NULL;
    }

    d->type=draft_icon_text_type;
    d->event=draft_icon_text_event;
    d->icon=icon;
    d->icon_size=icon_size;
    d->gap=gap;
    d->text_alpha=255;
    d->show_text=1;
    d->align_pos=align_pos;
    d->align_size=align_size;
    draft_text_init(&d->text,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,font,copy,0.0f,0.0f,color);
    draft_icon_text_measure(d);
    return d;
}

void draft_draw_icon_text(void *p){
    draft_icon_text_t *d=p;
    if(d==NULL||sdlgui_current->renderer==NULL){
        return;
    }
    draft_icon_text_measure(d);
    draft_update_layout(DRAFT_SUBLAYOUT(d));

    float icon_extent=0.0f;
    if(d->icon!=NULL&&d->icon_size>0.0f){
        SDL_FRect dst={
            .x=draft_snap_pixel(d->x),
            .y=draft_snap_pixel(d->y+(d->height-d->icon_size)/2.0f),
            .w=d->icon_size,
            .h=d->icon_size
        };
        SDL_RenderTexture(sdlgui_current->renderer,d->icon,NULL,&dst);
        if(d->show_text){
            icon_extent=d->icon_size+d->gap;
        }
    }

    if(!d->show_text||d->text_alpha==0){
        return;
    }
    d->text.x=draft_snap_pixel(d->x+icon_extent);
    d->text.y=draft_snap_pixel(d->y+(d->height-d->text.height)/2.0f);
    if(d->text.cache!=NULL){
        SDL_SetTextureAlphaMod(d->text.cache,d->text_alpha);
        draft_draw_text(&d->text);
        SDL_SetTextureAlphaMod(d->text.cache,255);
    }else{
        draft_draw_text(&d->text);
    }
}

void draft_icon_text_clear(void *p){
    draft_icon_text_t *d=p;
    if(d==NULL){
        return;
    }
    draft_text_clear(&d->text);
    SDL_free(d->text.context);
    d->text.context=NULL;
}


/* ---- 各判定框的命中判定 ----
   每个判定框结构体都以 SUBLAYOUT_DEF 开头，可直接当成 sublayout_t 做对齐；
   check 指到下面自己的判定函数。
   签名统一为 int (*)(void *sublayout,float x,float y)：
   x,y 是鼠标的窗口坐标，子布局的 x/y 也已经是窗口绝对坐标
   （相对定位由 layout_update() 按 parent+align 算好，这里不再加偏移）。
   命中返回 TRUE。 */

int bbox_check_rect(void *p,float x,float y){ /* 矩形 */
    bbox_default_t *sl=p;
    layout_align((sublayout_t *)sl);

    return x>=sl->x && x<=sl->x+sl->width
        && y>=sl->y && y<=sl->y+sl->height;
}

int bbox_check_triangle(void *p,float x,float y){
    bbox_triangle_t *sl=p;
    layout_align((sublayout_t *)sl);

    float x1=sl->x+sl->points[0][0], y1=sl->y+sl->points[0][1];
    float x2=sl->x+sl->points[1][0], y2=sl->y+sl->points[1][1];
    float x3=sl->x+sl->points[2][0], y3=sl->y+sl->points[2][1];

    float d1=(x-x1)*(y2-y1)-(y-y1)*(x2-x1);
    float d2=(x-x2)*(y3-y2)-(y-y2)*(x3-x2);
    float d3=(x-x3)*(y1-y3)-(y-y3)*(x1-x3);

    int has_neg=(d1<0.0f)||(d2<0.0f)||(d3<0.0f);
    int has_pos=(d1>0.0f)||(d2>0.0f)||(d3>0.0f);
    return !(has_neg&&has_pos);   /* 三个叉积同号 = 在内部；顶点顺时针逆时针都适用，边上算命中 */
}

int bbox_check_rrect(void *p,float x,float y){ /* 圆角矩形 */
    bbox_rrect_t *sl=p;
    layout_align((sublayout_t *)sl);

    float w=sl->width, h=sl->height;
    float px=x-sl->x;
    float py=y-sl->y;

    if(px<0.0f||py<0.0f||px>w||py>h){
        return FALSE;          /* 外接矩形粗筛 */
    }

    float r=sl->r;
    float max_r=(w<h?w:h)/2.0f;
    if(sl->auto_radius||r<0.0f){
        r=max_r;               /* 负半径 = 全圆角，取短边的一半 */
    }else if(r>max_r){
        r=max_r;
    }
    if(r<=0.0f){
        return TRUE;           /* 没圆角，退化成普通矩形 */
    }

    /* 内矩形是四条边各内缩 r；落在四个角上的点再按到圆心的距离判圆弧 */
    float cx=(px<r)?r:((px>w-r)?w-r:px);
    float cy=(py<r)?r:((py>h-r)?h-r:py);
    float dx=px-cx, dy=py-cy;
    return dx*dx+dy*dy<=r*r;
}

/* 圆形（判定框是 bbox_default_t）：
   圆要正圆，宽高又可能不相等，所以拆成两个函数，选哪个由调用方按意图定 */

int bbox_check_circle_w(void *p,float x,float y){
    /* 高向宽看齐：直径取 width，圆心在判定框中心（宽>高时圆会上下超出框） */
    bbox_default_t *sl=p;
    layout_align((sublayout_t *)sl);

    float r=sl->width/2.0f;
    float cx=sl->x+sl->width/2.0f;
    float cy=sl->y+sl->height/2.0f;
    float dx=x-cx, dy=y-cy;
    return dx*dx+dy*dy<=r*r;
}

int bbox_check_circle_h(void *p,float x,float y){
    /* 宽向高看齐：直径取 height，圆心在判定框中心（高>宽时圆会左右超出框） */
    bbox_default_t *sl=p;
    layout_align((sublayout_t *)sl);

    float r=sl->height/2.0f;
    float cx=sl->x+sl->width/2.0f;
    float cy=sl->y+sl->height/2.0f;
    float dx=x-cx, dy=y-cy;
    return dx*dx+dy*dy<=r*r;
}

bbox_default_t *bbox_create_default(bbox_check_func check,align_pos_t align_pos,align_size_t align_size,float w,float h){
    bbox_default_t *bbox=calloc(1,sizeof(*bbox));
    if(bbox==NULL){
        return NULL;
    }
    bbox->type=bbox_default_type;
    bbox->check=check?check:bbox_check_rect;
    bbox->align_pos=align_pos;
    bbox->align_size=align_size;
    bbox->width=w;
    bbox->height=h;
    return bbox;
}

bbox_triangle_t *bbox_create_triangle(align_pos_t align_pos,align_size_t align_size,float *vertex){
    if(vertex==NULL){
        return NULL;
    }
    bbox_triangle_t *bbox=calloc(1,sizeof(*bbox));
    if(bbox==NULL){
        return NULL;
    }
    bbox->type=bbox_triangle_type;
    bbox->check=bbox_check_triangle;
    bbox->align_pos=align_pos;
    bbox->align_size=align_size;

    float min_x=vertex[0], min_y=vertex[1];
    float max_x=min_x, max_y=min_y;
    for(size_t i=1;i<3;i++){
        float x=vertex[i*2], y=vertex[i*2+1];
        if(x<min_x){ min_x=x; }
        if(x>max_x){ max_x=x; }
        if(y<min_y){ min_y=y; }
        if(y>max_y){ max_y=y; }
    }
    bbox->x=min_x;
    bbox->y=min_y;
    bbox->width=max_x-min_x;
    bbox->height=max_y-min_y;
    for(size_t i=0;i<3;i++){
        bbox->points[i][0]=vertex[i*2]-min_x;
        bbox->points[i][1]=vertex[i*2+1]-min_y;
    }
    return bbox;
}

bbox_rrect_t *bbox_create_rrect(align_pos_t align_pos,align_size_t align_size,float w,float h,float r){
    bbox_rrect_t *bbox=calloc(1,sizeof(*bbox));
    if(bbox==NULL){
        return NULL;
    }
    int auto_radius=0;
    if(r<0.0f){
        auto_radius=1;
        r=(w<h?w:h)/2.0f;
        if(r<0.0f){
            r=0.0f;
        }
    }
    bbox->type=bbox_rrect_type;
    bbox->check=bbox_check_rrect;
    bbox->align_pos=align_pos;
    bbox->align_size=align_size;
    bbox->width=w;
    bbox->height=h;
    bbox->r=r;
    bbox->auto_radius=auto_radius?1u:0u;
    return bbox;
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
    l->need_bounce=1;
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
    for(size_t i=0;i<l->sons.size;i++){
        layout_delete(l->sons.arr[i]);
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
    sdlgui_current->wide_width=LAYOUT_DEFAULT_WIDE_WIDTH;
}

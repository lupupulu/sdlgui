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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdlgui.h"
#include "sdlgui_internal.h"
#include "sdlgui_app.h"
#include "CDS/darray.h"

#define TRUE 1
#define FALSE 0

int layout_dispatch(void *p,layout_event_t ev){
    sublayout_t *sl=p;
    if(!sl||!sl->event){
        return LAYOUT_EVENT_UNHANDLED;
    }
    layout_window_t *previous=sdlgui_current;
    if(ev==LAYOUT_EV_SUSPEND&&!layout_is(p,LAYOUT_DEFAULT)){
        return LAYOUT_EVENT_UNHANDLED;
    }
    int result=ev==LAYOUT_EV_SUSPEND?
        sl->event(p,ev,(int)((layout_t *)p)->suspended):sl->event(p,ev);
    sdlgui_current=previous;
    return result;
}

const char *layout_type_name_base(layout_type_t type){
    switch(type){
    case DRAFT_DEFAULT: return "draft_default";
    case DRAFT_TRIANGLE: return "draft_triangle";
    case DRAFT_RRECT: return "draft_rrect";
    case DRAFT_RRECT_PART: return "draft_rrect_part";
    case DRAFT_TEXT: return "draft_text";
    case DRAFT_TEXTURE: return "draft_texture";
    case DRAFT_ICON_TEXT: return "draft_icon_text";
    case DRAFT_LINE: return "draft_line";
    case DRAFT_CORNER_BADGE: return "draft_corner_badge";
    case BBOX_DEFAULT: return "bbox_default";
    case BBOX_TRIANGLE: return "bbox_triangle";
    case BBOX_RRECT: return "bbox_rrect";
    default: return NULL;
    }
}

const char *layout_type_name(layout_type_t type){
    const char *name=layout_type_name_base(type);
    if(name!=NULL){
        return name;
    }
    name=layout_type_name_layout(type);
    if(name!=NULL){
        return name;
    }
    name=layout_type_name_widget(type);
    if(name!=NULL){
        return name;
    }
    name=layout_type_name_input(type);
    if(name!=NULL){
        return name;
    }
    name=layout_type_name_selection(type);
    if(name!=NULL){
        return name;
    }
    return type>=TYPE_USER?"user":"?";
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

/* 把绘制限制在 [x,x+w) x [y,y+h) 内；已有裁剪区时取交集。
 * 成功返回 1，old/had_clip 用于 layout_clip_end() 恢复原来的裁剪状态。 */
int layout_clip_begin(float x,float y,float w,float h,SDL_Rect *old,int *had_clip){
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

void layout_clip_end(const SDL_Rect *old,int had_clip){
    SDL_SetRenderClipRect(sdlgui_current->renderer,had_clip?old:NULL);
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

void layout_align(sublayout_t *l){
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

/* ---- 绘制草稿（draft） ----
   draft 不是 layout，不进入 layout 的 sons 树；它以 sublayout_t 开头，
   带有 draw/update 回调，容器可以直接按 draw 函数指针调用。parent 留给
   容器挂接时填写，未挂接时按根布局定位；draw 里会用 align 重新算一次
   x/y/宽高。 */

#define DRAFT_SUBLAYOUT(d) ((sublayout_t *)(d))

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
float draft_snap_pixel(float value){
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

static int draft_line_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_line(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t draft_line_type[]={DRAFT_LINE,TYPE_END};

draft_line_t *draft_create_line(align_pos_t align_pos,align_size_t align_size,float w,float h,uint32_t color){
    draft_line_t *d=calloc(1,sizeof(*d));
    if(!d){
        return NULL;
    }
    d->type=draft_line_type;
    d->event=draft_line_event;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->width=w;
    d->height=h;
    d->color=color;
    return d;
}

void draft_draw_line(void *p){
    draft_line_t *d=p;
    SDL_Renderer *renderer=sdlgui_get_renderer();
    if(!d||!renderer){
        return;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    SDL_Color old;
    if(!SDL_GetRenderDrawColor(renderer,&old.r,&old.g,&old.b,&old.a)){
        return;
    }
    draft_set_draw_color(d->color);
    SDL_RenderLine(renderer,d->x,d->y,d->x+d->width,d->y+d->height);
    SDL_SetRenderDrawColor(renderer,old.r,old.g,old.b,old.a);
}

static int draft_corner_badge_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_corner_badge(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t draft_corner_badge_type[]={DRAFT_CORNER_BADGE,TYPE_END};

draft_corner_badge_t *draft_create_corner_badge(align_pos_t align_pos,align_size_t align_size,float side,uint32_t color,TTF_Font *font,const char *label){
    if(side<=0||!font||!label){
        return NULL;
    }
    draft_corner_badge_t *d=calloc(1,sizeof(*d));
    if(!d){
        return NULL;
    }
    d->type=draft_corner_badge_type;
    d->event=draft_corner_badge_event;
    d->align_pos=align_pos;
    d->align_size=align_size;
    d->width=side;
    d->height=side;
    d->color=color;
    d->font=font;
    d->label=label;
    return d;
}

int draft_draw_corner_badge(void *p){
    draft_corner_badge_t *d=p;
    SDL_Renderer *r=sdlgui_get_renderer();
    if(!d||!r||!d->font||!d->label||!*d->label){
        return 0;
    }
    draft_update_layout(DRAFT_SUBLAYOUT(d));
    float x=d->x,y=d->y,side=SDL_min(d->width,d->height);
    if(side<=0){
        return 0;
    }
    uint32_t color=d->color;
    SDL_FColor fill={(color>>24)/255.f,((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f};
    SDL_Vertex vertices[]={
        {{x,y},fill,{0,0}},{{x+side,y},fill,{0,0}},{{x,y+side},fill,{0,0}}
    };
    if(!SDL_RenderGeometry(r,NULL,vertices,3,NULL,0)){
        return 0;
    }
    SDL_Surface *surface=TTF_RenderText_Blended(d->font,d->label,0,(SDL_Color){255,255,255,255});
    if(!surface){
        return 0;
    }
    SDL_Texture *texture=SDL_CreateTextureFromSurface(r,surface);
    SDL_DestroySurface(surface);
    if(!texture){
        return 0;
    }
    float scale=SDL_min(side*.42f/texture->w,side*.57f/texture->h);
    float w=texture->w*scale,h=texture->h*scale;
    SDL_FRect dest={x+side*.29f-w/2,y+side*.29f-h/2,w,h};
    int ok=SDL_RenderTexture(r,texture,NULL,&dest);
    SDL_DestroyTexture(texture);
    return ok;
}

static int draft_triangle_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_DRAW: draft_draw_triangle(p);return 0;
    case LAYOUT_EV_UPDATE: draft_update_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

const layout_type_t draft_default_type[]={DRAFT_DEFAULT,TYPE_END};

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

const layout_type_t draft_triangle_type[]={DRAFT_TRIANGLE,TYPE_END};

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

const layout_type_t draft_rrect_type[]={DRAFT_RRECT,TYPE_END};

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

const layout_type_t draft_rrect_part_type[]={DRAFT_RRECT_PART,TYPE_END};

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
void draft_text_init(draft_text_t *d,align_pos_t align_pos,align_size_t align_size,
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

const layout_type_t draft_text_type[]={DRAFT_TEXT,TYPE_END};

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
        SDL_FRect box={d->x,d->y,d->width,d->height};
        selection_text_draw(d,box);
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
const layout_type_t draft_texture_type[]={DRAFT_TEXTURE,TYPE_END};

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

/* 图片加载路径自己创建纹理，也由自己释放，创建成功后接管纹理。 */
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

    draft_texture_t *d=draft_create_texture(align_pos,align_size,tex,w,h);
    if(!d){
        SDL_DestroyTexture(tex);
        return NULL;
    }
    d->owns_texture=1;
    return d;
}

draft_texture_t *draft_texture_from_memory(align_pos_t align_pos,align_size_t align_size,const void *data,size_t size,float w,float h){
    if(data==NULL||size==0){
        return NULL;
    }
    SDL_IOStream *io=SDL_IOFromConstMem(data,size);
    if(io==NULL){
        return NULL;
    }
    SDL_Surface *surface=IMG_Load_IO(io,true);
    return draft_create_texture_from_surface(align_pos,align_size,surface,w,h);
}

draft_texture_t *draft_texture_from_file(align_pos_t align_pos,align_size_t align_size,const char *path,float w,float h){
    if(path==NULL){
        return NULL;
    }
    SDL_Surface *surface=IMG_Load(path);
    return draft_create_texture_from_surface(align_pos,align_size,surface,w,h);
}

draft_texture_t *draft_create_picture_from_memory(align_pos_t align_pos,align_size_t align_size,const char *file,size_t size,float w,float h){
    return draft_texture_from_memory(align_pos,align_size,file,size,w,h);
}

draft_texture_t *draft_create_picture(align_pos_t align_pos,align_size_t align_size,const char *path,float w,float h){
    return draft_texture_from_file(align_pos,align_size,path,w,h);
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

const layout_type_t draft_icon_text_type[]={DRAFT_ICON_TEXT,TYPE_END};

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

const layout_type_t bbox_default_type[]={BBOX_DEFAULT,TYPE_END};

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

const layout_type_t bbox_triangle_type[]={BBOX_TRIANGLE,BBOX_DEFAULT,TYPE_END};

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

const layout_type_t bbox_rrect_type[]={BBOX_RRECT,BBOX_DEFAULT,TYPE_END};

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

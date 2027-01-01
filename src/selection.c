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
#include <float.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "sdlgui.h"
#include "theme.h"
#include "input.h"
#include "widget.h"
#include "sdlgui_internal.h"
#include <string.h>

const char *layout_type_name_selection(layout_type_t type){
    return type==SELECTION_OVERLAY?"selection_overlay":NULL;
}

selection_action_t selection_mouse(selection_t *s,int inside){
    int down=sdlgui_get_mouse_left();
    int begin=down&&!s->last_left;
    s->last_left=down;
    float x=sdlgui_get_mouse_x(),y=sdlgui_get_mouse_y();
    int moved=SDL_fabsf(x-s->x)>=3||SDL_fabsf(y-s->y)>=3;
    if(begin){
        s->tracking=inside;
        s->dragged=0;
        if(!inside){
            s->click_time=0;
            return SELECTION_NONE;
        }
        uint64_t now=SDL_GetTicks();
        int twice=s->click_time&&!moved&&now-s->click_time<400;
        s->x=x;
        s->y=y;
        if(SDL_GetModState()&SDL_KMOD_SHIFT){
            s->click_time=0;
            return SELECTION_EXTEND;
        }
        s->click_time=twice?0:now;
        return twice?SELECTION_WORD:SELECTION_BEGIN;
    }
    if(!s->tracking){
        return SELECTION_NONE;
    }
    if(moved){
        s->dragged=1;
        s->click_time=0;
    }
    if(!down){
        s->tracking=0;
        if(!s->dragged&&inside){
            return SELECTION_CLICK;
        }
    }
    return s->dragged?SELECTION_EXTEND:SELECTION_NONE;
}

static int word_char(uint8_t c){
    return SDL_isalnum(c)||c=='_'||c>=0x80;
}

void selection_word(const char *text,size_t pos,size_t *start,size_t *end){
    size_t size=strlen(text);
    pos=size?SDL_min(pos,size-1):0;
    int word=word_char(text[pos]);
    *start=*end=pos;
    while(*start&&word_char(text[*start-1])==word){
        (*start)--;
    }
    while(*end<size&&word_char(text[*end])==word){
        (*end)++;
    }
}

int selection_copy(const char *text,size_t start,size_t end){
    if(start>=end||end>strlen(text)){
        return 0;
    }
    char *copy=SDL_strndup(text+start,end-start);
    int ok=copy&&SDL_SetClipboardText(copy);
    SDL_free(copy);
    return ok;
}

void selection_draw(const SDL_FRect *rect,uint32_t color){
    SDL_Renderer *r=sdlgui_get_renderer();
    SDL_BlendMode mode;
    SDL_GetRenderDrawBlendMode(r,&mode);
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r,color>>24,color>>16,color>>8,color);
    SDL_RenderFillRect(r,rect);
    SDL_SetRenderDrawBlendMode(r,mode);
}

/* 窄窗口选区把手：左右各一条竖线，命中后拖动对应端点，越过另一端时自动换边。 */
#define SELECTION_HANDLE_SIZE 18.0f
#define SELECTION_HANDLE_LINE_WIDTH 2.0f
typedef enum {
    SELECTION_HANDLE_NONE,
    SELECTION_HANDLE_LEFT,
    SELECTION_HANDLE_RIGHT
}selection_handle_t;
typedef struct {
    float x,top,bottom;
}selection_handle_point_t;
typedef enum {
    SELECTION_DRAG_NONE,
    SELECTION_DRAG_INPUT,
    SELECTION_DRAG_TEXT
}selection_drag_kind_t;

static int selection_handle_rect_hit(const selection_handle_point_t *handle,int right,float x,float y){
    float size=SELECTION_HANDLE_SIZE;
    float pad=size*0.4f;
    float line_half=SELECTION_HANDLE_LINE_WIDTH*0.5f+pad;
    if(y>=handle->top-pad*0.25f&&y<=handle->bottom+pad*0.25f&&
        SDL_fabsf(x-handle->x)<=line_half){
        return 1;
    }
    float left=right?handle->x-size*0.2f-pad:handle->x-size*0.45f-pad;
    float right_edge=right?handle->x+size*0.45f+pad:handle->x+size*0.2f+pad;
    return x>=left&&x<=right_edge&&y>=handle->bottom-size*0.15f&&
        y<=handle->bottom+size+pad;
}

static selection_handle_t selection_handles_hit(const selection_handle_point_t *left_handle,
    const selection_handle_point_t *right_handle,float x,float y){
    int left=selection_handle_rect_hit(left_handle,0,x,y);
    int right=selection_handle_rect_hit(right_handle,1,x,y);
    if(left&&right){
        /* 选区很短时两条竖线和把手会重叠，按指针更靠近哪条竖线来区分。 */
        return SDL_fabsf(x-left_handle->x)<=SDL_fabsf(x-right_handle->x)?
            SELECTION_HANDLE_LEFT:SELECTION_HANDLE_RIGHT;
    }
    if(left){
        return SELECTION_HANDLE_LEFT;
    }
    if(right){
        return SELECTION_HANDLE_RIGHT;
    }
    return SELECTION_HANDLE_NONE;
}

static void selection_handle_line_draw(const selection_handle_point_t *handle,uint32_t color){
    if(handle->bottom<=handle->top){
        return;
    }
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    SDL_FRect line={
        .x=SDL_roundf((handle->x-SELECTION_HANDLE_LINE_WIDTH*0.5f)*scale)/scale,
        .y=SDL_roundf(handle->top*scale)/scale,
        .w=SELECTION_HANDLE_LINE_WIDTH,
        .h=SDL_roundf((handle->bottom-handle->top)*scale)/scale
    };
    selection_draw(&line,color);
}

static void selection_handle_draw(float tip_x,float tip_y,int right,uint32_t color){
    SDL_Texture *texture=theme_obtain_icon(right?"handle_right":"handle_left",SELECTION_HANDLE_SIZE);
    if(texture==NULL){
        return;
    }
    SDL_SetTextureColorMod(texture,
        (uint8_t)((color>>24)&0xFF),
        (uint8_t)((color>>16)&0xFF),
        (uint8_t)((color>>8)&0xFF));
    SDL_SetTextureAlphaMod(texture,(uint8_t)(color&0xFF));
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    SDL_FRect dst={
        .x=SDL_roundf((tip_x-SELECTION_HANDLE_SIZE*0.5f)*scale)/scale,
        .y=SDL_roundf(tip_y*scale)/scale,
        .w=SELECTION_HANDLE_SIZE,
        .h=SELECTION_HANDLE_SIZE
    };
    SDL_RenderTexture(sdlgui_get_renderer(),texture,NULL,&dst);
}

static void selection_handles_draw(const selection_handle_point_t *left_handle,
    const selection_handle_point_t *right_handle,uint32_t color){
    selection_handle_line_draw(left_handle,color);
    selection_handle_line_draw(right_handle,color);
    selection_handle_draw(left_handle->x,left_handle->bottom,0,color);
    selection_handle_draw(right_handle->x,right_handle->bottom,1,color);
}

typedef struct {
    size_t start,end;
}link_t;

typedef struct draft_selection {
    selection_t mouse;
    TTF_Text *metrics;
    selection_span_t *spans;
    char *source;
    size_t anchor,cursor;
    link_t *links;
    int count,pressed,wrap,single;
    int direct_press;
    int tap_open;
    draft_text_t *text;
    SDL_FRect box;
    uint64_t drawn_frame;
}draft_selection_t;

const layout_type_t selection_overlay_type[]={SELECTION_OVERLAY,LAYOUT_DEFAULT,TYPE_END};

static void selection_overlay_ensure(void);


void selection_mouse_frame_begin(void){
    int right=sdlgui_get_mouse_right()!=0;
    sdlgui_current->state->right_click=right&&!sdlgui_current->state->right_previous;
    sdlgui_current->state->right_previous=right;
    sdlgui_current->state->right_consumed=0;
    selection_overlay_ensure();
    if(sdlgui_current->state->selection_overlay!=NULL){
        layout_align((sublayout_t *)sdlgui_current->state->selection_overlay);
    }
}

int selection_right_click_pending(void){
    return sdlgui_current->state->right_click&&!sdlgui_current->state->right_consumed;
}

void selection_right_click_consume(void){
    sdlgui_current->state->right_consumed=1;
}

static void selection_menu_cut(int status,void *data){
    (void)data;
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    if(sdlgui_current->state->context_input!=NULL){
        layout_input_focus(sdlgui_current->state->context_input);
        layout_input_set_selection(sdlgui_current->state->context_input,sdlgui_current->state->context_start,sdlgui_current->state->context_end);
        layout_input_cut_selection(sdlgui_current->state->context_input);
    }
}

static void selection_menu_copy(int status,void *data){
    (void)data;
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    if(sdlgui_current->state->context_input!=NULL){
        layout_input_focus(sdlgui_current->state->context_input);
        layout_input_set_selection(sdlgui_current->state->context_input,sdlgui_current->state->context_start,sdlgui_current->state->context_end);
        layout_input_copy_selection(sdlgui_current->state->context_input);
    }else if(sdlgui_current->state->context_text!=NULL){
        selection_copy(sdlgui_current->state->context_text->context,sdlgui_current->state->context_start,sdlgui_current->state->context_end);
    }
}

static void selection_menu_paste(int status,void *data){
    (void)data;
    if(status!=BUTTON_STATUS_TRIGGER||sdlgui_current->state->context_input==NULL){
        return;
    }
    char *clipboard=SDL_GetClipboardText();
    if(clipboard==NULL){
        return;
    }
    layout_input_focus(sdlgui_current->state->context_input);
    layout_input_set_selection(sdlgui_current->state->context_input,sdlgui_current->state->context_start,sdlgui_current->state->context_end);
    layout_input_paste(sdlgui_current->state->context_input,clipboard);
    SDL_free(clipboard);
}

static int selection_menu_ensure(selection_menu_t kind){
    widget_menu_t *menu=sdlgui_current->state->selection_menus[kind];
    if(menu==NULL){
        menu=widget_menu_create();
        if(menu==NULL){
            return 0;
        }
        /* 只创建当前目标可执行的操作，避免隐藏项仍占用菜单宽度或响应点击。 */
        if((kind==SELECTION_MENU_INPUT&&!widget_menu_add_item(menu,"\\cut cut",selection_menu_cut,NULL))||
            (kind!=SELECTION_MENU_PASTE&&!widget_menu_add_item(menu,"\\copy copy",selection_menu_copy,NULL))||
            (kind!=SELECTION_MENU_TEXT&&!widget_menu_add_item(menu,"\\paste paste",selection_menu_paste,NULL))){
            widget_menu_destroy(menu);
            return 0;
        }
        menu->l.name="selection-menu";
        sdlgui_current->state->selection_menus[kind]=menu;
    }
    if(sdlgui_current->state->context_menu!=menu){
        widget_menu_disable(sdlgui_current->state->context_menu);
        sdlgui_current->state->context_menu=menu;
    }
    return 1;
}

void selection_menu_open_text(draft_text_t *text,float x,float y){
    if(text==NULL){
        return;
    }
    size_t start=0,end=0;
    if(!draft_text_selection_range(text,&start,&end)||!selection_menu_ensure(SELECTION_MENU_TEXT)){
        return;
    }
    sdlgui_current->state->context_text=text;
    sdlgui_current->state->context_input=NULL;
    sdlgui_current->state->context_start=start;
    sdlgui_current->state->context_end=end;
    widget_menu_enable_at(sdlgui_current->state->context_menu,x,y);
}

void selection_menu_open_input(layout_input_t *input,float x,float y){
    if(input==NULL){
        return;
    }
    size_t start=0,end=0;
    int selected=layout_input_selection_range(input,&start,&end);
    if(!selected){
        start=end=layout_input_cursor(input);
    }
    if(!selection_menu_ensure(selected?SELECTION_MENU_INPUT:SELECTION_MENU_PASTE)){
        return;
    }
    sdlgui_current->state->context_input=input;
    sdlgui_current->state->context_text=NULL;
    sdlgui_current->state->context_start=start;
    sdlgui_current->state->context_end=end;
    widget_menu_enable_at(sdlgui_current->state->context_menu,x,y);
}

int selection_menu_contains_point(float x,float y){
    if(sdlgui_current->state->context_menu==NULL||!sdlgui_current->state->context_menu->enabled){
        return 0;
    }
    return x>=sdlgui_current->state->context_menu->l.x&&x<=sdlgui_current->state->context_menu->l.x+sdlgui_current->state->context_menu->l.width&&
        y>=sdlgui_current->state->context_menu->l.y&&y<=sdlgui_current->state->context_menu->l.y+sdlgui_current->state->context_menu->l.height;
}

void selection_context_target_removed(const void *target){
    if(target==NULL){
        return;
    }
    if(target==(const void *)sdlgui_current->state->context_text){
        sdlgui_current->state->context_text=NULL;
    }
    if(target==(const void *)sdlgui_current->state->context_input){
        sdlgui_current->state->context_input=NULL;
    }
    if(sdlgui_current->state->context_text==NULL&&sdlgui_current->state->context_input==NULL&&sdlgui_current->state->context_menu!=NULL){
        widget_menu_disable(sdlgui_current->state->context_menu);
    }
}

void selection_frame_begin(void){
    sdlgui_current->state->draw_frame++;
    sdlgui_current->state->visible=0;
    sdlgui_current->state->hover=NULL;
    selection_overlay_ensure();
    if(sdlgui_current->state->selection_overlay!=NULL){
        layout_align((sublayout_t *)sdlgui_current->state->selection_overlay);
    }
    if(!sdlgui_current->state->previous_down&&sdlgui_get_mouse_left()&&
        layout_window_mode()!=LAYOUT_WINDOW_NARROW){
        sdlgui_current->state->focus=NULL;
    }
}

void selection_frame_end(void){
    sdlgui_current->state->previous_down=sdlgui_get_mouse_left();
    if(!sdlgui_current->state->visible){
        sdlgui_current->state->focus=NULL;
    }
    SDL_Cursor *current=SDL_GetCursor();
    if(sdlgui_current->state->hover&&current!=sdlgui_current->state->hover){
        sdlgui_window_cursor(sdlgui_current->state->hover);
    }else if(!sdlgui_current->state->hover&&current&&(current==sdlgui_current->state->hand||current==sdlgui_current->state->ibeam)){
        sdlgui_window_cursor(SDL_GetDefaultCursor());
    }
}

void selection_cursor_suppress(void){
    sdlgui_current->state->hover=NULL;
    input_cursor_suppress();
    sdlgui_window_cursor(SDL_GetDefaultCursor());
}

void selection_quit(void){
    sdlgui_current->state->context_menu=NULL;
    for(int i=0;i<SELECTION_MENU_COUNT;i++){
        widget_menu_destroy(sdlgui_current->state->selection_menus[i]);
        sdlgui_current->state->selection_menus[i]=NULL;
    }
    sdlgui_current->state->context_text=NULL;
    sdlgui_current->state->context_input=NULL;
    sdlgui_current->state->context_start=sdlgui_current->state->context_end=0;
    sdlgui_current->state->right_previous=sdlgui_current->state->right_click=sdlgui_current->state->right_consumed=0;
    sdlgui_current->state->hover=NULL;
    selection_frame_end();
    SDL_DestroyCursor(sdlgui_current->state->hand);
    SDL_DestroyCursor(sdlgui_current->state->ibeam);
    sdlgui_current->state->hand=sdlgui_current->state->ibeam=NULL;
    sdlgui_current->state->focus=NULL;
    sdlgui_current->state->previous_down=0;
    sdlgui_current->state->selection_handle_drag=0;
    sdlgui_current->state->mouse_captured=0;
    sdlgui_current->state->selection_overlay=NULL;
}

void selection_text_clear(draft_text_t *d){
    draft_selection_t *s=d->selection;
    selection_context_target_removed(d);
    if(!s){
        return;
    }
    if(sdlgui_current->state->focus==s){
        sdlgui_current->state->focus=NULL;
    }
    if(s->metrics){
        TTF_DestroyText(s->metrics);
    }
    SDL_free(s->source);
    SDL_free(s->links);
    SDL_free(s);
    d->selection=NULL;
}

int draft_text_selection_range(const draft_text_t *d,size_t *start,size_t *end){
    if(!sdlgui_current->state->focus||!d||!d->selectable||sdlgui_current->state->focus!=d->selection||sdlgui_current->state->focus->anchor==sdlgui_current->state->focus->cursor){
        return 0;
    }
    if(start){
        *start=SDL_min(sdlgui_current->state->focus->anchor,sdlgui_current->state->focus->cursor);
    }
    if(end){
        *end=SDL_max(sdlgui_current->state->focus->anchor,sdlgui_current->state->focus->cursor);
    }
    return 1;
}

int selection_key_event(const SDL_Event *event){
    if(!sdlgui_current->state->focus||event->type!=SDL_EVENT_KEY_DOWN){
        return 0;
    }
    if(event->key.key==SDLK_ESCAPE){
        sdlgui_current->state->focus=NULL;
        return 1;
    }
    if(!(event->key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI))){
        return 0;
    }
    if(event->key.key==SDLK_A){
        sdlgui_current->state->focus->anchor=0;
        sdlgui_current->state->focus->cursor=strlen(sdlgui_current->state->focus->source);
        return 1;
    }
    if(event->key.key==SDLK_C){
        return selection_copy(sdlgui_current->state->focus->source,SDL_min(sdlgui_current->state->focus->anchor,sdlgui_current->state->focus->cursor),
            SDL_max(sdlgui_current->state->focus->anchor,sdlgui_current->state->focus->cursor));
    }
    return 0;
}

/* 仅识别明确的网页和本地文件 URI，避免将任意协议交给系统。 */
static void find_links(draft_selection_t *s){
    const char *text=s->source;
    for(size_t i=0;text[i];i++){
        int file=!SDL_strncasecmp(text+i,"file:///",8);
        int prefix=file||!SDL_strncasecmp(text+i,"https://",8)?8:
            !SDL_strncasecmp(text+i,"http://",7)?7:0;
        if(!prefix||(i&&SDL_isalnum((uint8_t)text[i-1]))){
            continue;
        }
        size_t j=i+prefix;
        if(!file&&strchr("/?#",text[j])){
            continue;
        }
        int depth=0;
        while((uint8_t)text[j]>32&&!strchr("<>\"`\\",text[j])){
            if((uint8_t)text[j]>=128){
                const char *p=text+j;
                SDL_StepUTF8(&p,NULL);
                char buf[5]={0};
                SDL_memcpy(buf,text+j,p-(text+j));
                if(strstr("，。；！？、（）【】《》“”　",buf)){
                    break;
                }
                j=p-text;
                continue;
            }
            if(text[j]=='('){
                depth++;
            }else if(text[j]==')'&&depth--==0){
                break;
            }
            j++;
        }
        while(j>i+prefix&&strchr(".,;:!?']}",text[j-1])){
            j--;
        }
        if(j==i+prefix&&!file){
            continue;
        }
        link_t *links=SDL_realloc(s->links,(s->count+1)*sizeof(*links));
        if(!links){
            return;
        }
        s->links=links;
        s->links[s->count++]=(link_t){.start=i,.end=j};
        i=j-1;
    }
}

static draft_selection_t *prepare_text(draft_text_t *d,float scale){
    int single=!d->can_enter||d->center_ink;
    int wrap=d->width_limit>0&&!d->center_ink?(int)(d->width_limit*scale+0.5f):0;
    draft_selection_t *s=d->selection;
    if(s&&s->single==single&&s->wrap==wrap&&!strcmp(s->source,d->context)&&
        TTF_GetTextFont(s->metrics)==d->font){
        return s;
    }
    selection_text_clear(d);
    d->selection=s=SDL_calloc(1,sizeof(*s));
    if(!s){
        return NULL;
    }
    s->single=single;
    s->wrap=wrap;
    s->mouse.last_left=sdlgui_current->state->previous_down;
    s->pressed=-1;
    s->text=d;
    s->source=SDL_strdup(d->context);
    if(s->source){
        if(single){
            for(char *p=s->source;*p;p++){
                if(*p=='\n'||*p=='\r'){
                    *p=' ';
                }
            }
        }
        s->metrics=TTF_CreateText(NULL,d->font,s->source,0);
        if(single){
            memcpy(s->source,d->context,strlen(d->context)+1);
        }
    }
    if(!s->metrics||!TTF_SetTextWrapWidth(s->metrics,wrap)){
        selection_text_clear(d);
        return NULL;
    }
    find_links(s);
    return s;
}

/* 排版、鼠标命中与选区共用一个 TTF_Text，换行不会改变原文的字节偏移。 */
int selection_view_measure(draft_text_t *d){
    float scale=sdlgui_get_scale();
    int wrap=SDL_max(1,(int)SDL_roundf(d->width_limit*scale));
    draft_selection_t *s=d->selection;
    if(!s){
        s=prepare_text(d,scale);
        if(!s){
            return 0;
        }
    }
    if(s->wrap!=wrap){
        if(!TTF_SetTextWrapWidth(s->metrics,wrap)){
            return 0;
        }
        s->wrap=wrap;
    }
    int height=0;
    if(!TTF_GetTextSize(s->metrics,NULL,&height)){
        return 0;
    }
    d->height=(float)height/scale;
    return 1;
}

/* 沿用选区的实际换行位置，逐行复制字形覆盖度，避免细笔画在混合时丢失。 */
static int selection_render_lines(draft_text_t *d,int top,SDL_Surface *surface){
    draft_selection_t *s=d->selection;
    TTF_SubString line;
    if(!TTF_GetTextSubStringForPoint(s->metrics,0,top,&line)){
        return 0;
    }
    SDL_Color white={255,255,255,255};
    for(int i=SDL_max(0,line.line_index-1);i<s->metrics->num_lines;i++){
        if(!TTF_GetTextSubStringForLine(s->metrics,i,&line)){
            return 0;
        }
        if(line.rect.y>=top+surface->h){
            break;
        }
        const char *text=s->source+line.offset;
        int n=line.length;
        while(n>0&&(text[n-1]=='\n'||text[n-1]=='\r')){
            n--;
        }
        if(!n){
            continue;
        }
        SDL_Surface *row=TTF_RenderText_Blended(d->font,text,n,white);
        if(!row){
            return 0;
        }
        SDL_Rect dst={.x=line.rect.x,.y=line.rect.y-top};
        draft_text_sharpen(row);
        SDL_SetSurfaceBlendMode(row,SDL_BLENDMODE_NONE);
        int ok=SDL_BlitSurface(row,NULL,surface,&dst);
        SDL_DestroySurface(row);
        if(!ok){
            return 0;
        }
    }
    return 1;
}

/* 只缓存当前视口，避免长文生成超出渲染器尺寸上限的整页纹理。 */
void selection_view_draw(draft_text_t *d,float offset){
    float scale=sdlgui_get_scale();
    int top=(int)SDL_roundf(offset*scale);
    int w=(int)SDL_roundf(d->width_limit*scale);
    int h=(int)SDL_roundf(d->height_limit*scale);
    if(!d->selection||w<=0||h<=0){
        return;
    }
    if(!d->cache||d->cache_top!=top||d->cache_width!=w||d->cache_height!=h){
        SDL_Surface *surface=SDL_CreateSurface(w,h,SDL_PIXELFORMAT_RGBA32);
        if(!surface){
            return;
        }
        /* 白色字形覆盖度保存在 alpha 通道，绘制时再应用主题文字色。 */
        SDL_FillSurfaceRect(surface,NULL,SDL_MapSurfaceRGBA(surface,255,255,255,0));
        SDL_Texture *texture=NULL;
        if(selection_render_lines(d,top,surface)){
            texture=SDL_CreateTextureFromSurface(sdlgui_current->renderer,surface);
        }
        SDL_DestroySurface(surface);
        if(!texture){
            return;
        }
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
        if(d->cache){
            SDL_DestroyTexture(d->cache);
        }
        d->cache=texture;
        d->cache_top=top;
        d->cache_width=w;
        d->cache_height=h;
    }
    SDL_FRect dst={.x=d->x,.y=d->y,.w=w/scale,.h=h/scale};
    SDL_FRect visible=dst;
    visible.h=SDL_min(visible.h,d->height-offset);
    selection_text_draw(d,visible);
    SDL_SetTextureColorMod(d->cache,d->color>>24,d->color>>16,d->color>>8);
    SDL_SetTextureAlphaMod(d->cache,d->color);
    SDL_RenderTexture(sdlgui_current->renderer,d->cache,NULL,&dst);
}

/* 对跨字体和字号的选区，先定位片段，再使用该片段自己的字形度量。 */
static int span_point(draft_selection_t *s,int x,int y,TTF_SubString *glyph){
    if(!s->spans){
        return TTF_GetTextSubStringForPoint(s->metrics,x,y,glyph);
    }
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    selection_span_t *best=NULL;
    float best_y=FLT_MAX,best_x=FLT_MAX;
    for(selection_span_t *part=s->spans;part;part=part->next){
        SDL_FRect r={
            .x=part->rect.x*scale,
            .y=part->rect.y*scale,
            .w=part->rect.w*scale,
            .h=part->rect.h*scale
        };
        /* 拖到短行末尾的空白时，优先选本行，避免跳回上一长行。 */
        float dx=SDL_fabsf(x-SDL_clamp(x,r.x,r.x+r.w-1));
        float dy=SDL_fabsf(y-SDL_clamp(y,r.y,r.y+r.h-1));
        if(dy<best_y||(dy==best_y&&dx<best_x)){
            best=part;
            best_y=dy;
            best_x=dx;
        }
        if(!dx&&!dy){
            break;
        }
    }
    if(!best||!TTF_GetTextSubStringForPoint(best->metrics,(int)(x-best->rect.x*scale),0,glyph)){
        return 0;
    }
    glyph->rect.x+=(int)(best->rect.x*scale);
    glyph->offset+=(int)best->start;
    return 1;
}

static float span_x(selection_span_t *part,size_t pos){
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    int rtl=TTF_GetTextDirection(part->metrics)==TTF_DIRECTION_RTL;
    if(pos<=part->start){
        return part->rect.x+(rtl?part->rect.w:0);
    }
    if(pos>=part->end){
        return part->rect.x+(rtl?0:part->rect.w);
    }
    TTF_SubString glyph;
    if(TTF_GetTextSubString(part->metrics,(int)(pos-part->start),&glyph)){
        return part->rect.x+glyph.rect.x/scale+(rtl?glyph.rect.w/scale:0);
    }
    return part->rect.x;
}

static int span_range(draft_text_t *d,SDL_FRect box,size_t start,size_t end,int draw,float x,float y){
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    SDL_FPoint point={x,y};
    for(selection_span_t *part=d->selection->spans;part;part=part->next){
        if(part->end<=start||part->start>=end){
            continue;
        }
        float a=span_x(part,start),b=span_x(part,end);
        SDL_FRect r={
            .x=box.x+SDL_min(a,b),
            .y=box.y+part->rect.y-d->cache_top/scale,
            .w=SDL_fabsf(b-a),
            .h=part->rect.h
        };
        SDL_FRect visible;
        if(SDL_GetRectIntersectionFloat(&box,&r,&visible)){
            if(draw){
                selection_draw(&visible,0x378fee88u);
            }else if(SDL_PointInRectFloat(&point,&visible)){
                return 1;
            }
        }
    }
    return 0;
}

/* SDL_ttf 返回物理像素下每行的矩形，裁掉超出文本可见高度的部分。 */
static int draw_range(draft_text_t *d,SDL_FRect box,size_t start,size_t end,int link){
    if(d->selection->spans){
        return span_range(d,box,start,end,1,0,0);
    }
    int hovered=0;
    SDL_FPoint mouse={sdlgui_get_mouse_x(),sdlgui_get_mouse_y()};
    int n=0;
    TTF_SubString **lines=TTF_GetTextSubStringsForRange(d->selection->metrics,start,end-start,&n);
    float scale=sdlgui_get_scale();
    for(int i=0;i<n;i++){
        SDL_Rect r=lines[i]->rect;
        SDL_FRect row={box.x+r.x/scale,box.y+(r.y-d->cache_top)/scale,r.w/scale,r.h/scale};
        SDL_FRect rect;
        if(SDL_GetRectIntersectionFloat(&box,&row,&rect)){
            if(link){
                /* 用整行链接区域命中，避免字形间隙切回文本光标。 */
                if(SDL_PointInRectFloat(&mouse,&rect)){
                    hovered=1;
                }
                if(!d->url_highlight){
                    continue;
                }
                rect.y+=rect.h-1;
                rect.h=1;
                selection_draw(&rect,0x378feeffu);
            }else{
                selection_draw(&rect,0x378fee88u);
            }
        }
    }
    SDL_free(lines);
    return hovered;
}

static int selection_range_contains(draft_text_t *d,SDL_FRect box,
    size_t start,size_t end,float x,float y){
    if(d->selection->spans){
        return span_range(d,box,start,end,0,x,y);
    }
    int n=0;
    TTF_SubString **lines=TTF_GetTextSubStringsForRange(d->selection->metrics,start,end-start,&n);
    float scale=sdlgui_get_scale();
    SDL_FPoint point={x,y};
    int hit=0;
    for(int i=0;i<n;i++){
        SDL_Rect r=lines[i]->rect;
        SDL_FRect row={
            .x=box.x+r.x/scale,
            .y=box.y+(r.y-d->cache_top)/scale,
            .w=r.w/scale,
            .h=r.h/scale
        };
        SDL_FRect rect;
        if(SDL_GetRectIntersectionFloat(&box,&row,&rect)&&
            SDL_PointInRectFloat(&point,&rect)){
            hit=1;
            break;
        }
    }
    SDL_free(lines);
    return hit;
}

static void open_link(draft_selection_t *s,int index){
    link_t link=s->links[index];
    char *url=SDL_strndup(s->source+link.start,link.end-link.start);
    if(url){
        if(!SDL_OpenURL(url)){
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,"%s",SDL_GetError());
        }
        SDL_free(url);
    }
}

/* 以 TTF 的行起点为基准测量前缀宽度，得到选区端点在文本中的精确位置。 */
static int selection_text_caret(draft_text_t *d,SDL_FRect box,size_t offset,selection_handle_point_t *point){
    draft_selection_t *s=d->selection;
    if(s&&s->spans){
        float scale=sdlgui_get_scale();
        if(scale<=0.0f){
            scale=1.0f;
        }
        selection_span_t *part=s->spans;
        while(part->next&&part->end<offset){
            part=part->next;
        }
        point->x=box.x+span_x(part,offset);
        point->top=box.y+part->rect.y-d->cache_top/scale;
        point->bottom=point->top+part->rect.h;
        return 1;
    }
    if(s==NULL||s->metrics==NULL){
        return 0;
    }
    TTF_SubString at;
    if(!TTF_GetTextSubString(s->metrics,(int)offset,&at)){
        return 0;
    }
    TTF_SubString line;
    if(!TTF_GetTextSubStringForLine(s->metrics,at.line_index,&line)){
        return 0;
    }
    int caret_x=line.rect.x;
    if(offset>(size_t)line.offset){
        int count=0;
        TTF_SubString **parts=TTF_GetTextSubStringsForRange(
            s->metrics,line.offset,(int)offset-line.offset,&count);
        if(parts!=NULL){
            if(count>0){
                caret_x=parts[count-1]->rect.x+parts[count-1]->rect.w;
            }
            SDL_free(parts);
        }
    }
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    point->x=box.x+(float)caret_x/scale;
    point->top=box.y+(float)(line.rect.y-d->cache_top)/scale;
    point->bottom=box.y+(float)(line.rect.y+line.rect.h-d->cache_top)/scale;
    return 1;
}

static int selection_text_handle_geometry(draft_text_t *d,SDL_FRect box,
    selection_handle_point_t *left,selection_handle_point_t *right){
    if(d==NULL||d->selection==NULL){
        return 0;
    }
    size_t start=0,end=0;
    if(!draft_text_selection_range(d,&start,&end)){
        return 0;
    }
    return selection_text_caret(d,box,start,left)&&
        selection_text_caret(d,box,end,right);
}

static int selection_text_point_offset(draft_text_t *d,SDL_FRect box,float x,float y,size_t *offset){
    draft_selection_t *s=d->selection;
    float scale=sdlgui_get_scale();
    if(scale<=0.0f){
        scale=1.0f;
    }
    int px=(int)((x-box.x)*scale);
    int py=(int)((y-box.y)*scale+d->cache_top);
    TTF_SubString glyph;
    if(!span_point(s,px,py,&glyph)){
        return 0;
    }
    size_t pos=SDL_max(0,glyph.offset);
    if((px>=glyph.rect.x+glyph.rect.w/2)!=(s->spans&&(glyph.flags&TTF_SUBSTRING_DIRECTION_MASK)==TTF_DIRECTION_RTL)){
        pos+=glyph.length;
    }
    *offset=SDL_min(pos,strlen(s->source));
    return 1;
}

static int input_widget_selection_geometry(widget_input_t *widget,
    selection_handle_point_t *left,selection_handle_point_t *right,uint32_t *color){
    if(widget==NULL||widget->input==NULL||layout_window_mode()!=LAYOUT_WINDOW_NARROW||
        !layout_input_is_focused(widget->input)){
        return 0;
    }
    layout_input_t *input=widget->input;
    size_t start=0,end=0;
    if(!layout_input_selection_range(input,&start,&end)){
        return 0;
    }
    float edge_left=input->l.x;
    float edge_right=input->l.x+input->l.width;
    float x1=layout_input_offset_x(input,start);
    float x2=layout_input_offset_x(input,end);
    if(x1<edge_left){
        x1=edge_left;
    }else if(x1>edge_right){
        x1=edge_right;
    }
    if(x2<edge_left){
        x2=edge_left;
    }else if(x2>edge_right){
        x2=edge_right;
    }
    float height=widget->line_height+widget->caret_inset;
    if(height<2.0f){
        height=2.0f;
    }
    if(height>input->l.height){
        height=input->l.height;
    }
    float top=input->l.y+(input->l.height-height)/2.0f;
    left->x=x1;
    left->top=top;
    left->bottom=top+height;
    right->x=x2;
    right->top=top;
    right->bottom=top+height;
    if(color!=NULL){
        *color=(widget->selection_color&0xFFFFFF00u)|0xFFu;
    }
    return 1;
}

/* 当前窗口只有一个选区端点来源：聚焦输入框优先，其次普通文本。 */
static int selection_current_geometry(selection_handle_point_t *left,
    selection_handle_point_t *right,uint32_t *color,selection_drag_kind_t *kind){
    if(layout_window_mode()!=LAYOUT_WINDOW_NARROW){
        return 0;
    }
    layout_input_t *input=sdlgui_current->state->focused_input;
    if(input!=NULL&&input->l.parent!=NULL&&layout_is((layout_t *)input->l.parent,WIDGET_INPUT)){
        widget_input_t *widget=(widget_input_t *)input->l.parent;
        if(widget->input==input&&widget->drawn_frame!=0&&
            widget->drawn_frame==sdlgui_current->state->draw_frame&&
            input_widget_selection_geometry(widget,left,right,color)){
            if(kind!=NULL){
                *kind=SELECTION_DRAG_INPUT;
            }
            return 1;
        }
    }
    struct draft_selection *s=sdlgui_current->state->focus;
    if(s!=NULL&&s->text!=NULL&&s->drawn_frame!=0&&
        s->drawn_frame==sdlgui_current->state->draw_frame&&s->anchor!=s->cursor&&s->text->selectable&&
        s->text->selection==s&&selection_text_handle_geometry(s->text,s->box,left,right)){
        if(color!=NULL){
            *color=0x378feeffu;
        }
        if(kind!=NULL){
            *kind=SELECTION_DRAG_TEXT;
        }
        return 1;
    }
    return 0;
}

typedef struct {
    layout_t l;
    selection_drag_kind_t dragging;
    int last_left;
    float dx,dy;
    layout_input_t *input;
    struct draft_selection *draft;
}selection_overlay_t;

static void selection_overlay_end_drag(selection_overlay_t *overlay){
    overlay->dragging=SELECTION_DRAG_NONE;
    overlay->dx=overlay->dy=0.0f;
    overlay->input=NULL;
    overlay->draft=NULL;
    sdlgui_current->state->selection_handle_drag=0;
}

static void selection_overlay_mouse(selection_overlay_t *overlay){
    float mouse_x=sdlgui_get_mouse_x();
    float mouse_y=sdlgui_get_mouse_y();
    int down=sdlgui_get_mouse_left()!=0;
    int left_press=down&&!overlay->last_left;
    if(overlay->dragging==SELECTION_DRAG_INPUT){
        if(down){
            sdlgui_current->state->mouse_captured=1;
            if(layout_window_mode()==LAYOUT_WINDOW_NARROW&&overlay->input!=NULL&&
                sdlgui_current->state->focused_input==overlay->input){
                layout_input_extend_selection_at(overlay->input,mouse_x-overlay->dx);
            }
        }else{
            selection_overlay_end_drag(overlay);
            sdlgui_current->state->mouse_captured=1;
        }
        overlay->last_left=down?1:0;
        return;
    }
    if(overlay->dragging==SELECTION_DRAG_TEXT){
        struct draft_selection *s=overlay->draft;
        if(down){
            sdlgui_current->state->mouse_captured=1;
            if(layout_window_mode()==LAYOUT_WINDOW_NARROW&&s!=NULL&&
                sdlgui_current->state->focus==s&&s->text!=NULL&&s->text->selection==s){
                size_t pos=0;
                if(selection_text_point_offset(s->text,s->box,
                    mouse_x-overlay->dx,mouse_y-overlay->dy,&pos)){
                    s->cursor=pos;
                }
            }
        }else{
            selection_overlay_end_drag(overlay);
            sdlgui_current->state->mouse_captured=1;
        }
        overlay->last_left=down?1:0;
        return;
    }
    if(!left_press){
        overlay->last_left=down?1:0;
        return;
    }
    selection_handle_point_t left,right;
    selection_handle_t side=SELECTION_HANDLE_NONE;
    selection_drag_kind_t kind=SELECTION_DRAG_NONE;
    if(!selection_menu_contains_point(mouse_x,mouse_y)&&
        selection_current_geometry(&left,&right,NULL,&kind)){
        side=selection_handles_hit(&left,&right,mouse_x,mouse_y);
    }
    if(side!=SELECTION_HANDLE_NONE){
        if(kind==SELECTION_DRAG_INPUT){
            layout_input_t *input=sdlgui_current->state->focused_input;
            widget_input_t *widget=(widget_input_t *)input->l.parent;
            size_t start=0,end=0;
            if(layout_input_selection_range(input,&start,&end)){
                if(side==SELECTION_HANDLE_LEFT){
                    layout_input_set_selection(input,end,start);
                }else{
                    layout_input_set_selection(input,start,end);
                }
                if(input_widget_selection_geometry(widget,&left,&right,NULL)){
                    overlay->dx=mouse_x-(side==SELECTION_HANDLE_LEFT?left.x:right.x);
                    overlay->dy=0.0f;
                    overlay->input=input;
                    overlay->dragging=SELECTION_DRAG_INPUT;
                    sdlgui_current->state->mouse_captured=1;
                    sdlgui_current->state->selection_handle_drag=1;
                    layout_scroll_end();
                }
            }
        }else if(kind==SELECTION_DRAG_TEXT){
            struct draft_selection *s=sdlgui_current->state->focus;
            size_t start=0,end=0;
            if(s!=NULL&&s->text!=NULL&&draft_text_selection_range(s->text,&start,&end)){
                if(side==SELECTION_HANDLE_LEFT){
                    s->anchor=end;
                    s->cursor=start;
                    overlay->dx=mouse_x-left.x;
                    overlay->dy=mouse_y-left.bottom;
                }else{
                    s->anchor=start;
                    s->cursor=end;
                    overlay->dx=mouse_x-right.x;
                    overlay->dy=mouse_y-right.bottom;
                }
                overlay->draft=s;
                overlay->dragging=SELECTION_DRAG_TEXT;
                sdlgui_current->state->mouse_captured=1;
                sdlgui_current->state->selection_handle_drag=1;
                layout_scroll_end();
            }
        }
    }
    overlay->last_left=down?1:0;
}

static void selection_overlay_draw(selection_overlay_t *overlay){
    (void)overlay;
    selection_handle_point_t left,right;
    uint32_t color=0;
    if(selection_current_geometry(&left,&right,&color,NULL)){
        selection_handles_draw(&left,&right,color);
    }
}

static int selection_overlay_event(void *p,layout_event_t ev,...){
    selection_overlay_t *overlay=p;
    switch(ev){
    case LAYOUT_EV_UPDATE:
        layout_update(p);
        return 0;
    case LAYOUT_EV_DRAW:
        selection_overlay_draw(overlay);
        return 0;
    case LAYOUT_EV_MOUSE_UPDATE:
        selection_overlay_mouse(overlay);
        return 0;
    case LAYOUT_EV_CLEAR:
        if(overlay->dragging!=SELECTION_DRAG_NONE){
            sdlgui_current->state->selection_handle_drag=0;
        }
        if(sdlgui_current->state->selection_overlay==&overlay->l){
            sdlgui_current->state->selection_overlay=NULL;
        }
        return 0;
    default:
        return LAYOUT_EVENT_UNHANDLED;
    }
}

static void selection_overlay_ensure(void){
    if(sdlgui_current->state->selection_overlay!=NULL){
        return;
    }
    layout_t *root=&sdlgui_current->l;
    selection_overlay_t *overlay=layout_create_typed(selection_overlay_type,sizeof(*overlay),root,
        root->width>0.0f?root->width:1.0f,root->height>0.0f?root->height:1.0f,
        selection_overlay_event,ALIGN_POS_FREE,ALIGN_SIZE_FILL);
    if(overlay==NULL){
        return;
    }
    overlay->l.name="selection-overlay";
    overlay->l.draw_last=1;
    overlay->last_left=sdlgui_get_mouse_left()!=0?1:0;
    layout_align((sublayout_t *)&overlay->l);
    sdlgui_current->state->selection_overlay=&overlay->l;
}

int selection_handle_at(float x,float y){
    if(selection_menu_contains_point(x,y)){
        return 0;
    }
    selection_handle_point_t left,right;
    if(!selection_current_geometry(&left,&right,NULL,NULL)){
        return 0;
    }
    return selection_handles_hit(&left,&right,x,y)!=SELECTION_HANDLE_NONE;
}

void selection_text_draw(draft_text_t *d,SDL_FRect box){
    selection_spans_draw(d,box,NULL);
}

void selection_spans_draw(draft_text_t *d,SDL_FRect box,selection_span_t *spans){
    if(!d->selectable&&!d->url_highlight&&!d->url_jump){
        selection_text_clear(d);
        return;
    }
    float scale=sdlgui_get_scale();
    draft_selection_t *s=d->selection;
    if(spans){
        if(!s){
            s=SDL_calloc(1,sizeof(*s));
            if(!s){
                return;
            }
            s->source=SDL_strdup(d->context);
            if(!s->source){
                SDL_free(s);
                return;
            }
            s->mouse.last_left=sdlgui_current->state->previous_down;
            s->pressed=-1;
            d->selection=s;
        }
        s->spans=spans;
    }else{
        s=prepare_text(d,scale);
    }
    if(!s){
        return;
    }
    s->text=d;
    s->box=box;
    s->drawn_frame=sdlgui_current->state->draw_frame;
    int captured=sdlgui_current->state->mouse_captured||sdlgui_current->state->selection_handle_drag;
    float x=sdlgui_get_mouse_x(),y=sdlgui_get_mouse_y();
    int inside=x>=box.x&&x<box.x+box.w&&y>=box.y&&y<box.y+box.h;
    if(inside&&SDL_RenderClipEnabled(sdlgui_current->renderer)){
        SDL_Rect clip;
        SDL_GetRenderClipRect(sdlgui_current->renderer,&clip);
        SDL_Point pt={(int)x,(int)y};
        inside=SDL_PointInRect(&pt,&clip);
    }
    int px=(int)((x-box.x)*scale),py=(int)((y-box.y)*scale+d->cache_top);
    TTF_SubString glyph={0};
    int hit=(inside||s->mouse.tracking)&&span_point(s,px,py,&glyph);
    int link=-1;
    for(int i=0;i<s->count;i++){
        link_t span=s->links[i];
        if((d->url_highlight||(inside&&d->url_jump))&&
            draw_range(d,box,span.start,span.end,1)&&inside){
            link=i;
        }
    }
    int jump=d->url_jump&&link>=0&&(!d->url_ctrl_jump||
        (SDL_GetModState()&(SDL_KMOD_CTRL|SDL_KMOD_GUI)));
    /* 直接打开的链接独占本次按压。拖动只取消打开，不转为文字选择。 */
    if(!captured&&sdlgui_get_mouse_left()&&!s->mouse.last_left){
        s->direct_press=jump&&!d->url_ctrl_jump;
        if(s->direct_press){
            s->pressed=link;
            s->mouse.click_time=0;
        }
    }
    int pointer=jump||(s->direct_press&&sdlgui_get_mouse_left());
    if(inside&&(pointer||d->selectable||(link>=0&&(d->url_jump||d->url_highlight)))){
        SDL_Cursor **cursor=pointer?&sdlgui_current->state->hand:&sdlgui_current->state->ibeam;
        if(!*cursor){
            *cursor=SDL_CreateSystemCursor(pointer?SDL_SYSTEM_CURSOR_POINTER:SDL_SYSTEM_CURSOR_TEXT);
        }
        sdlgui_current->state->hover=*cursor;
    }
    int narrow=layout_window_mode()==LAYOUT_WINDOW_NARROW;
    int down=sdlgui_get_mouse_left()!=0;
    int left_press=down&&!s->mouse.last_left;
    int skip_mouse=captured;
    if(skip_mouse){
        s->mouse.last_left=down?1:0;
        s->mouse.tracking=0;
        s->mouse.click_time=0;
        s->tap_open=0;
        s->pressed=-1;
        s->direct_press=0;
    }
    selection_action_t action=SELECTION_NONE;
    if(!skip_mouse){
        int tap_candidate=0;
        if(left_press){
            if(narrow&&sdlgui_current->state->focus==s&&!selection_menu_contains_point(x,y)){
                size_t tap_start=0,tap_end=0;
                if(draft_text_selection_range(d,&tap_start,&tap_end)&&inside&&
                    selection_range_contains(d,box,tap_start,tap_end,x,y)){
                    tap_candidate=1;
                }
            }
            if(narrow&&sdlgui_current->state->focus==s&&!tap_candidate){
                sdlgui_current->state->focus=NULL;
            }
            s->tap_open=tap_candidate?1:0;
        }
        action=selection_mouse(&s->mouse,inside&&((hit&&d->selectable)||jump));
        if(s->direct_press){
            s->mouse.click_time=0;
            if(!sdlgui_get_mouse_left()){
                s->direct_press=0;
                if(action==SELECTION_CLICK&&jump&&s->pressed==link){
                    open_link(s,link);
                }
                s->pressed=-1;
            }
            return;
        }
        if(s->tap_open){
            if(action==SELECTION_BEGIN){
                s->mouse.click_time=0;
                action=SELECTION_NONE;
            }else if(action==SELECTION_CLICK){
                s->tap_open=0;
                if(!selection_menu_contains_point(x,y)){
                    selection_menu_open_text(d,x,y);
                }
                action=SELECTION_NONE;
            }else if(action==SELECTION_EXTEND||action==SELECTION_WORD){
                s->tap_open=0;
            }else if(action==SELECTION_NONE&&!sdlgui_get_mouse_left()){
                s->tap_open=0;
            }
        }
        size_t pos=SDL_max(0,glyph.offset);
        if((px>=glyph.rect.x+glyph.rect.w/2)!=(s->spans&&(glyph.flags&TTF_SUBSTRING_DIRECTION_MASK)==TTF_DIRECTION_RTL)){
            pos+=glyph.length;
        }
        if(hit){
            pos=SDL_min(pos,strlen(s->source));
        }
        if(action==SELECTION_BEGIN||(action==SELECTION_WORD&&jump)){
            s->pressed=jump?link:-1;
            s->anchor=s->cursor=pos;
        }else if(action==SELECTION_EXTEND){
            s->pressed=-1;
            s->cursor=pos;
        }else if(action==SELECTION_WORD){
            s->pressed=-1;
            selection_word(s->source,SDL_max(0,glyph.offset),&s->anchor,&s->cursor);
        }else if(action==SELECTION_CLICK&&jump&&s->pressed==link){
            open_link(s,link);
            s->mouse.click_time=0;
        }
        if(d->selectable&&action!=SELECTION_NONE){
            layout_input_clear_selection(sdlgui_current->state->selected_input);
            sdlgui_current->state->focus=s;
        }
    }
    if(sdlgui_current->state->focus==s&&d->selectable){
        sdlgui_current->state->visible=1;
        size_t start,end;
        if(draft_text_selection_range(d,&start,&end)){
            draw_range(d,box,start,end,0);
            if(selection_right_click_pending()&&inside&&
                !selection_menu_contains_point(x,y)&&
                selection_range_contains(d,box,start,end,x,y)){
                selection_right_click_consume();
                selection_menu_open_text(d,x,y);
            }
        }
    }
}

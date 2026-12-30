/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "sdlgui_internal.h"
#include "sdlgui_app.h"

enum { BAR_HEIGHT=34,BUTTON_WIDTH=44,EDGE=5 };
enum { BAR_NONE,BAR_CLOSE,BAR_MAXIMIZE,BAR_MINIMIZE };

int sdlgui_titlebar_height(layout_window_t *w){
    return w->state->no_decoration&&!(SDL_GetWindowFlags(w->window)&SDL_WINDOW_FULLSCREEN)?BAR_HEIGHT:0;
}

static int titlebar_button(int width,float x,float y){
    if(y<0||y>=BAR_HEIGHT||x<0||x>=width||x<width-3*BUTTON_WIDTH){
        return BAR_NONE;
    }
    return x>=width-BUTTON_WIDTH?BAR_CLOSE:x>=width-2*BUTTON_WIDTH?BAR_MAXIMIZE:BAR_MINIMIZE;
}

#if defined(SDL_PLATFORM_WINDOWS)||defined(SDL_PLATFORM_LINUX)
/* 系统负责移动和缩放，保留窗口贴靠以及跨显示器拖动。 */
static SDL_HitTestResult SDLCALL titlebar_hit(SDL_Window *window,const SDL_Point *p,void *data){
    (void)data;
    int width,height;
    SDL_WindowFlags flags=SDL_GetWindowFlags(window);
    if((flags&SDL_WINDOW_FULLSCREEN)||!SDL_GetWindowSize(window,&width,&height)){
        return SDL_HITTEST_NORMAL;
    }
    if((flags&SDL_WINDOW_RESIZABLE)&&!(flags&SDL_WINDOW_MAXIMIZED)){
        int left=p->x<EDGE,right=p->x>=width-EDGE;
        if(p->y<EDGE){
            return left?SDL_HITTEST_RESIZE_TOPLEFT:right?SDL_HITTEST_RESIZE_TOPRIGHT:SDL_HITTEST_RESIZE_TOP;
        }
        if(p->y>=height-EDGE){
            return left?SDL_HITTEST_RESIZE_BOTTOMLEFT:right?SDL_HITTEST_RESIZE_BOTTOMRIGHT:SDL_HITTEST_RESIZE_BOTTOM;
        }
        if(left||right){
            return left?SDL_HITTEST_RESIZE_LEFT:SDL_HITTEST_RESIZE_RIGHT;
        }
    }
    return p->y<BAR_HEIGHT&&!titlebar_button(width,p->x,p->y)?SDL_HITTEST_DRAGGABLE:SDL_HITTEST_NORMAL;
}
#endif

void sdlgui_titlebar_enable(layout_window_t *w,int enable){
#if defined(SDL_PLATFORM_WINDOWS)||defined(SDL_PLATFORM_LINUX)
    if(!w->state->owned_window||enable==w->state->no_decoration){
        return;
    }
    if(!!(SDL_GetWindowFlags(w->window)&SDL_WINDOW_BORDERLESS)!=enable&&!SDL_SetWindowBordered(w->window,!enable)){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,_("Cannot change window borders: %s"),SDL_GetError());
        return;
    }
    if(!SDL_SetWindowHitTest(w->window,enable?titlebar_hit:NULL,NULL)&&enable){
        SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,_("Window hit testing unavailable: %s"),SDL_GetError());
    }
    w->state->no_decoration=enable;
    w->state->title_pressed=BAR_NONE;
    int top=sdlgui_titlebar_height(w);
    w->l.height=SDL_max(1,w->state->logical_height-top);
    SDL_SetRenderViewport(w->renderer,top?&(SDL_Rect){.y=top,.w=w->state->logical_width,.h=(int)w->l.height}:NULL);
#else
    (void)w;
    (void)enable;
#endif
}

int sdlgui_titlebar_event(layout_window_t *w,const SDL_Event *event){
    sdlgui_window_state_t *state=w->state;
    if(event->type==SDL_EVENT_WINDOW_FOCUS_LOST||!sdlgui_titlebar_height(w)){
        state->title_pressed=BAR_NONE;
        return 0;
    }
    if(event->type==SDL_EVENT_MOUSE_WHEEL){
        return event->wheel.mouse_y<BAR_HEIGHT;
    }
    if(event->type!=SDL_EVENT_MOUSE_BUTTON_DOWN&&event->type!=SDL_EVENT_MOUSE_BUTTON_UP){
        return 0;
    }
    const SDL_MouseButtonEvent *b=&event->button;
    if(b->button!=SDL_BUTTON_LEFT){
        return b->y<BAR_HEIGHT&&event->type==SDL_EVENT_MOUSE_BUTTON_DOWN;
    }
    int button=titlebar_button(state->logical_width,b->x,b->y);
    if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN){
        if(b->y>=BAR_HEIGHT){
            return 0;
        }
        sdlgui_set_mouse_pos(b->x,b->y-BAR_HEIGHT);
        state->title_pressed=button;
        if(button||b->clicks!=2){
            return 1;
        }
        button=BAR_MAXIMIZE;
    }else{
        int pressed=state->title_pressed;
        state->title_pressed=BAR_NONE;
        if(!pressed){
            return 0;
        }
        sdlgui_set_mouse_pos(b->x,b->y-BAR_HEIGHT);
        if(button!=pressed){
            return 1;
        }
    }
    SDL_WindowFlags flags=SDL_GetWindowFlags(w->window);
    if(button==BAR_CLOSE){
        SDL_Event close={.window={.type=SDL_EVENT_WINDOW_CLOSE_REQUESTED,.windowID=b->windowID}};
        SDL_PushEvent(&close);
    }else if(button==BAR_MINIMIZE){
        SDL_MinimizeWindow(w->window);
    }else if(flags&SDL_WINDOW_RESIZABLE){
        if(flags&SDL_WINDOW_MAXIMIZED){
            SDL_RestoreWindow(w->window);
        }else{
            SDL_MaximizeWindow(w->window);
        }
    }
    return 1;
}

static void titlebar_color(SDL_Renderer *renderer,uint32_t color){
    SDL_SetRenderDrawColor(renderer,color>>24,color>>16,color>>8,color);
}

/* 白色文字纹理在标题或物理字号变化时重建，切换配色时直接调色。 */
static void titlebar_text(layout_window_t *w,uint32_t color){
    sdlgui_window_state_t *state=w->state;
    const char *title=SDL_GetWindowTitle(w->window);
    float available=state->logical_width-3*BUTTON_WIDTH-24;
    if(!title||!*title||available<=0){
        return;
    }
    int width,height;
    if(!SDL_GetRenderOutputSize(w->renderer,&width,&height)||width<=0||height<=0||state->logical_height<=0){
        return;
    }
    /* 窗口跨屏后实际像素比例可能与初始化时锁定的字体缩放不同。 */
    float sx=(float)width/state->logical_width;
    float sy=(float)height/state->logical_height;
    int pixels=SDL_max(1,(int)SDL_roundf(14.0f*sy));
    if(!state->title_text||state->title_font_pixels!=pixels||SDL_strcmp(state->title_text,title)){
        TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),pixels/state->ui_scale);
        SDL_Surface *surface=font?TTF_RenderText_Blended(font,title,0,(SDL_Color){255,255,255,255}):NULL;
        if(!surface){
            return;
        }
        SDL_Texture *texture=SDL_CreateTextureFromSurface(w->renderer,surface);
        SDL_DestroySurface(surface);
        if(!texture){
            return;
        }
        if(state->title_texture){
            SDL_DestroyTexture(state->title_texture);
        }
        SDL_free(state->title_text);
        state->title_text=SDL_strdup(title);
        SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
        state->title_font_pixels=pixels;
        state->title_texture=texture;
    }
    SDL_Texture *text=state->title_texture;
    /* 直接按物理像素居中，长标题只裁剪，避免半像素偏移或二次缩放。 */
    float bar=SDL_roundf(BAR_HEIGHT*sy);
    SDL_FRect src={
        .y=SDL_max(0.0f,SDL_floorf((text->h-bar)*0.5f)),
        .w=SDL_min(text->w,SDL_floorf(available*sx)),
        .h=SDL_min(text->h,bar)
    };
    SDL_FRect dst={
        .x=SDL_roundf(12*sx)/sx,
        .y=SDL_roundf((bar-src.h)*0.5f)/sy,
        .w=src.w/sx,.h=src.h/sy
    };
    SDL_SetTextureColorMod(text,color>>24,color>>16,color>>8);
    SDL_RenderTexture(w->renderer,text,&src,&dst);
}

void sdlgui_titlebar_draw(layout_window_t *w){
    if(!sdlgui_titlebar_height(w)){
        return;
    }
    SDL_Renderer *r=w->renderer;
    sdlgui_window_state_t *state=w->state;
    SDL_Rect content;
    SDL_GetRenderViewport(r,&content);
    SDL_SetRenderViewport(r,NULL);
    int width=state->logical_width;
    uint32_t fg=theme_get_text_color(TEXT_CONTEXT);
    titlebar_color(r,theme_get_color("color.0"));
    SDL_RenderFillRect(r,&(SDL_FRect){.w=width,.h=BAR_HEIGHT});
    titlebar_text(w,fg);
    int hover=titlebar_button(width,state->mouse_pos[0],state->mouse_pos[1]+BAR_HEIGHT);
    SDL_WindowFlags flags=SDL_GetWindowFlags(w->window);
    for(int i=BAR_CLOSE;i<=BAR_MINIMIZE;i++){
        float left=width-i*BUTTON_WIDTH;
        int active=i==hover&&(!state->title_pressed||state->title_pressed==i);
        if(active){
            titlebar_color(r,i==BAR_CLOSE?0xc42b1cff:theme_get_color("color.2"));
            SDL_RenderFillRect(r,&(SDL_FRect){.x=left,.w=BUTTON_WIDTH,.h=BAR_HEIGHT});
        }
        titlebar_color(r,active&&i==BAR_CLOSE?0xffffffff:fg);
        float x=left+BUTTON_WIDTH/2,y=BAR_HEIGHT/2;
        if(i==BAR_CLOSE){
            SDL_RenderLine(r,x-5,y-5,x+5,y+5);
            SDL_RenderLine(r,x-5,y+5,x+5,y-5);
        }else if(i==BAR_MINIMIZE){
            SDL_RenderLine(r,x-5,y,x+5,y);
        }else if(flags&SDL_WINDOW_MAXIMIZED){
            SDL_RenderRect(r,&(SDL_FRect){.x=x-5,.y=y-3,.w=9,.h=9});
            SDL_RenderLine(r,x-3,y-5,x+5,y-5);
            SDL_RenderLine(r,x+5,y-5,x+5,y+3);
        }else if(flags&SDL_WINDOW_RESIZABLE){
            SDL_RenderRect(r,&(SDL_FRect){.x=x-5,.y=y-5,.w=11,.h=11});
        }
    }
    SDL_SetRenderViewport(r,&content);
}

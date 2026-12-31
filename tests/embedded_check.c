/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <stdint.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include "sdlgui.h"
#include "layout.h"
#include "widget.h"

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"embedded_check:%d: %s (%s)\n",__LINE__,#expr,SDL_GetError()); \
        return 1; \
    } \
}while(0)

int main(void){
    SDL_FRect fit=sdlgui_fit_rect((SDL_FRect){.w=320,.h=240},640,360);
    int x,y;
    CHECK(fit.y==30&&fit.h==180);
    CHECK(!sdlgui_rect_pixel(fit,640,360,0,29,&x,&y));
    CHECK(sdlgui_rect_pixel(fit,640,360,160,120,&x,&y)&&x==320&&y==180);
    SDL_Window *w=NULL;
    SDL_Renderer *r=NULL;
    CHECK(SDL_Init(SDL_INIT_VIDEO)&&TTF_Init());
    int refs=TTF_WasInit();
    CHECK(SDL_CreateWindowAndRenderer("host",640,480,SDL_WINDOW_HIDDEN,&w,&r));
    CHECK(SDL_SetRenderLogicalPresentation(r,320,240,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    CHECK(!sdlgui_init_fonts()&&!sdlgui_init_embedded(w,NULL,NULL));
    CHECK(sdlgui_init_embedded(w,r,""));
    CHECK(!sdlgui_init_embedded(w,r,NULL));
    CHECK(sdlgui_get_window()==w&&sdlgui_get_renderer()==r);
    /* 字符串、显式样式和字重描述应共享同一变体，普通字体保持独立。 */
    TTF_Font *normal=theme_obtain_font(NULL,16);
    TTF_FontStyleFlags both=TTF_STYLE_BOLD|TTF_STYLE_ITALIC;
    TTF_Font *styled=theme_obtain_font_ex(NULL,16,both);
    CHECK(normal&&styled&&normal!=styled);
    draft_corner_badge_t *badge=draft_create_corner_badge(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,40,0x74a7ffff,normal,"A");
    CHECK(badge&&layout_is(badge,DRAFT_CORNER_BADGE));
    badge->x=badge->y=8;
    CHECK(draft_draw_corner_badge(badge));
    CHECK(badge->x==8&&badge->y==8);
    badge->width=0;
    CHECK(!draft_draw_corner_badge(badge));
    free(badge);
    CHECK(!draft_create_corner_badge(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0,0,normal,"A"));
    CHECK(TTF_GetFontStyle(normal)==TTF_STYLE_NORMAL&&TTF_GetFontStyle(styled)==both);
    CHECK(theme_obtain_font(": style = Bold Italic",16)==styled);
    CHECK(theme_obtain_font_ex(":style=Bold",16,TTF_STYLE_ITALIC)==styled);
    TTF_Font *system=theme_obtain_font("sans-serif : style = Bold Italic",16);
    CHECK(system&&system!=theme_obtain_font("sans-serif",16));
    CHECK(system==theme_obtain_font_ex("sans-serif",16,both));
    CHECK(system==theme_obtain_font_desc(&(font_desc_t){
        .family="sans-serif",.ptsize=16,.weight=FONT_WEIGHT_BOLD,.style=TTF_STYLE_ITALIC
    }));
    TTF_Font *larger=theme_obtain_font("sans-serif:style=Bold Oblique",20);
    CHECK(larger&&larger!=system&&TTF_GetFontStyle(larger)==TTF_GetFontStyle(system));
    CHECK(theme_obtain_font("sans-serif:style=SemiBold",16)==theme_obtain_font_desc(&(font_desc_t){
        .family="sans-serif",.ptsize=16,.weight=FONT_WEIGHT_SEMIBOLD
    }));
    TTF_FontStyleFlags lines=TTF_STYLE_UNDERLINE|TTF_STYLE_STRIKETHROUGH;
    TTF_Font *decorated=theme_obtain_font_ex("sans-serif",16,lines);
    CHECK(decorated==theme_obtain_font("sans-serif : STYLE = Underline Strikethrough",16));
    CHECK(decorated&&(TTF_GetFontStyle(decorated)&lines)==lines);
    CHECK(theme_obtain_font_desc(NULL)==NULL);
    CHECK(theme_obtain_font_desc(&(font_desc_t){.ptsize=16,.weight=1001})==NULL);

    int width,height;
    sdlgui_get_logical_size(&width,&height);
    CHECK(width==320&&height==240);

    SDL_Event event={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=SDL_GetWindowID(w),.x=80,.y=60}};
    CHECK(sdlgui_handle_event(&event));
    CHECK(event.motion.x==80&&event.motion.y==60);
    CHECK(sdlgui_get_mouse_x()==40&&sdlgui_get_mouse_y()==30);

    /* 宿主画蓝色背景，界面只在中心绘制红色方块。 */
    CHECK(SDL_SetRenderDrawColor(r,0,0,255,255)&&SDL_RenderClear(r));
    CHECK(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_ADD));
    CHECK(layout_rect_create(NULL,32,32,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,0xFF0000FF));
    sdlgui_render_overlay();
    uint8_t red,green,blue,alpha;
    SDL_BlendMode blend;
    CHECK(SDL_GetRenderDrawColor(r,&red,&green,&blue,&alpha)&&red==0&&blue==255);
    CHECK(SDL_GetRenderDrawBlendMode(r,&blend)&&blend==SDL_BLENDMODE_ADD);
    SDL_Surface *pixels=SDL_RenderReadPixels(r,NULL);
    CHECK(pixels!=NULL);
    CHECK(SDL_ReadSurfacePixel(pixels,1,1,&red,&green,&blue,&alpha)&&red==0&&blue==255);
    CHECK(SDL_ReadSurfacePixel(pixels,320,240,&red,&green,&blue,&alpha)&&red==255&&blue==0);
    SDL_DestroySurface(pixels);
    sdlgui_quit();
    sdlgui_quit();
    CHECK(!sdlgui_get_window()&&!sdlgui_get_renderer());
    CHECK(TTF_WasInit()==refs&&SDL_WasInit(SDL_INIT_VIDEO));
    SDL_RendererLogicalPresentation mode;
    CHECK(SDL_GetRenderLogicalPresentation(r,&width,&height,&mode));
    CHECK(width==320&&height==240&&mode==SDL_LOGICAL_PRESENTATION_LETTERBOX);
    CHECK(SDL_GetRenderWindow(r)==w&&SDL_RenderClear(r)&&SDL_RenderPresent(r));

    /* 同一窗口重新分步挂接，加载外部主题。 */
    CHECK(sdlgui_attach_renderer(w,r));
    CHECK(sdlgui_init_fonts()&&sdlgui_init_theme("default"));
    CHECK(widget_button_icon_save_create(layout_root_get(),32,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED,NULL));
    sdlgui_render_overlay();
    sdlgui_quit();
    CHECK(TTF_WasInit()==refs&&SDL_GetRenderWindow(r)==w);
    /* 分步创建独立窗口时也只释放本次获取的视频和字体引用。 */
    CHECK(sdlgui_init_video());
    CHECK(sdlgui_create_window("second",160,120));
    CHECK(sdlgui_init_fonts());
    CHECK(sdlgui_init_theme(""));
    sdlgui_quit();
    CHECK(SDL_WasInit(SDL_INIT_VIDEO)&&TTF_WasInit()==refs);
    CHECK(SDL_GetRenderWindow(r)==w&&SDL_RenderPresent(r));
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    TTF_Quit();
    SDL_Quit();
    return 0;
}

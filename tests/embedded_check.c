/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <stdint.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include "sdlgui.h"
#include "layout.h"
#include "widget.h"
#include "sdlgui_internal.h"
#include "CDS/markuplang.h"

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"embedded_check:%d: %s (%s)\n",__LINE__,#expr,SDL_GetError()); \
        return 1; \
    } \
}while(0)

static void check_link(const char *href,void *data){
    if(!SDL_strcmp(href,"test&value")){
        (*(int *)data)++;
    }
}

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
    CHECK((int)WIDGET_HTML!=(int)WIDGET_FILE_INPUT);
    CHECK(!widget_html_create(NULL,100,80,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,NULL));
    CHECK(!widget_html_create_from_tree(NULL,100,80,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,NULL));
    char source[]="one two three four five six seven eight nine ten";
    html_element_t node={.type=HTML_STRING,.text=source};
    html_t tree={.elements=&node,.size=1};
    widget_html_t *doc=widget_html_create_from_tree(NULL,240,80,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,&tree);
    CHECK(doc&&layout_is(doc,WIDGET_HTML)&&doc->content_height>0);
    source[0]=0;
    float wide=doc->content_height;
    doc->l.width=45;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->content_height>wide);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    doc=widget_html_create(
        NULL,180,100,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<h1>A</h1><h2>B</h2><h3>C</h3><h4>D</h4><h5>E</h5><h6>F</h6>"
        "<p><strong>bold</strong><em>italic</em><del>old</del><code>x</code></p>"
        "<blockquote>quote</blockquote><hr><ol><li>a<li>b</ol><ul><li>x</ul>"
        "<pre><code> a\n  b</code></pre><a href='test'>link</a>"
        "<img src='assets/default/icon/check.svg'><img src='https://example.org' alt='fallback'>"
    );
    CHECK(doc&&doc->content_height>100);
    doc->offset=doc->content_height;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->offset==doc->content_height-100);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    /* 原图、等比缩小及非整数高度均要为下一段留足空间。 */
    doc=widget_html_create(NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,"<p>next</p>");
    CHECK(doc);
    float paragraph_height=doc->content_height;
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    doc=widget_html_create(
        NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<img src='tests/html_sample.svg'><p>next</p>"
    );
    CHECK(doc);
    float following=paragraph_height+theme_get_size("html.gap");
    CHECK(doc->content_height==64+following);
    doc->l.width=82;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->content_height==32+following);
    doc->l.width=83;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->content_height==33+following);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    /* 解析树释放后仍可访问标题；嵌入控件不能覆盖宿主窗口标题。 */
    doc=widget_html_create(
        NULL,180,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<!DOCTYPE html><html lang='zh'><head><meta charset=utf-8><title> A &amp;\n B </title>"
        "<link rel='icon'></head>before<body><main>正文</main><template>hidden</template>"
        "<p lang='ar' dir='rtl'>مرحبا</p><p dir='ltr'>end</p></body>after</html>"
    );
    CHECK(doc&&doc->title&&!SDL_strcmp(doc->title,"A & B")&&!SDL_strcmp(SDL_GetWindowTitle(w),"host"));
    CHECK(!SDL_strcmp(doc->text.context,"正文\nمرحبا\nend\n"));
    selection_span_t *arabic=doc->spans?doc->spans->next:NULL;
    CHECK(arabic&&arabic->next&&arabic->rect.x>0&&arabic->next->rect.x==0);
    CHECK(TTF_GetTextDirection(arabic->metrics)==TTF_DIRECTION_RTL);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    /* 脚本和样式不是正文，也不加载外部资源。 */
    doc=widget_html_create(
        NULL,160,80,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<style>p{color:red}</style><script>alert(1)</script>"
        "<link rel='stylesheet' href='https://example.org/a.css'><p>ok</p>"
    );
    CHECK(doc&&!SDL_strcmp(doc->text.context,"ok\n"));
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    /* lang 应选择地区字形；系统没有对应字体时跳过。 */
    float text_size=theme_get_text_size(TEXT_CONTEXT);
    TTF_Font *jp=theme_obtain_font_ex("Noto Sans CJK JP",text_size,0);
    TTF_Font *kr=theme_obtain_font_ex("Noto Sans CJK KR",text_size,0);
    TTF_Font *tc=theme_obtain_font_ex("Noto Sans CJK TC",text_size,0);
    const char *jp_name=jp?TTF_GetFontFamilyName(jp):NULL;
    const char *kr_name=kr?TTF_GetFontFamilyName(kr):NULL;
    const char *tc_name=tc?TTF_GetFontFamilyName(tc):NULL;
    if(jp_name&&kr_name&&tc_name&&SDL_strcmp(jp_name,kr_name)&&
        SDL_strcmp(jp_name,tc_name)&&SDL_strcmp(kr_name,tc_name)){
        doc=widget_html_create(
            NULL,400,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            "<p lang='ja'>こんにちは</p><p lang='ko'>안녕하세요</p>"
            "<p lang='zh-TW'>繁體中文</p>"
        );
        CHECK(doc);
        selection_span_t *part=doc->spans;
        CHECK(part&&part->next&&part->next->next);
        CHECK(part->metrics&&part->next->metrics&&part->next->next->metrics);
        CHECK(!SDL_strcmp(TTF_GetFontFamilyName(TTF_GetTextFont(part->metrics)),jp_name));
        CHECK(!SDL_strcmp(TTF_GetFontFamilyName(TTF_GetTextFont(part->next->metrics)),kr_name));
        CHECK(!SDL_strcmp(TTF_GetFontFamilyName(TTF_GetTextFont(part->next->next->metrics)),tc_name));
        layout_dispatch(doc,LAYOUT_EV_DRAW);
        layout_detach(&doc->l);
        layout_delete(&doc->l);
    }
    doc=widget_html_create(
        NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<img src='tests/html_sample.svg' width='82'><br>"
        "<img src='tests/html_sample.svg' height='16'><br>"
        "<img src='tests/html_sample.svg' width='30' height='22'>"
    );
    CHECK(doc&&!doc->title&&doc->content_height==32+16+22);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    doc=widget_html_create(
        NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<svg viewBox='0 0 40 20' width='80' height='40'><title>icon</title>"
        "<rect width='40' height='20' fill='#ff0000'/></svg>"
    );
    CHECK(doc&&doc->content_height==40&&!doc->text.context[0]);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    SDL_Surface *svg=SDL_RenderReadPixels(r,NULL);
    Uint8 sr,sg,sb,sa;
    CHECK(svg&&SDL_ReadSurfacePixel(svg,80,40,&sr,&sg,&sb,&sa)&&sr==255&&!sg&&!sb);
    SDL_DestroySurface(svg);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    /* 高分屏下字体和图片仍按逻辑尺寸排版，选区缓存偏移使用物理像素。 */
    sdlgui_current->state->ui_scale=2.0f;
    doc=widget_html_create(NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,"<p>next</p>");
    CHECK(doc);
    float scaled_paragraph=doc->content_height;
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    doc=widget_html_create(
        NULL,200,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<img src='tests/html_sample.svg'><p>next</p>"
    );
    CHECK(doc);
    float scaled_following=scaled_paragraph+theme_get_size("html.gap");
    CHECK(doc->content_height==32+scaled_following);
    doc->l.width=41;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->content_height==16+scaled_following);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    doc=widget_html_create(
        NULL,200,8,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "<p>one two three four five six seven eight nine ten</p>"
    );
    CHECK(doc&&doc->content_height>13);
    doc->offset=5;
    layout_dispatch(doc,LAYOUT_EV_UPDATE);
    CHECK(doc->offset==5);
    layout_dispatch(doc,LAYOUT_EV_DRAW);
    CHECK(doc->text.cache_top==10);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
    sdlgui_current->state->ui_scale=1.0f;
    int clicks=0;
    doc=widget_html_create(NULL,120,32,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,"<a href='test&amp;value'>link</a>");
    CHECK(doc);
    doc->on_link=check_link;
    doc->data=&clicks;
    sdlgui_set_mouse_pos(3,3);
    layout_prohibition_t *cover=layout_prohibition_create_fill(doc);
    CHECK(cover&&layout_is(cover,LAYOUT_PROHIBITION)&&layout_is(cover,LAYOUT_DEFAULT));
    doc->l.width=150;
    layout_dispatch(cover,LAYOUT_EV_UPDATE);
    CHECK(cover->l.width==150&&cover->l.height==32);
    layout_root_mouse();
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_mouse();
    CHECK(sdlgui_current->state->mouse_owner==&cover->l);
    sdlgui_set_mouse_pos(200,3);
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_mouse();
    CHECK(!clicks&&!sdlgui_current->state->mouse_owner);
    cover->l.enable=0;
    doc->l.width=120;
    layout_prohibition_t *part=layout_prohibition_create(doc,10,10,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(part);
    sdlgui_set_mouse_pos(60,16);
    sdlgui_set_mouse_button(0,0,1,0,0);
    layout_root_mouse();
    CHECK(sdlgui_current->state->mouse_owner==&part->l);
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_mouse();
    sdlgui_set_mouse_pos(3,3);
    layout_root_mouse();
    SDL_Cursor *probe=SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    if(probe){
        SDL_DestroyCursor(probe);
        layout_root_mouse();
        layout_dispatch(doc,LAYOUT_EV_DRAW);
        CHECK(sdlgui_current->state->hand&&sdlgui_current->state->hover==sdlgui_current->state->hand);
        sdlgui_set_mouse_pos(100,3);
        layout_root_mouse();
        layout_dispatch(doc,LAYOUT_EV_DRAW);
        CHECK(sdlgui_current->state->ibeam&&sdlgui_current->state->hover==sdlgui_current->state->ibeam);
        sdlgui_set_mouse_pos(3,3);
    }
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_mouse();
    CHECK(!clicks);
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_mouse();
    CHECK(clicks==1);
    layout_detach(&doc->l);
    layout_delete(&doc->l);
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

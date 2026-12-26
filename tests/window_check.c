/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include "sdlgui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"window_check:%d: %s (%s)\n",__LINE__,#expr,SDL_GetError()); \
        return 1; \
    } \
}while(0)

enum { PROBE_TYPE=TYPE_USER };
static const layout_type_t probe_type[]={PROBE_TYPE,LAYOUT_DEFAULT,TYPE_END};
static int updates,clears;

static int probe_event(void *p,layout_event_t ev,...){
    if(layout_get_window(p)!=sdlgui_window_current()){
        return LAYOUT_EVENT_UNHANDLED;
    }
    if(ev==LAYOUT_EV_UPDATE){
        updates++;
        sdlgui_window_close(sdlgui_window_current());
    }else if(ev==LAYOUT_EV_CLEAR){
        clears++;
    }
    return 0;
}

static layout_input_t *make_input(void){
    TTF_Font *font=theme_obtain_font(NULL,18);
    layout_input_t *input=layout_input_create(
        layout_root_get_layout(),120,30,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,"",font,0xffffffff,32,NULL,NULL
    );
    if(input){
        input->l.name="search";
        layout_input_focus(input);
    }
    return input;
}

static int check_controller_focus(void){
    SDL_Window *window=sdlgui_get_window();
    CHECK(window!=NULL&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0);
    widget_controller_point_t *main_point=widget_controller_point_create(
        layout_root_get_layout(),ALIGN_POS_CENTER,ALIGN_SIZE_FIXED
    );
    CHECK(main_point!=NULL);

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask=(1u<<SDL_GAMEPAD_AXIS_LEFTX)|(1u<<SDL_GAMEPAD_AXIS_LEFTY);
    desc.button_mask=1u<<SDL_GAMEPAD_BUTTON_SOUTH;
    desc.name="SDLGUI Window Test Gamepad";
    SDL_JoystickID id=SDL_AttachVirtualJoystick(&desc);
    CHECK(id!=0);
    SDL_PumpEvents();
    SDL_Gamepad *gamepad=SDL_OpenGamepad(id);
    SDL_Joystick *joystick=SDL_GetJoystickFromID(id);
    CHECK(gamepad!=NULL&&joystick!=NULL);

    SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,30000);
    SDL_UpdateJoysticks();
    SDL_Delay(20);
    sdlgui_render_frame();
    CHECK(main_point->shown&&main_point->point_x>layout_root_width()*0.5f);

    /* 窗口禁用手柄后，光标隐藏，禁用期间新的手柄操作也不应重新显示。 */
    layout_window_t *main_window=sdlgui_window_main();
    main_window->gamepad_disabled=1;
    sdlgui_render_frame();
    CHECK(!main_point->shown);
    SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,true);
    SDL_UpdateJoysticks();
    SDL_Delay(20);
    sdlgui_render_frame();
    CHECK(!main_point->shown);
    SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,false);
    SDL_UpdateJoysticks();
    SDL_Delay(20);
    sdlgui_render_frame();

    main_window->gamepad_disabled=0;
    SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,0);
    SDL_UpdateJoysticks();
    SDL_Delay(20);
    sdlgui_render_frame();
    SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,30000);
    SDL_UpdateJoysticks();
    SDL_Delay(20);
    sdlgui_render_frame();
    CHECK(main_point->shown);

    layout_window_t *other=sdlgui_window_create(
        "controller focus",320,200,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    CHECK(other!=NULL);
    CHECK(sdlgui_window_set_current(other));
    widget_controller_point_t *other_point=widget_controller_point_create(
        layout_root_get_layout(),ALIGN_POS_CENTER,ALIGN_SIZE_FIXED
    );
    CHECK(other_point!=NULL);
    CHECK(sdlgui_window_set_current(sdlgui_window_main()));
    float main_x=main_point->point_x;
    float other_x=other_point->point_x;
    SDL_Delay(20);
    sdlgui_render_frame();
    sdlgui_render_frame();
    CHECK(main_point->point_x==main_x);
    CHECK(!main_point->shown);
    CHECK(other_point->point_x>other_x);
    CHECK(other_point->shown);

    SDL_CloseGamepad(gamepad);
    SDL_DetachVirtualJoystick(id);
    sdlgui_window_close(other);
    sdlgui_render_frame();
    return 0;
}

static void subwindow_click(float x,float y){
    sdlgui_set_mouse_pos(x,y);
    layout_root_update();
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_update();
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_update();
}

static void subwindow_finish_animation(layout_subwindow_t *subwindow){
    if(subwindow->l.l.animating){
        subwindow->l.l.animation_start=SDL_GetTicks()-subwindow->duration-1;
        layout_root_update();
    }
}

static int check_subwindow_enter(layout_t *root,layout_subwindow_enter_t enter,
    float x,float y){
    layout_subwindow_t *subwindow=layout_subwindow_create(root,enter,
        LAYOUT_SUBWINDOW_DISMISS_NONE,80.0f,60.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL);
    subwindow->progress=0.5f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);
    CHECK(SDL_fabsf(subwindow->l.l.x-x)<0.01f&&SDL_fabsf(subwindow->l.l.y-y)<0.01f);
    CHECK(SDL_fabsf(subwindow->l.l.width-root->width)<0.01f&&
        SDL_fabsf(subwindow->l.l.height-root->height)<0.01f);
    CHECK(subwindow->bbox!=NULL&&subwindow->content!=NULL&&
        subwindow->content->width==80.0f&&subwindow->content->height==60.0f);
    layout_detach(&subwindow->l.l);
    layout_delete(&subwindow->l.l);
    return 0;
}

static int check_subwindow_directions(layout_t *root){
    float half_w=root->width*0.5f;
    float half_h=root->height*0.5f;
    CHECK(check_subwindow_enter(root,LAYOUT_SUBWINDOW_ENTER_FADE,root->x,root->y)==0);
    CHECK(check_subwindow_enter(root,LAYOUT_SUBWINDOW_ENTER_LEFT,root->x-half_w,root->y)==0);
    CHECK(check_subwindow_enter(root,LAYOUT_SUBWINDOW_ENTER_RIGHT,root->x+half_w,root->y)==0);
    CHECK(check_subwindow_enter(root,LAYOUT_SUBWINDOW_ENTER_TOP,root->x,root->y-half_h)==0);
    CHECK(check_subwindow_enter(root,LAYOUT_SUBWINDOW_ENTER_BOTTOM,root->x,root->y+half_h)==0);
    return 0;
}

static int check_subwindow_dismiss(layout_window_t *window){
    layout_t *root=layout_root_get_layout();
    layout_subwindow_t *subwindow=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_NONE,
        200.0f,150.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL);
    layout_t *content=layout_subwindow_get_content(subwindow);
    CHECK(content!=NULL);
    subwindow->duration=0;
    layout_subwindow_enable(subwindow);
    layout_root_update();
    CHECK(subwindow->opening&&subwindow->l.l.enable&&subwindow->l.l.active);
    CHECK(SDL_fabsf(content->width-200.0f)<0.5f&&SDL_fabsf(content->height-150.0f)<0.5f);
    CHECK(!root->enable);

    /* 内容外点击在模式 0 不退出。 */
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(subwindow->opening);
    /* 模式 1 下点击内容区域也不退出。 */
    layout_subwindow_set_dismiss(subwindow,LAYOUT_SUBWINDOW_DISMISS_ALWAYS);
    subwindow_click(content->x+content->width/2.0f,content->y+content->height/2.0f);
    CHECK(subwindow->opening);
    /* 模式 1 点击内容外背景立即禁用。 */
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(!subwindow->opening&&!subwindow->l.l.enable&&window->subwindow_count==0);
    CHECK(root->enable&&root->active);
    layout_detach(&subwindow->l.l);
    layout_delete(&subwindow->l.l);

    /* 嵌套时模式 2 只在最后一层响应背景点击。 */
    layout_subwindow_t *outer=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,
        400.0f,300.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(outer!=NULL);
    outer->duration=0;
    layout_t *outer_content=layout_subwindow_get_content(outer);
    layout_subwindow_t *inner=layout_subwindow_create(outer_content,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_ALWAYS,
        100.0f,80.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(inner!=NULL);
    inner->duration=0;
    layout_subwindow_enable(outer);
    layout_root_update();
    layout_subwindow_enable(inner);
    layout_root_update();
    CHECK(window->subwindow_count==2&&outer->opening&&inner->opening);

    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(outer->opening);
    layout_t *inner_content=layout_subwindow_get_content(inner);
    subwindow_click(inner_content->x+inner_content->width/2.0f,
        inner_content->y+inner_content->height/2.0f);
    CHECK(inner->opening);
    subwindow_click(outer_content->x+2.0f,outer_content->y+2.0f);
    CHECK(!inner->opening&&outer->opening);
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(!outer->opening&&window->subwindow_count==0&&root->enable);
    layout_detach(&outer->l.l);
    layout_delete(&outer->l.l);
    return 0;
}

static int check_subwindow_fade(layout_t *root){
    SDL_Renderer *renderer=sdlgui_get_renderer();
    layout_subwindow_t *subwindow=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_NONE,
        80.0f,60.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL);
    subwindow->l.l.enable=1;
    subwindow->progress=0.5f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);
    subwindow->l.color=0xFF0000FF;

    SDL_Rect sample={(int)(root->x+root->width/2.0f),(int)(root->y+root->height/2.0f),1,1};
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    layout_root_draw();
    SDL_Surface *pixel=SDL_RenderReadPixels(renderer,&sample);
    Uint8 r=0,g=0,b=0,a=0;
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(pixel);
    CHECK(r>100&&r<160&&g==0&&b==0);

    subwindow->progress=1.0f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);
    subwindow->l.color=0xFF0000FF;
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    layout_root_draw();
    pixel=SDL_RenderReadPixels(renderer,&sample);
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(pixel);
    CHECK(r==255&&g==0&&b==0);
    layout_detach(&subwindow->l.l);
    layout_delete(&subwindow->l.l);
    return 0;
}

static int check_window_tabs(layout_window_t *window,SDL_WindowID id){
    CHECK(sdlgui_window_set_current(window));
    layout_input_blur();
    CHECK(window->subwindows==NULL&&window->subwindow_count==0);

    layout_t *root=layout_root_get_layout();
    layout_subwindow_t *outer=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,
        100.0f,100.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    CHECK(outer!=NULL);
    layout_subwindow_t *inner=layout_subwindow_create(
        layout_subwindow_get_content(outer),
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,
        100.0f,100.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    CHECK(inner!=NULL);
    layout_subwindow_enable(outer);
    CHECK(window->subwindow_count==1&&window->subwindows[0]==outer);
    layout_subwindow_enable(inner);
    CHECK(window->subwindow_count==2&&window->subwindows[0]==outer&&
        window->subwindows[1]==inner);

    /* 中间子窗口禁用后，后面的子窗口前移保持紧凑。 */
    layout_subwindow_disable(outer);
    CHECK(window->subwindow_count==1&&window->subwindows[0]==inner);
    CHECK(window->subwindows[1]==NULL);
    CHECK(!outer->opening&&inner->opening);

    /* Android 返回键先关闭最后打开的子窗口。 */
    SDL_Event back={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=id,.key=SDLK_AC_BACK}};
    CHECK(sdlgui_handle_event(&back));
    CHECK(window->subwindow_count==0&&!inner->opening);
    CHECK(window->subwindows[0]==NULL);
    /* 没有子窗口时，两次返回键才退出窗口。 */
    CHECK(sdlgui_handle_event(&back));
    CHECK(!sdlgui_handle_event(&back));

    /* 结束动画并清理，再检查新的子窗口行为。 */
    subwindow_finish_animation(outer);
    subwindow_finish_animation(inner);
    layout_detach(&outer->l.l);
    layout_delete(&outer->l.l);
    CHECK(root->enable&&root->active);
    CHECK(check_subwindow_directions(root)==0);
    CHECK(check_subwindow_dismiss(window)==0);
    CHECK(check_subwindow_fade(root)==0);
    return 0;
}

int main(void){
    sdlgui_init("main",900,400,NULL,"");
    layout_window_t *main_window=sdlgui_window_main();
    layout_t *root=layout_root_get_layout();
    CHECK(layout_base(main_window)==root&&layout_is(root,LAYOUT_WINDOW));
    draft_line_t *line=draft_create_line(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,12,0,0xff0000ff);
    CHECK(line&&layout_is(line,DRAFT_LINE));
    line->event(line,LAYOUT_EV_DRAW);
    SDL_Rect sample={2,0,1,1};
    SDL_Surface *pixel=SDL_RenderReadPixels(sdlgui_get_renderer(),&sample);
    Uint8 r,g,b,a;
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a)&&r==255&&g==0&&b==0);
    SDL_DestroySurface(pixel);
    free(line);
    static const char svg[]="<svg xmlns='http://www.w3.org/2000/svg' width='8' height='4'><rect width='8' height='4'/></svg>";
    draft_texture_t *picture=draft_texture_from_memory(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,svg,sizeof(svg)-1,16,0);
    CHECK(picture&&picture->owns_texture&&picture->width==16&&picture->height==8);
    draft_texture_clear(picture);
    CHECK(!picture->tex);
    free(picture);
    CHECK(!draft_texture_from_memory(ALIGN_POS_FREE,ALIGN_SIZE_FIXED,NULL,0,0,0));
    SDL_WindowID id=SDL_GetWindowID(sdlgui_get_window());
    SDL_Texture *icon=theme_obtain_icon("missing",16);
    CHECK(icon&&SDL_GetRendererFromTexture(icon)==sdlgui_get_renderer());
    layout_input_t *first=make_input();
    CHECK(first&&layout_is(first,LAYOUT_INPUT));
    CHECK(layout_find_parent(first,LAYOUT_WINDOW)==(sublayout_t *)root);
    CHECK(!layout_is(first,TYPE_END)&&!layout_is(NULL,LAYOUT_DEFAULT));
    CHECK(strcmp(layout_type_name(first->l.type[0]),"layout_input")==0);
    CHECK(layout_window_mode()==LAYOUT_WINDOW_WIDE);
    layout_window_t *other=sdlgui_window_create("other",320,200,SDL_WINDOW_HIDDEN);
    CHECK(other&&sdlgui_window_current()==main_window);
    CHECK(sdlgui_window_set_current(other));
    SDL_WindowID second_id=SDL_GetWindowID(sdlgui_get_window());
    CHECK(sdlgui_window_find(second_id)==other);
    CHECK(layout_root_get_layout()==sdlgui_window_root(other));
    CHECK(layout_root_width()==320&&layout_window_mode()==LAYOUT_WINDOW_NARROW);
    SDL_Texture *second_icon=theme_obtain_icon("missing",16);
    CHECK(second_icon&&second_icon!=icon&&SDL_GetRendererFromTexture(second_icon)==sdlgui_get_renderer());
    layout_input_t *second=make_input();
    CHECK(second&&layout_find(layout_root_get_layout(),"search")==&second->l);
    CHECK(layout_find(root,"search")==&first->l);
    CHECK(!layout_attach(&first->l,layout_root_get_layout()));
    CHECK(!layout_attach(layout_root_get_layout(),&second->l));
    CHECK(layout_get_window(second)==other&&layout_get_window(first)==main_window);

    SDL_Event motion={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=id,.x=25,.y=40}};
    CHECK(sdlgui_handle_event(&motion)&&sdlgui_get_mouse_x()==0);
    CHECK(sdlgui_window_set_current(main_window)&&sdlgui_get_mouse_x()==25);
    SDL_Event text={.text={.type=SDL_EVENT_TEXT_INPUT,.windowID=second_id,.text="hello"}};
    CHECK(sdlgui_handle_event(&text)&&sdlgui_window_current()==main_window);
    layout_input_select_all(second);
    layout_input_set_text(first,"first");
    layout_input_select_all(first);
    CHECK(layout_input_has_selection(first)&&layout_input_has_selection(second));
    layout_input_set_text(first,"");
    CHECK(strcmp(layout_input_text(second),"hello")==0&&layout_input_text(first)[0]==0);
    sdlgui_render_frame();
    CHECK(layout_root_width()==900&&theme_obtain_icon("missing",16)==icon);

    CHECK(sdlgui_window_set_current(other));
    layout_t *probe=layout_create_typed(
        probe_type,sizeof(*probe),layout_root_get_layout(),12,12,probe_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED
    );
    CHECK(probe&&layout_is(probe,LAYOUT_DEFAULT)&&layout_is(probe,PROBE_TYPE));
    CHECK(probe->type[0]==PROBE_TYPE&&!layout_is(probe,LAYOUT_WINDOW));
    sdlgui_render_frame();
    CHECK(updates==1&&clears==1&&!sdlgui_window_find(second_id));
    CHECK(sdlgui_window_current()==main_window&&layout_find(root,"search")==&first->l);

    other=sdlgui_window_create("again",200,100,SDL_WINDOW_HIDDEN);
    CHECK(other&&sdlgui_window_set_current(other));
    second_id=SDL_GetWindowID(sdlgui_get_window());
    CHECK(sdlgui_window_set_current(main_window));
    SDL_Event close={.window={.type=SDL_EVENT_WINDOW_CLOSE_REQUESTED,.windowID=second_id}};
    CHECK(sdlgui_handle_event(&close));
    sdlgui_render_frame();
    CHECK(!sdlgui_window_find(second_id));
    CHECK(sdlgui_handle_event(&close));
    text.text.windowID=second_id;
    CHECK(sdlgui_handle_event(&text)&&layout_input_text(first)[0]==0);
    layout_input_set_text(first,"first");
    layout_input_select_all(first);
    layout_input_t *next=make_input();
    CHECK(next&&!layout_input_has_selection(first));
    layout_input_set_text(next,"next");
    layout_input_set_selection(next,0,2);
    layout_input_select_all(first);
    CHECK(layout_input_has_selection(first)&&!layout_input_has_selection(next));
    /* 按下后在同一帧滑出，再拖过相邻单元格，焦点应留在起点。 */
    widget_table_t *table=widget_table_create(
        root,300,40,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED,1,2,0,0,1,0,0,0,0
    );
    CHECK(table&&widget_table_set_cell(table,0,0,"abcdef"));
    sdlgui_render_frame();
    widget_input_t *cell=(widget_input_t *)table->grid->sons[0];
    SDL_Event button={.button={
        .type=SDL_EVENT_MOUSE_BUTTON_DOWN,.windowID=id,.button=SDL_BUTTON_LEFT,
        .x=cell->l.x+10,.y=cell->l.y+20
    }};
    CHECK(sdlgui_handle_event(&button));
    SDL_Event move={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=id,.y=button.button.y}};
    for(int i=0;i<4;i++){
        move.motion.x=cell->l.x+cell->l.width+20+i*60;
        CHECK(sdlgui_handle_event(&move));
        sdlgui_render_frame();
        CHECK(widget_input_is_focused(cell)&&cell->box->border_color==table->accent);
    }
    button.type=SDL_EVENT_MOUSE_BUTTON_UP;
    button.button.x=move.motion.x;
    CHECK(sdlgui_handle_event(&button));
    sdlgui_render_frame();
    CHECK(widget_input_is_focused(cell)&&layout_input_has_selection(cell->input));
    CHECK(cell->box->border_color==table->accent);
    button.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    CHECK(sdlgui_handle_event(&button));
    sdlgui_render_frame();
    CHECK(!widget_input_is_focused(cell));

    CHECK(check_controller_focus()==0);
    CHECK(check_window_tabs(sdlgui_window_main(),id)==0);
    close.window.windowID=id;
    CHECK(!sdlgui_handle_event(&close));
    sdlgui_quit();
    return 0;
}

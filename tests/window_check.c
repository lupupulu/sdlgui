/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include "sdlgui.h"
#include "vwindow.h"
#include "sdlgui_app.h"
#include "sdlgui_internal.h"
#include <stdio.h>
#include <stdarg.h>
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

typedef struct {
    int confirm;
    int checked;
}vwindow_confirm_result_t;

static void on_vwindow_confirm_result(vwindow_confirm_t *view,int confirm){
    vwindow_confirm_result_t *result=view->data;
    result->confirm=confirm;
    result->checked=view->checkbox!=NULL&&view->checkbox->on;
}

static void on_vwindow_message_box(vwindow_message_box_t *view,int confirm){
    int *result=view->data;
    *result=confirm;
}

static void probe_drop(const SDL_Event *event,void *data){
    if(event->type==SDL_EVENT_DROP_FILE){
        *(layout_window_t **)data=sdlgui_window_current();
    }
}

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
        layout_root_get(),120,30,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,"",font,0xffffffff,32,NULL,NULL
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
        layout_root_get(),ALIGN_POS_CENTER,ALIGN_SIZE_FIXED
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
    layout_window_t *received=NULL;
    sdlgui_set_drop_callback(probe_drop,&received);
    SDL_Event drop={.drop={.type=SDL_EVENT_DROP_FILE,.windowID=SDL_GetWindowID(sdlgui_get_window())}};
    CHECK(sdlgui_window_set_current(main_window));
    CHECK(sdlgui_handle_event(&drop)&&received==other&&sdlgui_window_current()==main_window);
    CHECK(sdlgui_window_set_current(other));
    sdlgui_set_drop_callback(NULL,NULL);
    widget_controller_point_t *other_point=widget_controller_point_create(
        layout_root_get(),ALIGN_POS_CENTER,ALIGN_SIZE_FIXED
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
        LAYOUT_SUBWINDOW_DISMISS_NONE,321,80.0f,60.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL&&subwindow->duration==321);
    /* 误挂到第一层的子布局在更新时转入第二层内容布局。 */
    layout_rect_t *misplaced=layout_rect_create(&subwindow->l.l,10.0f,10.0f,
        ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED,0xFFFFFFFF);
    CHECK(misplaced!=NULL);
    subwindow->progress=0.5f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);
    CHECK(misplaced->l.parent==(sublayout_t *)subwindow->content);
    CHECK(subwindow->l.l.son_size==1&&subwindow->l.l.sons[0]==subwindow->content&&
        subwindow->content->son_size==1);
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
    layout_t *root=layout_root_get();
    layout_subwindow_t *subwindow=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_NONE,240,
        200.0f,150.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL);
    layout_t *content=layout_subwindow_get_content(subwindow);
    CHECK(content!=NULL);
    subwindow->duration=0;
    layout_subwindow_enable(subwindow);
    layout_root_update();
    CHECK(subwindow->opening&&subwindow->l.l.enable&&subwindow->l.l.active);
    CHECK(SDL_fabsf(content->width-200.0f)<0.5f&&SDL_fabsf(content->height-150.0f)<0.5f);
    CHECK(root->enable&&!root->active);

    /* 内容外点击在模式 0 不退出。 */
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(subwindow->opening);
    /* 模式 1 下点击内容区域也不退出。 */
    layout_subwindow_set_dismiss(subwindow,LAYOUT_SUBWINDOW_DISMISS_ALWAYS);
    subwindow_click(content->x+content->width/2.0f,content->y+content->height/2.0f);
    CHECK(subwindow->opening);
    /* 模式 1 点击内容外背景立即禁用。 */
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(!subwindow->opening&&!subwindow->l.l.enable&&window->state->subwindow_count==0);
    CHECK(root->enable&&root->active);
    layout_detach(&subwindow->l.l);
    layout_delete(&subwindow->l.l);

    /* 嵌套时模式 2 只在最后一层响应背景点击。 */
    layout_subwindow_t *outer=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,240,
        400.0f,300.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(outer!=NULL);
    outer->duration=0;
    layout_t *outer_content=layout_subwindow_get_content(outer);
    layout_subwindow_t *inner=layout_subwindow_create(outer_content,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_ALWAYS,240,
        100.0f,80.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(inner!=NULL);
    inner->duration=0;
    layout_subwindow_enable(outer);
    layout_root_update();
    layout_subwindow_enable(inner);
    layout_root_update();
    CHECK(window->state->subwindow_count==2&&outer->opening&&inner->opening);

    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(outer->opening);
    layout_t *inner_content=layout_subwindow_get_content(inner);
    subwindow_click(inner_content->x+inner_content->width/2.0f,
        inner_content->y+inner_content->height/2.0f);
    CHECK(inner->opening);
    subwindow_click(outer_content->x+2.0f,outer_content->y+2.0f);
    CHECK(!inner->opening&&outer->opening);
    subwindow_click(root->x+2.0f,root->y+2.0f);
    CHECK(!outer->opening&&window->state->subwindow_count==0&&root->enable);
    layout_detach(&outer->l.l);
    layout_delete(&outer->l.l);
    return 0;
}

static int check_subwindow_fade(layout_t *root){
    SDL_Renderer *renderer=sdlgui_get_renderer();
    layout_subwindow_t *subwindow=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_NONE,240,
        80.0f,60.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED);
    CHECK(subwindow!=NULL);
    int *saved=calloc(root->son_size,sizeof(int));
    CHECK(saved!=NULL);
    for(size_t i=0;i<root->son_size;i++){
        saved[i]=root->sons[i]->enable;
        if(root->sons[i]!=(layout_t *)subwindow){
            root->sons[i]->enable=0;
        }
    }
    layout_rect_t *fill=layout_rect_create(subwindow->content,80.0f,60.0f,
        ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL,0xFF0000FF);
    CHECK(fill!=NULL);
    subwindow->l.l.enable=1;
    subwindow->progress=0.5f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);

    layout_t *content=subwindow->content;
    SDL_Rect sample={(int)(content->x+content->width/2.0f),
        (int)(content->y+content->height/2.0f),1,1};
    SDL_Rect outside={(int)(root->x+root->width/2.0f),
        (int)(root->y+root->height/2.0f),1,1};
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    layout_root_draw();
    SDL_Surface *pixel=SDL_RenderReadPixels(renderer,&sample);
    Uint8 r=0,g=0,b=0,a=0;
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(pixel);
    CHECK(r>100&&r<160&&g==0&&b==0);
    pixel=SDL_RenderReadPixels(renderer,&outside);
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(pixel);
    CHECK(r==0&&g==0&&b==0);

    subwindow->progress=1.0f;
    layout_dispatch(&subwindow->l.l,LAYOUT_EV_UPDATE);
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    layout_root_draw();
    pixel=SDL_RenderReadPixels(renderer,&sample);
    CHECK(pixel&&SDL_ReadSurfacePixel(pixel,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(pixel);
    CHECK(r==255&&g==0&&b==0);
    for(size_t i=0;i<root->son_size;i++){
        root->sons[i]->enable=(unsigned)saved[i];
    }
    free(saved);
    layout_detach(&subwindow->l.l);
    layout_delete(&subwindow->l.l);
    return 0;
}

static int check_window_tabs(layout_window_t *window,SDL_WindowID id){
    CHECK(sdlgui_window_set_current(window));
    layout_input_blur();
    CHECK(window->state->subwindows==NULL&&window->state->subwindow_count==0);

    layout_t *root=layout_root_get();
    layout_subwindow_t *outer=layout_subwindow_create(root,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,240,
        100.0f,100.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    CHECK(outer!=NULL);
    layout_subwindow_t *inner=layout_subwindow_create(
        layout_subwindow_get_content(outer),
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,240,
        100.0f,100.0f,ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL);
    CHECK(inner!=NULL);
    layout_subwindow_enable(outer);
    CHECK(window->state->subwindow_count==1&&window->state->subwindows[0]==outer);
    layout_subwindow_enable(inner);
    CHECK(window->state->subwindow_count==2&&window->state->subwindows[0]==outer&&
        window->state->subwindows[1]==inner);

    /* 中间子窗口禁用后，后面的子窗口前移保持紧凑。 */
    layout_subwindow_disable(outer);
    CHECK(window->state->subwindow_count==1&&window->state->subwindows[0]==inner);
    CHECK(window->state->subwindows[1]==NULL);
    CHECK(!outer->opening&&inner->opening);

    /* Android 返回键先关闭最后打开的子窗口。 */
    SDL_Event back={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=id,.key=SDLK_AC_BACK}};
    CHECK(sdlgui_handle_event(&back));
    CHECK(window->state->subwindow_count==0&&!inner->opening);
    CHECK(window->state->subwindows[0]==NULL);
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

static int check_vwindow(layout_window_t *main,SDL_WindowID id){
    CHECK(sdlgui_window_set_current(main));

    /* 宽模式创建独立窗口。 */
    vwindow_t *wide=vwindow_create(sizeof(vwindow_t),layout_root_get(),
        "vwindow",SDL_WINDOW_HIDDEN,280,180,
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,
        320.0f,200.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(wide!=NULL);
    CHECK(!vwindow_is_embedded(wide));
    CHECK(wide->background!=NULL&&wide->background->border_color==0);
    vwindow_set_force_border(wide,1);
    CHECK(wide->background->border_color!=0);
    vwindow_set_force_border(wide,0);
    CHECK(wide->background->border_color==0);
    layout_window_t *window=vwindow_window(wide);
    CHECK(window==(layout_window_t *)wide&&layout_is(wide,LAYOUT_WINDOW));
    CHECK(window->owned_storage&&window->l.window_id!=id);
    int min_width=0,min_height=0;
    SDL_GetWindowMinimumSize(window->window,&min_width,&min_height);
    CHECK(min_width==280&&min_height==180);
    CHECK(vwindow_root(wide)==sdlgui_window_root(window));
    CHECK(vwindow_set_current(wide));
    layout_root_update();
    CHECK(layout_root_width()==320.0f&&layout_root_height()==200.0f);
    SDL_WindowID wide_id=SDL_GetWindowID(sdlgui_get_window());
    CHECK(sdlgui_window_find(wide_id)==window);
    vwindow_close(wide);
    sdlgui_render_frame();
    CHECK(sdlgui_window_find(wide_id)==NULL);
    CHECK(sdlgui_window_current()==main);

    /* 宽模式文本窗口：带复选框，确认时带回勾选状态。 */
    vwindow_confirm_result_t result={.confirm=-1};
    vwindow_confirm_t *text=vwindow_confirm_create(layout_root_get(),"vwindow confirm",
        "正文内容","记住选择","取消","安装",on_vwindow_confirm_result,&result);
    CHECK(text!=NULL);
    CHECK(!vwindow_is_embedded(&text->l)&&layout_is(text,LAYOUT_WINDOW));
    CHECK(text->l.background!=NULL&&text->l.background->border_color==0&&
        text->textbox!=NULL&&text->checkbox!=NULL&&
        text->checkbox_text!=NULL&&text->cancel!=NULL&&text->confirm!=NULL);
    CHECK(vwindow_root(&text->l)==sdlgui_window_root((layout_window_t *)text));
    CHECK(vwindow_set_current(&text->l));
    layout_window_t *text_window=vwindow_window(&text->l);
    CHECK(text_window!=NULL&&text_window->forced_window_mode==LAYOUT_WINDOW_WIDE);
    layout_root_update();
    float confirm_width=theme_get_size("confirm.default_width");
    float confirm_height=theme_get_size("confirm.default_height");
    CHECK(layout_root_width()==confirm_width&&
        layout_root_height()==confirm_height&&
        layout_window_mode()==LAYOUT_WINDOW_WIDE);
    SDL_GetWindowMinimumSize(sdlgui_get_window(),&min_width,&min_height);
    CHECK(min_width==(int)theme_get_size("confirm.min_width")&&
        min_height==(int)theme_get_size("confirm.min_height"));
    layout_t *toggle=(layout_t *)text->checkbox->l.l.parent;
    CHECK(layout_is(toggle,WIDGET_CHECKBOX_TEXT)&&
        toggle->y+toggle->height<=layout_base(text->cancel)->y);
    SDL_SetWindowSize(sdlgui_get_window(),320,200);
    layout_root_update();
    CHECK(layout_window_mode()==LAYOUT_WINDOW_WIDE);
    SDL_SetWindowSize(sdlgui_get_window(),
        (int)confirm_width,(int)confirm_height);
    layout_root_update();
    SDL_WindowID text_id=SDL_GetWindowID(sdlgui_get_window());
    sdlgui_render_frame();
    subwindow_click(text->checkbox_text->x+text->checkbox_text->width/2.0f,
        text->checkbox_text->y+text->checkbox_text->height/2.0f);
    CHECK(text->checkbox->on);
    layout_t *confirm=layout_base(text->confirm);
    subwindow_click(confirm->x+confirm->width/2.0f,confirm->y+confirm->height/2.0f);
    CHECK(result.confirm==1&&result.checked==1);
    sdlgui_render_frame();
    CHECK(sdlgui_window_find(text_id)==NULL);
    CHECK(sdlgui_window_current()==main);

    /* 宽模式基础消息框：单条消息和取消/确认按钮。 */
    int box_result=-1;
    vwindow_message_box_t *box=vwindow_message_box_create(layout_root_get(),
        "vwindow message","消息内容","取消","确认",on_vwindow_message_box,&box_result);
    CHECK(box!=NULL);
    CHECK(!vwindow_is_embedded(&box->l)&&layout_is(box,LAYOUT_WINDOW));
    CHECK(box->l.background!=NULL&&box->l.background->border_color==0&&
        box->message!=NULL&&box->cancel!=NULL&&box->confirm!=NULL);
    CHECK(vwindow_root(&box->l)==sdlgui_window_root((layout_window_t *)box));
    CHECK(vwindow_set_current(&box->l));
    layout_window_t *box_window=vwindow_window(&box->l);
    CHECK(box_window!=NULL&&box_window->forced_window_mode==LAYOUT_WINDOW_WIDE);
    layout_root_update();
    float box_width=theme_get_size("message_box.width");
    float box_height=layout_root_height();
    CHECK(layout_root_width()==box_width&&
        box_height>layout_base(box->confirm)->height&&
        layout_window_mode()==LAYOUT_WINDOW_WIDE);
    CHECK((SDL_GetWindowFlags(sdlgui_get_window())&SDL_WINDOW_RESIZABLE)==0);
    SDL_GetWindowMinimumSize(sdlgui_get_window(),&min_width,&min_height);
    CHECK(min_width==(int)box_width&&min_height==(int)box_height);
    SDL_WindowID box_id=SDL_GetWindowID(sdlgui_get_window());
    layout_t *box_confirm=layout_base(box->confirm);
    subwindow_click(box_confirm->x+box_confirm->width/2.0f,
        box_confirm->y+box_confirm->height/2.0f);
    CHECK(box_result==1);
    sdlgui_render_frame();
    CHECK(sdlgui_window_find(box_id)==NULL);
    CHECK(sdlgui_window_current()==main);

    /* 消息框高度随文本自适应。 */
    int long_result=-1;
    vwindow_message_box_t *long_box=vwindow_message_box_create(layout_root_get(),
        "vwindow long message","第一行\n第二行\n第三行\n第四行\n第五行","取消","确认",
        on_vwindow_message_box,&long_result);
    CHECK(long_box!=NULL);
    CHECK(!vwindow_is_embedded(&long_box->l));
    CHECK(vwindow_set_current(&long_box->l));
    layout_root_update();
    CHECK(layout_root_width()==box_width&&layout_root_height()>box_height);
    SDL_WindowID long_id=SDL_GetWindowID(sdlgui_get_window());
    layout_t *long_confirm=layout_base(long_box->confirm);
    subwindow_click(long_confirm->x+long_confirm->width/2.0f,
        long_confirm->y+long_confirm->height/2.0f);
    CHECK(long_result==1);
    sdlgui_render_frame();
    CHECK(sdlgui_window_find(long_id)==NULL);
    CHECK(sdlgui_window_current()==main);

    /* 窄模式在主窗口根布局上创建内嵌子窗口。 */
    layout_window_t *narrow=sdlgui_window_create("narrow",320,200,SDL_WINDOW_HIDDEN);
    CHECK(narrow!=NULL);
    SDL_WindowID narrow_id=narrow->l.window_id;
    CHECK(sdlgui_window_set_current(narrow)&&narrow->window_mode==LAYOUT_WINDOW_NARROW);
    narrow->forced_window_mode=LAYOUT_WINDOW_WIDE;
    layout_root_update();
    CHECK(layout_window_mode()==LAYOUT_WINDOW_WIDE);
    narrow->forced_window_mode=LAYOUT_WINDOW_NARROW;
    layout_root_update();
    CHECK(layout_window_mode()==LAYOUT_WINDOW_NARROW);
    narrow->forced_window_mode=LAYOUT_WINDOW_AUTO;
    layout_root_update();
    CHECK(layout_window_mode()==LAYOUT_WINDOW_NARROW);
    CHECK(sdlgui_window_set_current(main));
    vwindow_t *embedded=vwindow_create(sizeof(vwindow_t),sdlgui_window_root(narrow),
        "narrow vwindow",0,0,0,LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,
        200.0f,150.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED);
    CHECK(embedded!=NULL);
    CHECK(vwindow_is_embedded(embedded));
    CHECK(embedded->background!=NULL&&embedded->background->border_color!=0);
    layout_subwindow_t *subwindow=(layout_subwindow_t *)embedded;
    CHECK(layout_is(embedded,LAYOUT_SUBWINDOW)&&layout_is(embedded,LAYOUT_RECT));
    CHECK(vwindow_window(embedded)==narrow);
    CHECK(vwindow_root(embedded)==layout_subwindow_get_content(subwindow));
    CHECK(narrow->state->subwindow_count==1&&narrow->state->subwindows[0]==subwindow);
    CHECK(subwindow->opening);
    CHECK(vwindow_set_current(embedded));
    layout_root_update();
    layout_t *content=vwindow_root(embedded);
    CHECK(content!=NULL&&SDL_fabsf(content->width-200.0f)<0.5f&&
        SDL_fabsf(content->height-150.0f)<0.5f);
    /* 只有宽高都小于父布局时才绘制边框。 */
    content->align_size=ALIGN_SIZE(ALIGN_SCALE,ALIGN_FIXED,1.0f,0.0f);
    layout_root_update();
    CHECK(embedded->background->border_color==0);
    content->align_size=ALIGN_SIZE(ALIGN_FIXED,ALIGN_SCALE,0.0f,1.0f);
    layout_root_update();
    CHECK(embedded->background->border_color==0);
    content->align_size=ALIGN_SIZE_SCALE(0.5f,0.5f);
    layout_root_update();
    CHECK(embedded->background->border_color!=0);
    subwindow->duration=0;
    vwindow_close(embedded);
    layout_root_update();
    CHECK(!subwindow->opening&&!subwindow->l.l.enable&&narrow->state->subwindow_count==0);

    /* 窄模式文本窗口：从下向上进入，checkbox 传 NULL 时不创建。 */
    result=(vwindow_confirm_result_t){.confirm=-1};
    vwindow_confirm_t *narrow_text=vwindow_confirm_create(sdlgui_window_root(narrow),
        "narrow confirm","正文内容",NULL,"取消","确认",
        on_vwindow_confirm_result,&result);
    CHECK(narrow_text!=NULL);
    CHECK(vwindow_is_embedded(&narrow_text->l));
    CHECK(narrow_text->l.background!=NULL&&
        narrow_text->l.background->border_color==0&&
        narrow_text->textbox!=NULL&&narrow_text->checkbox==NULL&&
        narrow_text->checkbox_text==NULL&&
        narrow_text->cancel!=NULL&&narrow_text->confirm!=NULL);
    vwindow_set_force_border(&narrow_text->l,1);
    CHECK(narrow_text->l.background->border_color!=0);
    vwindow_set_force_border(&narrow_text->l,0);
    CHECK(narrow_text->l.background->border_color==0);
    layout_subwindow_t *text_subwindow=(layout_subwindow_t *)narrow_text;
    CHECK(text_subwindow->enter==LAYOUT_SUBWINDOW_ENTER_BOTTOM);
    CHECK(vwindow_root(&narrow_text->l)==
        layout_subwindow_get_content(text_subwindow));
    CHECK(vwindow_set_current(&narrow_text->l));
    text_subwindow->duration=0;
    layout_root_update();
    layout_t *narrow_confirm=layout_base(narrow_text->confirm);
    subwindow_click(narrow_confirm->x+narrow_confirm->width/2.0f,
        narrow_confirm->y+narrow_confirm->height/2.0f);
    CHECK(result.confirm==1&&result.checked==0);
    layout_root_update();
    CHECK(!text_subwindow->opening&&!text_subwindow->l.l.enable&&
        narrow->state->subwindow_count==0);

    /* 窄模式基础消息框从下向上进入，取消按钮返回 0。 */
    box_result=-1;
    vwindow_message_box_t *narrow_box=vwindow_message_box_create(
        sdlgui_window_root(narrow),"narrow message","消息内容","取消","确认",
        on_vwindow_message_box,&box_result);
    CHECK(narrow_box!=NULL&&vwindow_is_embedded(&narrow_box->l));
    CHECK(narrow_box->l.background!=NULL&&
        narrow_box->l.background->border_color!=0&&
        narrow_box->message!=NULL&&
        narrow_box->cancel!=NULL&&narrow_box->confirm!=NULL);
    layout_subwindow_t *box_subwindow=(layout_subwindow_t *)narrow_box;
    CHECK(box_subwindow->enter==LAYOUT_SUBWINDOW_ENTER_BOTTOM);
    CHECK(box_subwindow->duration==0);
    CHECK(vwindow_set_current(&narrow_box->l));
    layout_root_update();
    layout_t *narrow_box_root=vwindow_root(&narrow_box->l);
    float box_offset=theme_get_size("message_box.max_width_offset");
    CHECK(narrow_box_root!=NULL&&
        SDL_fabsf(narrow_box_root->width-narrow->l.width*box_offset)<0.5f&&
        narrow_box_root->height>layout_base(narrow_box->confirm)->height);
    layout_t *narrow_cancel=layout_base(narrow_box->cancel);
    subwindow_click(narrow_cancel->x+narrow_cancel->width/2.0f,
        narrow_cancel->y+narrow_cancel->height/2.0f);
    CHECK(box_result==0);
    layout_root_update();
    CHECK(!box_subwindow->opening&&!box_subwindow->l.l.enable&&
        narrow->state->subwindow_count==0);

    sdlgui_window_close(narrow);
    sdlgui_render_frame();
    CHECK(sdlgui_window_find(narrow_id)==NULL);
    CHECK(sdlgui_window_set_current(main));
    return 0;
}

static int sidebar_page_clears;

static int sidebar_page_event(void *p,layout_event_t ev,...){
    if(ev==LAYOUT_EV_CLEAR){
        sidebar_page_clears++;
        return 0;
    }
    return layout_default_event(p,ev);
}

static int suspend_value,suspend_count,suspend_draws,suspend_updates;

static int suspend_event(void *p,layout_event_t ev,...){
    if(ev==LAYOUT_EV_SUSPEND){
        va_list args;
        va_start(args,ev);
        suspend_value=va_arg(args,int);
        va_end(args);
        suspend_count++;
        return 0;
    }
    if(ev==LAYOUT_EV_DRAW){
        suspend_draws++;
        return 0;
    }
    if(ev==LAYOUT_EV_UPDATE){
        suspend_updates++;
    }
    return layout_default_event(p,ev);
}

static int check_sidebar_suspend(void){
    layout_t *a=layout_create(sizeof(layout_t),NULL,0,0,suspend_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    layout_t *b=layout_create(sizeof(layout_t),NULL,0,0,NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(a&&b);
    widget_sidebar_item_t items[]={
        {.text="A",.layout=a},
        {.text="B",.layout=b}
    };
    widget_sidebar_t *view=widget_sidebar_create(
        layout_root_get(),ALIGN_POS_CENTER,ALIGN_SIZE_FILL,0,"Test",items,2
    );
    CHECK(view&&view->tabs->pages[0]==a&&view->tabs->pages[1]==b);
    CHECK(a->active&&a->enable&&!b->active&&!b->enable&&suspend_count==1&&!suspend_value);
    widget_tabs_select(view->tabs,1);
    CHECK(!a->active&&a->enable&&b->active&&b->enable&&suspend_count==2&&suspend_value==1);
    int before=suspend_updates;
    layout_root_update();
    layout_root_draw();
    CHECK(suspend_updates>before&&!suspend_draws);
    widget_sidebar_item_t reversed[]={items[1],items[0]};
    CHECK(widget_sidebar_set_items(view,reversed,2)&&view->tabs->now_page==0&&suspend_count==2);
    CHECK(!widget_sidebar_add_item(view,&items[0]));
    widget_tabs_select(view->tabs,1);
    CHECK(a->active&&!b->active&&!b->enable&&suspend_count==3&&!suspend_value);
    layout_root_update();
    layout_root_draw();
    CHECK(suspend_draws==1);
    a->enable=0;
    widget_tabs_select(view->tabs,0);
    widget_tabs_select(view->tabs,1);
    CHECK(!a->enable&&a->active);
    layout_t *replacement=layout_create(sizeof(layout_t),NULL,0,0,NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(replacement);
    widget_sidebar_item_t item={.text="New",.layout=replacement};
    CHECK(widget_sidebar_set_item(view,1,&item));
    CHECK(view->tabs->pages[1]==replacement&&replacement->active&&replacement->enable);
    layout_detach(&view->l);
    layout_delete(&view->l);
    return 0;
}

static int check_sidebar_items(void){
    widget_sidebar_item_t items[]={
        {.text="A",.icon="lost"},
        {.text="B",.icon="lost"},
        {.text="C",.icon="lost"}
    };
    widget_sidebar_t *view=widget_sidebar_create(
        layout_root_get(),ALIGN_POS_CENTER,ALIGN_SIZE_FILL,0,"Test",NULL,0
    );
    CHECK(view&&view->count==0);
    widget_tabs_t *tabs=view->tabs;
    CHECK(widget_sidebar_set_items(view,items,3)&&tabs->page_count==3);
    layout_t *pages[3];
    for(size_t i=0;i<3;i++){
        pages[i]=layout_create(sizeof(layout_t),NULL,10,10,sidebar_page_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
        CHECK(pages[i]);
        widget_set_tab(tabs,pages[i],i);
    }
    widget_tabs_select(tabs,1);
    CHECK(!widget_sidebar_set_item(view,3,items)&&!widget_sidebar_remove_item(view,SIZE_MAX));
    CHECK(!widget_sidebar_add_item(view,NULL)&&!widget_sidebar_set_items(view,NULL,1));
    CHECK(!widget_sidebar_set_items(view,items,SIZE_MAX)&&view->count==3&&tabs->now_page==1);

    char name[]="New";
    widget_sidebar_item_t renamed={.text=name,.icon="lost"};
    CHECK(widget_sidebar_set_item(view,1,&renamed));
    name[0]='X';
    CHECK(strcmp(view->items[1].draft->text.context,"New")==0);
    CHECK(tabs->pages[1]==pages[1]&&tabs->now_page==1&&pages[1]->active);
    CHECK(widget_sidebar_remove_item(view,0)&&sidebar_page_clears==1);
    CHECK(tabs->now_page==0&&tabs->pages[0]==pages[1]&&tabs->pages[1]==pages[2]);
    CHECK(widget_sidebar_add_item(view,&items[0])&&view->count==3&&tabs->page_count==3&&!tabs->pages[2]);
    CHECK(widget_sidebar_remove_item(view,0)&&sidebar_page_clears==2);
    CHECK(tabs->now_page==0&&tabs->pages[0]==pages[2]&&pages[2]->active&&pages[2]->enable);

    layout_t *last=layout_create(sizeof(layout_t),NULL,10,10,sidebar_page_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(last);
    widget_set_tab(tabs,last,1);
    widget_tabs_select(tabs,1);
    widget_sidebar_item_t ordered[]={items[0],items[2],items[1]};
    CHECK(widget_sidebar_set_items(view,ordered,3));
    CHECK(tabs->pages[0]==last&&tabs->pages[1]==pages[2]&&!tabs->pages[2]);
    CHECK(tabs->now_page==0&&last->active&&!pages[2]->enable&&sidebar_page_clears==2);
    CHECK(widget_sidebar_set_item(view,1,&items[0]));
    widget_sidebar_item_t duplicate[]={items[0],items[0]};
    CHECK(widget_sidebar_set_items(view,duplicate,2)&&tabs->pages[0]==last&&tabs->pages[1]==pages[2]);
    widget_tabs_select(tabs,1);
    CHECK(widget_sidebar_remove_item(view,1)&&tabs->now_page==0&&last->active&&sidebar_page_clears==3);
    CHECK(widget_sidebar_set_items(view,NULL,0)&&sidebar_page_clears==4);
    CHECK(!view->items&&!view->count&&!tabs->pages&&!tabs->page_count&&!tabs->now_page);
    CHECK(widget_sidebar_add_item(view,items)&&tabs->page_count==1&&!tabs->pages[0]);
    CHECK(widget_sidebar_add_item(view,&items[1]));
    layout_t *other=layout_create(sizeof(layout_t),NULL,10,10,sidebar_page_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    CHECK(other);
    widget_set_tab(tabs,other,1);
    CHECK(widget_sidebar_set_item(view,0,&renamed)&&tabs->now_page==0&&!other->active);
    CHECK(widget_sidebar_remove_item(view,0)&&tabs->pages[0]==other&&other->active);
    CHECK(widget_sidebar_remove_item(view,0)&&!tabs->page_count&&!view->count);
    layout_detach(&view->l);
    layout_delete(&view->l);
    CHECK(sidebar_page_clears==5);
    return 0;
}

static int check_titlebar(const char *key,const char *app){
    sdlgui_init("Title",480,320,NULL,key,app);
    char *resolved=sdlgui_theme_find_config(key);
    CHECK(resolved&&strstr(resolved,"ocean"));
    free(resolved);
    CHECK(theme_get_config_path()&&strstr(theme_get_config_path(),"ocean"));
    layout_window_t *w=sdlgui_window_main();
    int top=sdlgui_titlebar_height(w);
#if defined(SDL_PLATFORM_WINDOWS)||defined(SDL_PLATFORM_LINUX)
    CHECK(top>0&&(SDL_GetWindowFlags(w->window)&SDL_WINDOW_BORDERLESS));
    CHECK(layout_root_height()==320-top);
    SDL_Event motion={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=w->l.window_id,.x=15,.y=top+12}};
    CHECK(sdlgui_handle_event(&motion)&&sdlgui_get_mouse_y()==12);
    sdlgui_render_frame();
    CHECK(w->state->title_texture&&SDL_SetWindowTitle(w->window,"Changed"));
    sdlgui_render_frame();
    CHECK(!strcmp(w->state->title_text,"Changed"));
    SDL_ScaleMode mode;
    CHECK(SDL_GetTextureScaleMode(w->state->title_texture,&mode)&&mode==SDL_SCALEMODE_NEAREST);
    layout_root_draw();
    SDL_Rect viewport;
    CHECK(SDL_GetRenderViewport(w->renderer,&viewport)&&SDL_SetRenderViewport(w->renderer,NULL));
    SDL_Surface *sample=SDL_RenderReadPixels(w->renderer,&(SDL_Rect){.x=200,.y=10,.w=1,.h=1});
    Uint8 r,g,b,a;
    CHECK(sample&&SDL_ReadSurfacePixel(sample,0,0,&r,&g,&b,&a));
    SDL_DestroySurface(sample);
    CHECK(SDL_SetRenderViewport(w->renderer,&viewport));
    uint32_t bg=theme_get_color("color.0");
    CHECK(r==(Uint8)(bg>>24)&&g==(Uint8)(bg>>16)&&b==(Uint8)(bg>>8));
    SDL_Event click={.button={.windowID=w->l.window_id,.button=SDL_BUTTON_LEFT,.x=460,.y=15}};
    SDL_FlushEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    click.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    CHECK(sdlgui_handle_event(&click)&&!sdlgui_get_mouse_left());
    click.type=SDL_EVENT_MOUSE_BUTTON_UP;
    CHECK(sdlgui_handle_event(&click));
    SDL_Event close;
    CHECK(SDL_PeepEvents(&close,1,SDL_GETEVENT,SDL_EVENT_WINDOW_CLOSE_REQUESTED,SDL_EVENT_WINDOW_CLOSE_REQUESTED)==1);
    CHECK(close.window.windowID==w->l.window_id&&!sdlgui_handle_event(&close));
#else
    CHECK(!top&&layout_root_height()==320);
#endif
    sdlgui_quit();
    return 0;
}

int main(int argc,char **argv){
    if(argc==3){
        return check_titlebar(argv[1],argv[2]);
    }
    sdlgui_init("main",900,400,NULL,"","sdlgui-window-test");
    layout_window_t *main_window=sdlgui_window_main();
    layout_t *root=layout_root_get();
    CHECK(layout_base(main_window)==root&&layout_is(root,LAYOUT_WINDOW));
    CHECK(check_sidebar_items()==0);
    CHECK(check_sidebar_suspend()==0);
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
    if(getenv("SDLGUI_TEST_APP_HOME")){
        FILE *fp=sdlgui_app_get_data("icon/probe.svg","wb");
        CHECK(fp&&fputs(svg,fp)>=0&&fclose(fp)==0);
        SDL_Texture *app_icon=theme_obtain_icon(":probe",16);
        CHECK(app_icon&&app_icon!=icon&&theme_obtain_icon(":probe",16)==app_icon);
    }
    CHECK(icon&&SDL_GetRendererFromTexture(icon)==sdlgui_get_renderer());
    layout_input_t *first=make_input();
    CHECK(first&&layout_is(first,LAYOUT_INPUT));
    CHECK(layout_find_parent(first,LAYOUT_WINDOW)==(sublayout_t *)root);
    CHECK(!layout_is(first,TYPE_END)&&!layout_is(NULL,LAYOUT_DEFAULT));
    CHECK(strcmp(layout_type_name(first->l.type[0]),"layout_input")==0);
    CHECK(strcmp(layout_type_name(LAYOUT_DEFAULT),"layout")==0);
    CHECK(strcmp(layout_type_name(WIDGET_BUTTON),"widget_button")==0);
    CHECK(strcmp(layout_type_name(WIDGET_INPUT),"widget_input")==0);
    CHECK(strcmp(layout_type_name(SELECTION_OVERLAY),"selection_overlay")==0);
    CHECK(strcmp(layout_type_name(DRAFT_TEXT),"draft_text")==0);
    CHECK(strcmp(layout_type_name(BBOX_RRECT),"bbox_rrect")==0);
    CHECK(strcmp(layout_type_name(TYPE_END),"?")==0);
    CHECK(strcmp(layout_type_name(TYPE_USER),"user")==0);
    CHECK(widget_button_type[0]==WIDGET_BUTTON&&widget_button_type[1]==LAYOUT_BUTTON&&
        widget_button_type[2]==LAYOUT_DEFAULT&&widget_button_type[3]==TYPE_END);
    CHECK(layout_subwindow_type[0]==LAYOUT_SUBWINDOW&&layout_subwindow_type[1]==LAYOUT_RECT&&
        layout_subwindow_type[2]==LAYOUT_DEFAULT&&layout_subwindow_type[3]==TYPE_END);
    CHECK(layout_window_mode()==LAYOUT_WINDOW_WIDE);
    layout_window_t *other=sdlgui_window_create("other",320,200,SDL_WINDOW_HIDDEN);
    CHECK(other&&sdlgui_window_current()==main_window);
    CHECK(sdlgui_window_set_current(other));
    SDL_WindowID second_id=SDL_GetWindowID(sdlgui_get_window());
    CHECK(sdlgui_window_find(second_id)==other);
    CHECK(layout_root_get()==sdlgui_window_root(other));
    CHECK(layout_root_width()==320&&layout_window_mode()==LAYOUT_WINDOW_NARROW);
    SDL_Texture *second_icon=theme_obtain_icon("missing",16);
    CHECK(second_icon&&second_icon!=icon&&SDL_GetRendererFromTexture(second_icon)==sdlgui_get_renderer());
    layout_input_t *second=make_input();
    CHECK(second&&layout_find(layout_root_get(),"search")==&second->l);
    CHECK(layout_find(root,"search")==&first->l);
    CHECK(!layout_attach(&first->l,layout_root_get()));
    CHECK(!layout_attach(layout_root_get(),&second->l));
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
        probe_type,sizeof(*probe),layout_root_get(),12,12,probe_event,ALIGN_POS_FREE,ALIGN_SIZE_FIXED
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
    CHECK(check_vwindow(sdlgui_window_main(),id)==0);
    CHECK(check_window_tabs(sdlgui_window_main(),id)==0);
    close.window.windowID=id;
    CHECK(!sdlgui_handle_event(&close));
    sdlgui_quit();
    return 0;
}

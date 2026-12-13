/*
 * SDLGUI 控件展示 / 测试页
 *
 * 覆盖按钮、复选框、开关、选择器、输入框、提示消息、滚动列表与滑块，
 * 同时用于快速检查主题、字体和图标是否加载正常。
 *
 * 运行：make test（或先 make build/showcase 再手动启动）
 */
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include "sdlgui.h"

#define WINDOW_W 980.0f
#define WINDOW_H 720.0f

#define LEFT_X 40.0f
#define LIST_X 520.0f
#define LIST_Y 110.0f
#define LIST_W 420.0f
#define LIST_H 470.0f

static TTF_Font *title_font;
static TTF_Font *body_font;
static TTF_Font *subtitle_font;

static layout_list_t *demo_list;
static widget_slider_t *demo_slider;

static void place(layout_t *layout,float x,float y){
    layout->x=x;
    layout->y=y;
}

static layout_label_t *make_label(float x,float y,float w,float h,
    align_pos_t text_align,TTF_Font *font,const char *text,unsigned color){
    layout_label_t *label=layout_label_create(
        layout_root_get_layout(),
        w,h,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        text_align,
        font,text,color
    );
    if(label!=NULL){
        place(&label->l,x,y);
    }
    return label;
}

static layout_label_t *section(float x,float y,const char *text){
    return make_label(x,y,400.0f,22.0f,ALIGN_POS_LEFT,subtitle_font,text,
        theme_get_text_color(TEXT_TITLE));
}

static void on_button(int status,void *data){
    (void)status;
    sdlgui_message((const char *)data);
}

static void on_checkbox(int on,void *data){
    (void)data;
    sdlgui_message_fmt("复选框：%s",on?"已勾选":"未勾选");
}

static void on_switch(int on,void *data){
    (void)data;
    sdlgui_message_fmt("开关：%s",on?"打开":"关闭");
}

static void on_selector(size_t now,size_t from,void *data){
    static const char *names[]={"浅色","深色","跟随系统"};
    (void)from;
    (void)data;
    if(now==0){
        theme_select_slice("light");
    }else if(now==1){
        theme_select_slice("dark");
    }else{
        theme_select_system();
    }
    sdlgui_message_fmt("配色切片：%s",names[now<3?now:0]);
}

static void on_slider(float offset,void *data){
    layout_list_set_slide((layout_list_t *)data,offset);
}

static void on_input(const char *text,void *data){
    (void)data;
    sdlgui_message_fmt("输入内容：%s",text);
}

/* 列表里的每一行：交替底色 + 一行文字 */
static layout_t *make_row(int index){
    char text[96];
    layout_rect_t *row;
    layout_label_t *label;

    SDL_snprintf(text,sizeof(text),"列表项 %d —— 滚轮或右侧滑块可滚动",index+1);
    row=layout_rect_create(
        layout_root_get_layout(),
        LIST_W-16.0f,52.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        theme_get_color(index%2==0?"color.1":"color.0")
    );
    if(row==NULL){
        return NULL;
    }
    label=layout_label_create(
        row,
        LIST_W-48.0f,24.0f,
        ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,
        body_font,text,theme_get_text_color(TEXT_CONTEXT)
    );
    if(label==NULL){
        layout_delete(&row->l);
        return NULL;
    }
    return &row->l;
}

static int build_page(void){
    widget_button_t *button;
    widget_checkbox_t *checkbox;
    widget_switch_t *toggle;
    widget_selector_t *selector;
    layout_input_t *input;
    layout_rect_t *input_box;
    layout_rect_t *list_panel;
    layout_label_t *label;
    int i;

    title_font=theme_obtain_font(theme_get_font(TEXT_TITLE),theme_get_text_size(TEXT_TITLE));
    subtitle_font=theme_obtain_font(theme_get_font(TEXT_SUBTITLE),theme_get_text_size(TEXT_SUBTITLE));
    body_font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(title_font==NULL||subtitle_font==NULL||body_font==NULL){
        return 0;
    }

    make_label(LEFT_X,24.0f,900.0f,40.0f,ALIGN_POS_LEFT,title_font,
        "SDLGUI 控件展示",theme_get_text_color(TEXT_TITLE));
    make_label(LEFT_X,70.0f,900.0f,26.0f,ALIGN_POS_LEFT,subtitle_font,
        "按钮 / 复选框 / 开关 / 选择器 / 输入框 / 列表 / 滑块 / 提示消息",
        theme_get_text_color(TEXT_SUBTITLE));

    /* 按钮 */
    section(LEFT_X,110.0f,"按钮");
    button=widget_button_create(
        layout_root_get_layout(),150.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "普通按钮",on_button,"按钮被点击"
    );
    if(button==NULL){
        return 0;
    }
    place(&button->l,LEFT_X,136.0f);

    button=widget_button_create_subtitle(
        layout_root_get_layout(),190.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "副标题按钮",on_button,"副标题按钮被点击"
    );
    if(button==NULL){
        return 0;
    }
    place(&button->l,LEFT_X+166.0f,136.0f);

    /* 复选框 / 开关 */
    section(LEFT_X,198.0f,"复选框与开关");
    checkbox=widget_checkbox_create(
        layout_root_get_layout(),
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        on_checkbox,NULL
    );
    if(checkbox==NULL){
        return 0;
    }
    place(&checkbox->l,LEFT_X,224.0f);
    make_label(LEFT_X+26.0f,222.0f,200.0f,22.0f,ALIGN_POS_LEFT,body_font,
        "启用选项",theme_get_text_color(TEXT_CONTEXT));

    toggle=widget_switch_create(
        layout_root_get_layout(),
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        on_switch,NULL
    );
    if(toggle==NULL){
        return 0;
    }
    place(&toggle->l,LEFT_X+220.0f,216.0f);
    make_label(LEFT_X+220.0f+64.0f,222.0f,160.0f,22.0f,ALIGN_POS_LEFT,body_font,
        "开关",theme_get_text_color(TEXT_CONTEXT));

    /* 选择器 */
    section(LEFT_X,282.0f,"选择器（切换主题切片）");
    selector=widget_selector_create(
        layout_root_get_layout(),
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        110.0f,
        on_selector,NULL,
        "浅色","深色","跟随系统",NULL
    );
    if(selector==NULL){
        return 0;
    }
    place(&selector->l.l,LEFT_X,308.0f);

    /* 输入框 */
    section(LEFT_X,368.0f,"输入框");
    input_box=layout_rect_create(
        layout_root_get_layout(),
        420.0f,46.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        theme_get_color("button.normal")
    );
    if(input_box==NULL){
        return 0;
    }
    place(&input_box->l,LEFT_X,394.0f);

    input=layout_input_create(
        layout_root_get_layout(),
        420.0f,46.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "在这里输入文字，回车提交",
        body_font,
        theme_get_text_color(TEXT_CONTEXT),
        96,
        on_input,NULL
    );
    if(input==NULL){
        return 0;
    }
    place(&input->l,LEFT_X,394.0f);

    /* 提示消息 */
    section(LEFT_X,462.0f,"提示消息");
    button=widget_button_create(
        layout_root_get_layout(),150.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "显示提示",on_button,"这是一条 SDLGUI 提示消息"
    );
    if(button==NULL){
        return 0;
    }
    place(&button->l,LEFT_X,488.0f);

    /* 主题色板 */
    section(LEFT_X,548.0f,"主题色板");
    for(i=0;i<4;i++){
        char key[16];
        layout_rect_t *swatch;
        SDL_snprintf(key,sizeof(key),"color.%d",i);
        swatch=layout_rect_create(
            layout_root_get_layout(),
            44.0f,44.0f,
            ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            theme_get_color(key)
        );
        if(swatch==NULL){
            return 0;
        }
        place(&swatch->l,LEFT_X+60.0f*i,574.0f);
    }

    /* 列表 + 滑块 */
    section(LIST_X,84.0f,"列表与滑块");
    list_panel=layout_rect_create(
        layout_root_get_layout(),
        LIST_W,LIST_H,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        theme_get_color("color.1")
    );
    if(list_panel==NULL){
        return 0;
    }
    place(&list_panel->l,LIST_X,LIST_Y);

    demo_list=layout_list_create(
        list_panel,
        LIST_W-14.0f,LIST_H,
        ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,
        0,
        NULL
    );
    if(demo_list==NULL){
        return 0;
    }
    for(i=0;i<10;i++){
        layout_t *row=make_row(i);
        if(row==NULL||!layout_list_add(demo_list,row)){
            return 0;
        }
    }

    demo_slider=widget_slider_create(
        list_panel,
        ALIGN_POS_RIGHT,ALIGN_SIZE_FILL_HEIGHT,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        layout_list_get_content_height(demo_list),
        0,
        on_slider,demo_list
    );
    if(demo_slider==NULL){
        return 0;
    }

    label=make_label(LEFT_X,660.0f,900.0f,24.0f,ALIGN_POS_LEFT,subtitle_font,
        "Esc 退出；右侧列表可以用滚轮或滑块滚动。",
        theme_get_text_color(TEXT_SUBTITLE));
    return label!=NULL;
}

int main(void){
    int running=1;

    sdlgui_init("SDLGUI 控件展示",(int)WINDOW_W,(int)WINDOW_H,NULL,NULL);
    if(sdlgui_get_window()==NULL){
        return 1;
    }
    layout_root_update();

    if(!build_page()){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"showcase: failed to build page");
        sdlgui_quit();
        return 1;
    }
    layout_root_update();

    while(running){
        SDL_Event event;
        while(SDL_PollEvent(&event)){
            if(!sdlgui_handle_event(&event)){
                running=0;
            }
        }

        if(demo_slider!=NULL&&demo_list!=NULL){
            demo_slider->all_height=layout_list_get_content_height(demo_list);
            widget_slider_set(demo_slider,layout_list_get_slide(demo_list));
        }

        sdlgui_render_frame();
    }

    sdlgui_quit();
    return 0;
}

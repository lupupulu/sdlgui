/*
 * SDLGUI 控件展示 / 测试页
 *
 * 覆盖按钮、复选框、开关、选择器、输入框、提示消息、滚动列表、滑块与手柄光标，
 * 同时用于快速检查主题、字体和图标是否加载正常。
 *
 * 页面按窗口宽度重排：宽窗口左右两栏，窄窗口（手机竖屏）单列，
 * 内容超出时整页可以上下滚动。
 *
 * 运行：make test（或先 make build/showcase 再手动启动）
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdlgui.h"
#include "sdlgui_app.h"
#include "vwindow.h"
#include "sdlgui_internal.h"

#ifdef SDL_PLATFORM_ANDROID
/* 由 build/android_assets.c 生成，清单来自 assets 目录 */
extern const char *const sdlgui_showcase_assets[];
#endif

#define WINDOW_W 980.0f
#define WINDOW_H 720.0f

#define ROW_COUNT 10
#define SWATCH_COUNT 4
#define VLIST_COUNT 50000
#define VLIST_MAX_GENERATED 12

typedef struct {
    layout_t l;                     /* 整页内容容器，作为 tab 的子布局 */
    layout_tab_t *tab;

    layout_label_t *title;
    layout_label_t *subtitle;

    layout_label_t *button_section;
    widget_button_icon_t *icon_button;
    widget_button_t *window_button;
    widget_button_t *html_button;
    widget_button_t *subtitle_button;
    widget_button_t *text_window_button;
    widget_button_t *message_box_button;

    layout_label_t *checkbox_section;
    widget_checkbox_text_t *checkbox_text;
    widget_control_bar_t *bars[3];
    widget_switch_t *switch_widget;
    layout_label_t *switch_label;
    widget_switch_t *disabled_switch;
    layout_label_t *disabled_label;

    widget_progress_t *progress;
    widget_progress_t *installing;
    layout_label_t *progress_label;
    layout_label_t *installing_label;
    layout_label_t *selector_section;
    widget_selector_t *selector;

    layout_label_t *input_section;
    widget_input_t *input;
    widget_file_input_t *file_input;
    widget_table_t *table;

    layout_label_t *item_section;
    widget_item_list_t *item_list;
    widget_item_t *item_tab_row;
    layout_subwindow_t *item_tab;
    layout_rect_t *item_tab_background;
    layout_label_t *item_tab_title;
    widget_button_t *item_tab_back;

    layout_label_t *vlist_section;
    layout_vlist_t *vlist;

    layout_label_t *message_section;
    widget_button_t *message_button;

    widget_button_t *menu_button;
    widget_menu_t *menu;

    layout_label_t *swatch_section;
    layout_rect_t *swatches[SWATCH_COUNT];

    layout_label_t *list_section;
    layout_rect_t *list_panel;
    layout_list_t *list;
    widget_slider_t *slider;

    layout_label_t *examples[3];
    layout_label_t *footer;

    layout_t *rows[ROW_COUNT];
    layout_label_t *row_labels[ROW_COUNT];

    int wide;
}showcase_t;

static showcase_t *showcase;
static widget_controller_point_t *showcase_point;
static TTF_Font *title_font;
static TTF_Font *body_font;
static TTF_Font *subtitle_font;

/* 主题切片切换只重建页面；手柄光标挂在根布局上，保留位置和输入状态，只刷新主题参数。 */
static void showcase_point_theme(void){
    if(showcase_point==NULL){
        return;
    }
    showcase_point->outer_color=theme_color_or("controller_point.outer",theme_get_text_color(TEXT_CONTEXT));
    showcase_point->inner_color=theme_color_or("controller_point.inner",theme_get_text_color(TEXT_CONTEXT));
    showcase_point->confirm_color=theme_color_or("controller_point.confirm",theme_get_color("color.2"));
    showcase_point->speed=theme_get_size("controller_point.speed");
    if(showcase_point->speed<=0.0f){
        showcase_point->speed=600.0f;
    }
    showcase_point->scroll_speed=theme_get_size("controller_point.scroll_speed");
    if(showcase_point->scroll_speed<=0.0f){
        showcase_point->scroll_speed=10.0f;
    }
    showcase_point->animation_time=theme_get_time("controller_point.animation_time");
}

static void set_box(layout_t *l,float x,float y,float width,float height){
    l->x=x;
    l->y=y;
    l->width=width;
    l->height=height;
}

static void set_label_box(layout_label_t *label,float x,float y,float width,float height){
    set_box(&label->l,x,y,width,height);
}

/* 消息开关打开时才显示各个测试回调产生的消息。 */
static int showcase_messages=1;

static void on_button(int status,void *data){
    (void)status;
    if(showcase_messages){
        sdlgui_message((const char *)data);
    }
}

static void on_close_window(int status,void *data){
    (void)status;
    sdlgui_window_close((layout_window_t *)data);
}

static void on_text_window(vwindow_confirm_t *window,int confirm){
    if(showcase_messages){
        sdlgui_message_fmt("文本确认窗口：%s%s",confirm?"确认":"取消",
            window!=NULL&&window->checkbox!=NULL&&window->checkbox->on?"（已勾选）":"");
    }
}

static void on_text_window_open(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    (void)data;
    vwindow_confirm_t *window=vwindow_confirm_create(layout_root_get(),
        "文本确认",
        "这是一个文本确认窗口。\n\n可以滚动和选择文字。",
        "记住这个选择","取消","确认",on_text_window,NULL);
    if(window==NULL){
        sdlgui_message_fmt("无法打开文本确认窗口：%s",SDL_GetError());
    }
}

static void on_message_box(vwindow_message_box_t *window,int confirm){
    (void)window;
    if(showcase_messages){
        sdlgui_message_fmt("消息框：%s",confirm?"确认":"取消");
    }
}

static void on_message_box_open(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    (void)data;
    vwindow_message_box_t *box=vwindow_message_box_create(layout_root_get(),
        "消息框","这是一个基础消息框。","取消","确认",on_message_box,NULL);
    if(box==NULL){
        sdlgui_message_fmt("无法打开消息框：%s",SDL_GetError());
    }
}

/* 按事件所属窗口分发，多个阅读窗口各自维护导航状态。 */
static int showcase_sidebar_event(const SDL_Event *event){
    SDL_Window *target=SDL_GetWindowFromEvent(event);
    if(target==NULL){
        return 0;
    }
    layout_window_t *window=sdlgui_window_find(SDL_GetWindowID(target));
    layout_window_t *previous=sdlgui_window_current();
    if(window==NULL||window==sdlgui_window_main()||!sdlgui_window_set_current(window)){
        return 0;
    }
    layout_t *sidebar=layout_find(layout_root_get(),"reading-sidebar");
    int handled=layout_is(sidebar,WIDGET_SIDEBAR)&&widget_sidebar_handle_event((widget_sidebar_t *)sidebar,event);
    sdlgui_window_set_current(previous);
    return handled;
}

static void set_switch_immediate(widget_switch_t *sw,int on);

static void on_sidebar_collapsible(int on,void *data){
    widget_sidebar_set_collapsible(data,on);
}

static void on_path_selected(void *button,char *path){
    layout_t *page=(layout_t *)layout_base(button)->parent;
    widget_textbox_t *result=(widget_textbox_t *)layout_find(page,"selected-path");
    if(result!=NULL){
        widget_textbox_set_text(result,path);
    }
}

static int showcase_picker_page(layout_t *page){
    float y=10.0f;
    widget_button_icon_t *folder=widget_button_icon_folder_create(
        page,32,ALIGN_POS(ALIGN_START,ALIGN_START,12,y),ALIGN_SIZE_FIXED,on_path_selected
    );
    layout_label_t *folder_label=layout_label_create(
        page,150,32,ALIGN_POS(ALIGN_START,ALIGN_START,52,y),ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"选择文件夹",theme_get_text_color(TEXT_CONTEXT)
    );
    widget_textbox_t *result=widget_textbox_create(
        page,460,180,ALIGN_POS(ALIGN_START,ALIGN_START,12,y+40),ALIGN_SIZE_OFFSET(-24,-y-52),
        "选择的路径会显示在这里。"
    );
    widget_button_icon_t *save=widget_button_icon_save_create(
        page,32,ALIGN_POS(ALIGN_START,ALIGN_START,204,y),ALIGN_SIZE_FIXED,on_path_selected
    );
    layout_label_t *save_label=layout_label_create(
        page,150,32,ALIGN_POS(ALIGN_START,ALIGN_START,244,y),ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"选择保存路径",theme_get_text_color(TEXT_CONTEXT)
    );
    if(!save||!save_label||!folder||!folder_label||!result){
        return 0;
    }
    result->l.name="selected-path";
    layout_base(folder)->name="pick-folder";
    return 1;
}

static void showcase_html_link(const char *href,void *data){
    widget_html_t *view=data;
    if(!strcmp(href,"#top")){
        view->offset=0;
    }else if(!strcmp(href,"#bottom")){
        view->offset=SDL_max(0,view->content_height-view->l.height);
    }
}

static int showcase_html_page(layout_t *page){
    widget_html_t *view=widget_html_create(
        page,460,240,ALIGN_POS(ALIGN_START,ALIGN_START,16,12),ALIGN_SIZE_OFFSET(-32,-24),
        _("<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
        "<title>HTML 测试 · SDLGUI</title></head><body><a href='#bottom'>跳到页尾</a>"
        "<h1>一级标题</h1><h2>二级标题</h2><h3>三级标题</h3>"
        "<h4>四级标题</h4><h5>五级标题</h5><h6>六级标题</h6><hr>"
        "<p>这段文字包含<strong>粗体</strong>、<em>斜体</em>、<del>删除线</del>和"
        "<strong><em>粗斜体</em></strong>。拖动窗口边缘，观察文字如何随宽度换行。</p>"
        "<blockquote>引用可以包含行内代码，例如 <code>html_t</code>。</blockquote>"
        "<h2>列表</h2><ol><li>读入 HTML 文本</li><li>创建控件</li><li>释放原始节点树</li></ol>"
        "<ul><li>缩窄窗口查看自动换行</li><li>滚动鼠标滚轮查看其余内容</li></ul>"
        "<h2>代码与转义</h2><pre><code>if(doc){\n    html_unload(doc);\n}</code></pre>"
        "<p>HTML 实体：&lt;strong&gt; &amp; &lt;/strong&gt;<br>反斜杠原文：\\*text\\*</p>"
        "<h2>图片</h2><img src='tests/html_sample.svg' alt='山景示例图'>"
        "<p>无图片时显示替代文字：<img alt='山景示例图'></p>"
        "<p>缩略图与内联 SVG</p><img src='tests/html_sample.svg' width='82' alt='缩略图'>"
        "<svg viewBox='0 0 40 40' width='32' height='32'><circle cx='20' cy='20' r='18' fill='#258778'/>"
        "<path d='M10 20 L17 27 L30 13' fill='none' stroke='#ffffff' stroke-width='4'/></svg>"
        "<h2>多语言</h2><p lang='ja'>こんにちは、世界。</p><p lang='ko'>안녕하세요, 세계!</p>"
        "<p lang='fr'>Bonjour le monde !</p><p lang='ru'>Привет, мир!</p>"
        "<p lang='ar' dir='rtl'>مرحبا بالعالم</p><p lang='he' dir='auto'>שלום עולם</p>"
        "<a href='#top'>返回顶部</a></body></html>")
    );
    if(!view){
        return 0;
    }
    if(view->title&&*view->title){
        SDL_SetWindowTitle(sdlgui_get_window(),view->title);
    }
    view->l.name="html-sample";
    view->on_link=showcase_html_link;
    view->data=view;
    return 1;
}

static void on_html_open(int status,void *data){
    (void)status;
    (void)data;
    layout_window_t *previous=sdlgui_window_current();
    layout_window_t *window=sdlgui_window_create(_("HTML 测试"),640,480,SDLGUI_DEFAULT_WINDOW_FLAG);
    int ok=window&&sdlgui_window_set_current(window)&&showcase_html_page(layout_root_get());
    if(ok){
        sdlgui_set_min_window_size(260,180);
    }
    sdlgui_window_set_current(previous);
    if(!ok){
        sdlgui_window_close(window);
        sdlgui_message(_("无法打开 HTML 测试页"));
    }
}

static void on_open_window(int status,void *data){
    (void)status;
    (void)data;
    layout_window_t *previous=sdlgui_window_current();
    layout_window_t *window=sdlgui_window_create(
        "SDLGUI 文本阅读",692,320,SDLGUI_DEFAULT_WINDOW_FLAG
    );
    if(!window||!sdlgui_window_set_current(window)){
        sdlgui_window_close(window);
        sdlgui_message_fmt("无法打开新窗口：%s",SDL_GetError());
        return;
    }

    sdlgui_set_min_window_size(300,210);
    layout_t *root=layout_root_get();
    root->name="showcase-window";
    widget_sidebar_item_t items[]={
        {.text="阅读",.icon="copy"},
        {.text="使用说明",.icon="info"},
        {.text="选择路径",.icon="folder"}
    };
    enum{PAGE_COUNT=sizeof(items)/sizeof(items[0])};
    layout_t *pages[PAGE_COUNT];
    for(size_t i=0;i<PAGE_COUNT;i++){
        items[i].layout=pages[i]=layout_create(sizeof(layout_t),root,0,0,NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
        if(pages[i]==NULL){
            goto fail;
        }
    }
    widget_sidebar_t *sidebar=widget_sidebar_create(
        root,ALIGN_POS_CENTER,ALIGN_SIZE_FILL,320.0f,"文本阅读",items,PAGE_COUNT
    );
    if(sidebar==NULL){
        goto fail;
    }
    sidebar->l.name="reading-sidebar";
    if(sidebar->tabs->page_count!=PAGE_COUNT||!showcase_picker_page(pages[2])){
        goto fail;
    }
    TTF_Font *font=theme_obtain_font(theme_get_font(TEXT_TITLE),theme_get_text_size(TEXT_TITLE));
    layout_label_t *title=layout_label_create(
        pages[0],260,32,ALIGN_POS(ALIGN_CENTER,ALIGN_START,0,8),ALIGN_SIZE_FIXED,
        ALIGN_POS_CENTER,font,"只读文本框",theme_get_text_color(TEXT_TITLE)
    );
    widget_textbox_t *box=widget_textbox_create(
        pages[0],460,210,ALIGN_POS(ALIGN_START,ALIGN_START,18,48),ALIGN_SIZE_OFFSET(-36,-112),
        "在这里试试拖选文字，然后右键复制。文本可以选择，但不能编辑。\n\n"
        "一、阅读长文\n"
        "使用鼠标滚轮或拖动右侧滑块，查看下方的段落。调整窗口宽度，观察同一段文字如何重新换行。\n\n"
        "二、复制选区\n"
        "从第一行拖到下一行，选择一段文字。双击可以选择一个词。按 Ctrl 或 Command 加 A 选择全文，再按 Ctrl 或 Command 加 C 复制。\n\n"
        "三、保留原文\n"
        "这里的换行只影响显示。复制时会保留原文中的空行，不会把自动换行写入剪贴板。\n\n"
        "四、独立窗口\n"
        "返回主窗口，再打开一个阅读窗口。两个窗口可以停在不同的段落，关闭其中一个不会影响另一个。\n\n"
        "已经读到最后一行。"
    );
    widget_button_t *close=widget_button_create(
        pages[0],150,ALIGN_POS(ALIGN_CENTER,ALIGN_END,0,-16),ALIGN_SIZE_FIXED,
        "关闭窗口",on_close_window,window
    );
    widget_switch_t *allow=widget_switch_create(
        pages[1],ALIGN_POS(ALIGN_START,ALIGN_START,18,16),ALIGN_SIZE_FIXED,on_sidebar_collapsible,sidebar
    );
    if(allow==NULL){
        goto fail;
    }
    layout_base(allow)->name="sidebar-collapsible";
    set_switch_immediate(allow,1);
    layout_label_t *caption=layout_label_create(
        pages[1],150,28,ALIGN_POS(ALIGN_START,ALIGN_START,28+layout_base(allow)->width,14),ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"允许收起和展开",theme_get_text_color(TEXT_CONTEXT)
    );
    widget_textbox_t *help=widget_textbox_create(
        pages[1],460,210,ALIGN_POS(ALIGN_START,ALIGN_START,18,56),ALIGN_SIZE_OFFSET(-36,-74),
        "使用说明\n\n点击左上角的图标收起侧栏，再点一次展开。\n\n"
        "缩窄窗口后，展开的侧栏会覆盖正文。收起侧栏即可返回当前页面。\n\n"
        "选择「阅读」可继续阅读和复制文本。"
    );
    if(!title||!box||!close||!help||!caption){
        goto fail;
    }
    box->l.name="reading";
    layout_base(close)->name="close";
    sdlgui_window_set_current(previous);
    return;

fail:
    sdlgui_window_set_current(previous);
    sdlgui_window_close(window);
    sdlgui_message("无法创建子窗口控件");
}

static void on_checkbox(int on,void *data){
    (void)data;
    if(showcase_messages){
        sdlgui_message_fmt("复选框：%s",on?"已勾选":"未勾选");
    }
}

static void on_switch(int on,void *data){
    (void)data;
    showcase_messages=on?1:0;
}

/* 直接设置开关状态，不播放切换动画；用于初始化和重建页面时恢复状态。 */
static void set_switch_immediate(widget_switch_t *sw,int on){
    if(sw==NULL){
        return;
    }
    sw->on=on?1u:0u;
    sw->progress=on?1.0f:0.0f;
    sw->start_progress=sw->progress;
    layout_set_animation(layout_base(sw),0);
    layout_dispatch(sw,LAYOUT_EV_UPDATE);
}

static int rebuild_requested=0;
/* 启动时主题跟随系统，所以选择器默认停在“跟随系统”这一项。 */
static size_t theme_index=2;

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
    /* 控件的颜色/字体是创建时从主题读取的，切换切片后需要重建整个页面 */
    theme_index=now<3?now:0;
    rebuild_requested=1;
    if(showcase_messages){
        sdlgui_message_fmt("配色切片：%s",names[now<3?now:0]);
    }
}

static void on_slider(float offset,void *data){
    layout_list_set_slide((layout_list_t *)data,offset);
}

static void on_input(const char *text,void *data){
    (void)data;
    if(showcase_messages){
        sdlgui_message_fmt("输入内容：%s",text);
    }
}

static void on_item_switch(int on,void *data){
    (void)data;
    if(showcase_messages){
        sdlgui_message_fmt("行项开关：%s",on?"已开启":"已关闭");
    }
}

static void on_item_selector(size_t now,size_t from,void *data){
    static const char *names[]={"选项一","选项二","选项三"};
    (void)from;
    (void)data;
    if(showcase_messages){
        sdlgui_message_fmt("行项选择器：%s",names[now<3?now:0]);
    }
}

static void on_item_tab(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    showcase_t *view=data;
    if(view!=NULL&&view->item_tab!=NULL){
        layout_subwindow_enable(view->item_tab);
    }
}

static void on_menu_item(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    if(showcase_messages){
        sdlgui_message((const char *)data);
    }
}

static void on_menu_open(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    showcase_t *view=data;
    if(view!=NULL&&view->menu!=NULL&&view->menu_button!=NULL){
        layout_t *button=layout_base(view->menu_button);
        widget_menu_enable_at(view->menu,button->x,button->y+button->height);
    }
}

static void on_item_tab_back(int status,void *data){
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    layout_subwindow_disable((layout_subwindow_t *)data);
}

static layout_t *showcase_vlist_item(size_t index,void *data){
    (void)data;
    char text[96];
    SDL_snprintf(text,sizeof(text),"虚拟列表项 %zu —— 滚动时按需生成",index+1);
    layout_rect_t *row=layout_rect_create(NULL,100.0f,40.0f,ALIGN_POS_FREE,ALIGN_SIZE_FILL_WIDTH,
        theme_get_color((index%2)==0?"color.1":"color.0"));
    if(row==NULL){
        return NULL;
    }
    layout_label_t *label=layout_label_create(&row->l,100.0f,24.0f,
        ALIGN_POS(ALIGN_START,ALIGN_CENTER,12.0f,0.0f),
        ALIGN_SIZE(ALIGN_OFFSET,ALIGN_FIXED,-24.0f,0.0f),
        ALIGN_POS_LEFT,body_font,text,theme_get_text_color(TEXT_CONTEXT));
    if(label==NULL){
        layout_delete(&row->l);
        return NULL;
    }
    return &row->l;
}

static double bar_value(double ratio,void *data){
    (void)data;
    return 100*ratio*ratio;
}

static double bar_ratio(double value,void *data){
    (void)data;
    return SDL_sqrt(value/100);
}

static widget_item_t *showcase_item_list_item(size_t index,void *data){
    showcase_t *view=data;
    switch(index%5){
    case 0:{
        widget_switch_t *sw=widget_switch_create(NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            on_item_switch,NULL);
        if(sw==NULL){
            return NULL;
        }
        return widget_item_create_raw(NULL,0.0f,"行项开关","控制消息提示开关",
            WIDGET_ITEM_SWITCH,sw);
    }
    case 1:{
        float width=theme_get_size("switch.width");
        widget_button_t *btn=widget_button_create(NULL,width,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            "点击",on_button,"行项按钮被点击");
        if(btn==NULL){
            return NULL;
        }
        return widget_item_create_raw(NULL,0.0f,"行项按钮","右侧按钮可独立点击",
            WIDGET_ITEM_WITH_BUTTON,btn);
    }
    case 2:{
        widget_selector_t *selector=widget_selector_create(NULL,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            theme_get_size("selector.item_width"),on_item_selector,NULL,
            "选项一","选项二","选项三",NULL);
        if(selector==NULL){
            return NULL;
        }
        return widget_item_create_raw(NULL,0.0f,"行项选择器","主字符串和右侧选择器",
            WIDGET_ITEM_SELECTOR,selector);
    }
    case 4:{
        widget_item_t *item=widget_item_bar_create(NULL,_("控制条"),_("拖动或输入数值"),
            0,5,1,bar_value,bar_ratio,NULL,NULL
        );
        if(item){
            widget_control_bar_set(item->widget,25);
        }
        return item;
    }
    default:{
        widget_item_t *item=widget_item_create_raw(NULL,0.0f,"打开标签页","点击整行进入标签页",
            WIDGET_ITEM_TAB,NULL);
        if(item!=NULL){
            item->callback=on_item_tab;
            item->data=view;
            if(index==3){
                view->item_tab_row=item;
            }
        }
        return item;
    }
    }
}

/* 页面里所有控件都由这里按当前宽度重新摆放；tab 负责整体滚动和裁剪。 */
static void showcase_layout(void *p){
    showcase_t *view=p;
    layout_t *l=&view->l;
    float width=view->tab->l.width;
    float height=view->tab->l.height;
    if(width<1.0f){
        width=1.0f;
    }
    if(height<1.0f){
        height=1.0f;
    }
    l->width=width;
    float margin=width>=600.0f?24.0f:16.0f;
    float gap=12.0f;
    float inner=width-margin*2.0f;
    if(inner<120.0f){
        inner=120.0f;
    }

    int wide=view->wide;

    float left_w=wide?SDL_min(440.0f,inner*0.52f):inner;

    float x=margin+l->x;
    float y=margin+l->y;

    /* 标题 */
    set_label_box(view->title,x,y,left_w,40.0f);
    y+=44.0f;
    set_label_box(view->subtitle,x,y,left_w,24.0f);
    y+=32.0f;

    /* 按钮 */
    set_label_box(view->button_section,x,y,left_w,22.0f);
    y+=24.0f;
    set_box(layout_base(view->icon_button),x+left_w-32.0f,y,32.0f,32.0f);
    float button_w=(left_w-32.0f-gap*4.0f)/4.0f;
    set_box(layout_base(view->window_button),x,y,button_w,32.0f);
    set_box(layout_base(view->subtitle_button),x+button_w+gap,y,button_w,32.0f);
    set_box(layout_base(view->text_window_button),x+(button_w+gap)*2.0f,y,button_w,32.0f);
    set_box(layout_base(view->message_box_button),x+(button_w+gap)*3.0f,y,button_w,32.0f);
    y+=32.0f+14.0f;

    /* 复选框与开关 */
    set_label_box(view->checkbox_section,x,y,left_w,22.0f);
    y+=26.0f;
    set_box(&view->checkbox_text->l.l,x,y,left_w,24.0f);
    y+=26.0f;
    float switch_w=layout_base(view->switch_widget)->width;
    float switch_h=layout_base(view->switch_widget)->height;
    float row_h=SDL_max(switch_h,22.0f);
    set_box(layout_base(view->switch_widget),x,y+(row_h-switch_h)/2.0f,switch_w,switch_h);
    int stacked=left_w<2.0f*(switch_w+gap+80.0f)+gap;
    float column=stacked?left_w:(left_w-gap)/2.0f;
    float label_w=SDL_max(1.0f,column-switch_w-gap);
    set_label_box(view->switch_label,x+switch_w+gap,y+(row_h-22.0f)/2.0f,label_w,22.0f);
    if(stacked){
        y+=row_h+gap;
    }
    float disabled_x=stacked?x:x+column+gap;
    set_box(layout_base(view->disabled_switch),disabled_x,y+(row_h-switch_h)/2.0f,switch_w,switch_h);
    set_label_box(view->disabled_label,disabled_x+switch_w+gap,y+(row_h-22.0f)/2.0f,label_w,22.0f);
    y+=row_h+12.0f;

    /* 选择器 */
    set_label_box(view->selector_section,x,y,left_w,22.0f);
    y+=26.0f;
    float selector_item=SDL_min(110.0f,(left_w-8.0f)/3.0f);
    widget_selector_set_item_width(view->selector,selector_item);
    set_box(&view->selector->l.l,x,y,selector_item*3.0f,34.0f);
    y+=row_h+12.0f;

    /* 输入框 */
    set_label_box(view->input_section,x,y,left_w,22.0f);
    y+=26.0f;
    set_box(&view->input->l,x,y,left_w,view->input->l.height);
    y+=view->input->l.height+gap;
    set_box(&view->file_input->l,x,y,left_w,view->file_input->l.height);
    y+=view->file_input->l.height+14.0f;

    /* 提示消息 */
    set_label_box(view->message_section,x,y,left_w,22.0f);
    y+=26.0f;
    float message_w=(left_w-gap*2)/3;
    set_box(layout_base(view->message_button),x,y,message_w,32.0f);
    set_box(layout_base(view->menu_button),x+message_w+gap,y,message_w,32.0f);
    set_box(layout_base(view->html_button),x+(message_w+gap)*2,y,message_w,32.0f);
    y+=32.0f+14.0f;

    float progress_h=view->progress->l.height;
    float progress_row=SDL_max(progress_h,22.0f);
    float progress_label_w=96.0f;
    float progress_w=SDL_max(60.0f,left_w-progress_label_w-10.0f);
    set_box(&view->progress->l,x,y+(progress_row-progress_h)/2.0f,progress_w,progress_h);
    set_label_box(view->progress_label,x+progress_w+10.0f,y,progress_label_w,22.0f);
    y+=progress_row+6.0f;
    set_box(&view->installing->l,x,y+(progress_row-progress_h)/2.0f,progress_w,progress_h);
    set_label_box(view->installing_label,x+progress_w+10.0f,y,progress_label_w,22.0f);
    y+=progress_row+10.0f;

    /* 主题色板 */
    set_label_box(view->swatch_section,x,y,left_w,22.0f);
    y+=26.0f;
    for(int i=0;i<SWATCH_COUNT;i++){
        set_box(&view->swatches[i]->l,x+60.0f*i,y,44.0f,44.0f);
    }
    y+=44.0f+16.0f;

    /* 窄屏把文字示例放在嵌套滚动列表之前。 */
    if(!wide){
        for(int i=0;i<3;i++){
            set_label_box(view->examples[i],x,y,left_w,40.0f);
            y+=40.0f;
        }
        y+=12.0f;
    }
    float column_bottom=y;

    /* 列表与滑块 */
    float panel_x=x;
    float panel_y=y;
    float panel_w=left_w;
    float panel_h=SDL_max(240.0f,SDL_min(320.0f,height*0.36f));
    if(wide){
        panel_x=x+left_w+gap*2.0f;
        panel_w=inner-left_w-gap*2.0f;
        panel_y=margin+l->y;
        set_label_box(view->list_section,panel_x,panel_y,panel_w,22.0f);
        panel_y+=26.0f;
        panel_h=SDL_max(320.0f,SDL_min(470.0f,height-margin*2.0f-46.0f));
    }else{
        set_label_box(view->list_section,x,y,left_w,22.0f);
        panel_y=y+26.0f;
    }

    set_box(&view->list_panel->l,panel_x,panel_y,panel_w,panel_h);
    float slider_w=theme_get_size("slider.width");
    float row_w=SDL_max(120.0f,panel_w-slider_w-14.0f);

    set_box(&view->list->l,panel_x,panel_y,panel_w-slider_w-8.0f,panel_h);
    set_box(&view->slider->l,panel_x+panel_w-slider_w-3.0f,panel_y+4.0f,
        slider_w,SDL_max(0.0f,panel_h-8.0f));

    for(int i=0;i<ROW_COUNT;i++){
        set_box(view->rows[i],0.0f,0.0f,row_w,52.0f);
        set_label_box(view->row_labels[i],0.0f,0.0f,SDL_max(60.0f,row_w-32.0f),24.0f);
    }

    float list_bottom=panel_y+panel_h+16.0f;
    for(int i=0;wide&&i<3;i++){
        set_label_box(view->examples[i],panel_x,list_bottom,panel_w,36.0f);
        list_bottom+=36.0f;
    }
    if(list_bottom>column_bottom){
        column_bottom=list_bottom;
    }

    /* 行项 */
    set_label_box(view->item_section,x,column_bottom,left_w,22.0f);
    column_bottom+=26.0f;
    float items_h=layout_list_get_content_height(widget_item_list_get_list(view->item_list));
    set_box(&view->item_list->l,x,column_bottom,left_w,items_h);
    column_bottom+=items_h+14.0f;

    set_box(&view->table->l,x,column_bottom,inner,160.0f);
    column_bottom+=174.0f;
    for(int i=0;i<3;i++){
        layout_t *bar=&view->bars[i]->l;
        set_box(bar,x,column_bottom,left_w,bar->height);
        column_bottom+=bar->height+6.0f;
    }

    set_label_box(view->footer,x,column_bottom,left_w,22.0f);
    column_bottom+=22.0f+margin;

    /* 控件坐标包含滚动位移，内容高度必须相对页面原点计算。 */
    l->height=SDL_max(height,column_bottom-l->y);

}

static int showcase_event(void *p,layout_event_t ev,...){
    switch(ev){
    case LAYOUT_EV_WINDOW_MODE_CHANGED:
        ((showcase_t *)p)->wide=layout_window_mode()==LAYOUT_WINDOW_WIDE;
        return 0;
    case LAYOUT_EV_UPDATE: showcase_layout(p);return 0;
    default: return LAYOUT_EVENT_UNHANDLED;
    }
}

/* 默认的西文字体可能没有展示页所需的汉字。 */
static void add_chinese_fallback(TTF_Font *font,float size){
    if(!font||TTF_FontHasGlyph(font,0x5f00)){
        return;
    }
    const char *names[]={"Noto Sans CJK SC","Microsoft YaHei","PingFang SC",NULL};
    for(int i=0;names[i];i++){
        TTF_Font *fallback=theme_obtain_font_ex(names[i],size,TTF_GetFontStyle(font));
        if(fallback&&fallback!=font&&TTF_FontHasGlyph(fallback,0x5f00)){
            TTF_AddFallbackFont(font,fallback);
            return;
        }
    }
}

static int build_page(void){
    layout_tab_t *tab=layout_tab_create(
        layout_root_get(),
        100.0f,
        100.0f,
        ALIGN_POS_CENTER,ALIGN_SIZE_FILL,
        0,
        (layout_t *)NULL
    );
    if(tab==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"tab is NULL");
        return 0;
    }

    showcase_t *view=layout_create(
        sizeof(*view),NULL,0.0f,0.0f,
        showcase_event,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED
    );
    if(view==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"page is NULL");
        layout_detach(&tab->l);
        layout_delete(&tab->l);
        return 0;
    }
    view->tab=tab;
    view->wide=layout_window_mode()==LAYOUT_WINDOW_WIDE;
    if(!layout_tab_add(tab,&view->l)){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"tab add failed");
        layout_delete(&view->l);
        layout_detach(&tab->l);
        layout_delete(&tab->l);
        return 0;
    }
    showcase=view;

    layout_t *parent=&view->l;

    title_font=theme_obtain_font(theme_get_font(TEXT_TITLE),theme_get_text_size(TEXT_TITLE));
    subtitle_font=theme_obtain_font(theme_get_font(TEXT_SUBTITLE),theme_get_text_size(TEXT_SUBTITLE));
    body_font=theme_obtain_font(theme_get_font(TEXT_CONTEXT),theme_get_text_size(TEXT_CONTEXT));
    if(title_font==NULL||subtitle_font==NULL||body_font==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"fonts are NULL");
        return 0;
    }

    add_chinese_fallback(title_font,theme_get_text_size(TEXT_TITLE));
    add_chinese_fallback(subtitle_font,theme_get_text_size(TEXT_SUBTITLE));
    add_chinese_fallback(body_font,theme_get_text_size(TEXT_CONTEXT));

    view->title=layout_label_create(parent,100.0f,40.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,title_font,"SDLGUI 控件展示",theme_get_text_color(TEXT_TITLE));
    view->subtitle=layout_label_create(parent,100.0f,24.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"按钮 / 消息开关 / 选择器 / 输入框 / 列表 / 滑块 / 手柄光标",
        theme_get_text_color(TEXT_SUBTITLE));

    view->button_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"按钮",theme_get_text_color(TEXT_TITLE));
    static const char info_svg[]=
        "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64' viewBox='0 0 20 20'>"
        "<circle cx='10' cy='10' r='9' fill='#2684cf'/>"
        "<path stroke='white' stroke-width='2' d='M10 5V7 M10 9V15'/></svg>";
    draft_texture_t *button_icon=draft_texture_from_memory(
        ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,info_svg,sizeof(info_svg)-1,20.0f,20.0f
    );
    view->icon_button=widget_button_icon_create(
        parent,32.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,button_icon,on_button,"图标按钮被点击"
    );
    if(view->icon_button==NULL){
        draft_texture_clear(button_icon);
        free(button_icon);
    }
    view->window_button=widget_button_create(parent,150.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "新窗口",on_open_window,NULL);
    view->html_button=widget_button_create(parent,130.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        _("HTML 测试"),on_html_open,NULL);
    view->subtitle_button=widget_button_create_subtitle(parent,190.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "副标题",on_button,"副标题按钮被点击");
    view->text_window_button=widget_button_create(parent,190.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "文本确认",on_text_window_open,NULL);
    view->message_box_button=widget_button_create(parent,190.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "消息框",on_message_box_open,NULL);

    view->checkbox_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"复选框与消息开关",theme_get_text_color(TEXT_TITLE));
    view->checkbox_text=widget_checkbox_text_create(parent,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "启用选项",on_checkbox,NULL);
    /* 分别展示固定吸附、无刻度和自动刻度。 */
    const int ticks[]={5,0,-1};
    for(int i=0;i<3;i++){
        view->bars[i]=widget_control_bar_create(parent,240,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            ticks[i],1,bar_value,bar_ratio,NULL,NULL
        );
        widget_control_bar_set(view->bars[i],25);
    }
    view->switch_widget=widget_switch_create(parent,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        on_switch,NULL);
    view->switch_label=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"消息开关",theme_get_text_color(TEXT_CONTEXT));
    set_switch_immediate(view->switch_widget,showcase_messages);
    view->disabled_switch=widget_switch_create(parent,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,NULL,NULL);
    if(!view->disabled_switch||!layout_prohibition_create_fill(view->disabled_switch)){
        return 0;
    }
    view->disabled_label=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"已禁用",theme_get_text_color(TEXT_SUBTITLE));

    view->progress=widget_progress_create(parent,200.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0.6f);
    view->installing=widget_progress_create(parent,200.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,1.0f);
    widget_progress_set_busy(view->installing,1);
    char progress_text[64];
    SDL_snprintf(progress_text,sizeof(progress_text),"进度条 %d%%",
        (int)SDL_roundf(widget_progress_get_value(view->progress)*100.0f));
    view->progress_label=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,progress_text,theme_get_text_color(TEXT_CONTEXT));
    view->installing_label=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,body_font,"进度条",theme_get_text_color(TEXT_CONTEXT));
    view->selector_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"选择器（切换主题切片）",theme_get_text_color(TEXT_TITLE));
    view->selector=widget_selector_create(parent,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,110.0f,
        on_selector,NULL,"浅色","深色","跟随系统",NULL);
    if(view->selector!=NULL){
        widget_selector_set_index(view->selector,theme_index);
        /* 重建页面时手指/鼠标可能还按着，避免新控件把它当成一次新的点击 */
        view->selector->last_left=sdlgui_get_mouse_left()!=0?1u:0u;
    }

    view->table=widget_table_create(
        parent,400,160,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,2,2,
        1,1,1,1,1,1,1
    );
    widget_table_set_horizontal_header(view->table,0,_("A"));
    widget_table_set_horizontal_header(view->table,1,_("B"));
    widget_table_set_vertical_header(view->table,0,"1");
    widget_table_set_vertical_header(view->table,1,"2");
    widget_table_set_cell(view->table,0,0,"10");
    widget_table_set_cell(view->table,1,1,"20");
    widget_table_set_cell_align(view->table,0,0,ALIGN_CENTER);
    widget_table_set_cell_align(view->table,1,1,ALIGN_END);

    view->input_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"输入框",theme_get_text_color(TEXT_TITLE));
    view->input=widget_input_create(parent,100.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "在这里输入文字，回车提交",NULL,NULL,on_input,NULL);

    view->file_input=widget_file_input_create(
        parent,100.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "输入路径或选择文件",NULL,NULL,on_input,NULL
    );

    view->item_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"行项",theme_get_text_color(TEXT_TITLE));
    view->item_list=widget_item_list_create(parent,100.0f,160.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,5,showcase_item_list_item,view);

    view->message_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"提示消息",theme_get_text_color(TEXT_TITLE));
    view->message_button=widget_button_create(parent,150.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "显示提示",on_button,"这是一条 SDLGUI 提示消息");

    view->menu_button=widget_button_create(parent,150.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        "菜单",on_menu_open,view);
    view->menu=widget_menu_create();
    if(view->menu!=NULL){
        widget_menu_add_item(view->menu,"\\cut cut",on_menu_item,"菜单：剪切");
        widget_menu_add_item(view->menu,"\\copy copy",on_menu_item,"菜单：复制");
        widget_menu_add_item(view->menu,"\\paste paste",on_menu_item,"菜单：粘贴");
    }

    view->swatch_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"主题色板",theme_get_text_color(TEXT_TITLE));
    for(int i=0;i<SWATCH_COUNT;i++){
        char key[16];
        SDL_snprintf(key,sizeof(key),"color.%d",i);
        view->swatches[i]=layout_rect_create(parent,44.0f,44.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            theme_get_color(key));
    }

    view->list_section=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"列表与滑块",theme_get_text_color(TEXT_TITLE));
    view->list_panel=layout_rect_create(parent,100.0f,240.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        theme_get_color("color.1"));
    if(view->list_panel==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"list_panel is NULL");
        return 0;
    }
    view->list=layout_list_create(view->list_panel,100.0f,240.0f,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,0,NULL);
    if(view->list==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"list is NULL");
        return 0;
    }
    for(int i=0;i<ROW_COUNT;i++){
        char text[96];
        layout_rect_t *row;
        layout_label_t *label;

        SDL_snprintf(text,sizeof(text),"列表项 %d —— 滚轮或滑块可滚动",i+1);
        row=layout_rect_create(NULL,100.0f,52.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            theme_get_color(i%2==0?"color.1":"color.0"));
        if(row==NULL){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"row is NULL");
            return 0;
        }
        label=layout_label_create(row,100.0f,24.0f,ALIGN_POS_LEFT,ALIGN_SIZE_FIXED,
            ALIGN_POS_LEFT,body_font,text,theme_get_text_color(TEXT_CONTEXT));
        if(label==NULL){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"row label is NULL");
            return 0;
        }
        view->rows[i]=&row->l;
        view->row_labels[i]=label;
        if(!layout_list_add(view->list,&row->l)){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"list add failed");
            return 0;
        }
    }
    view->slider=widget_slider_create(view->list_panel,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        layout_list_get_content_height(view->list),0,
        on_slider,view->list);
    if(view->slider==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"slider is NULL");
        return 0;
    }

    const char *examples[]={
        "拖动选择文字，双击选词，Ctrl/⌘ + C 复制",
        "https://libsdl.org/  单击打开网页",
#ifdef SDL_PLATFORM_WINDOWS
        "file:///C:/  Ctrl + 单击打开目录"
#else
        "file:///tmp  Ctrl/⌘ + 单击打开目录"
#endif
    };
    for(int i=0;i<3;i++){
        view->examples[i]=layout_label_create(parent,100.0f,36.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
            ALIGN_POS_LEFT,body_font,examples[i],theme_get_text_color(TEXT_CONTEXT));
        if(!view->examples[i]){
            return 0;
        }
        draft_text_t *text=&view->examples[i]->text;
        text->selectable=1;
        text->url_highlight=i!=0;
        text->url_jump=i!=0;
        text->url_ctrl_jump=i==2;
    }

    view->footer=layout_label_create(parent,100.0f,22.0f,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        ALIGN_POS_LEFT,subtitle_font,"列表可以滚动（手机上是整页滚动）。",
        theme_get_text_color(TEXT_SUBTITLE));

    view->item_tab=layout_subwindow_create(layout_root_get(),
        LAYOUT_SUBWINDOW_ENTER_FADE,LAYOUT_SUBWINDOW_DISMISS_LAST,240,
        100.0f,100.0f,ALIGN_POS_CENTER,ALIGN_SIZE_OFFSET(-48.0f,-48.0f));
    if(view->item_tab!=NULL){
        layout_t *page=layout_subwindow_get_content(view->item_tab);
        view->item_tab_background=layout_rect_create(page,100.0f,100.0f,
            ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FILL,theme_get_color("color.1"));
        view->item_tab_title=layout_label_create(page,100.0f,40.0f,
            ALIGN_POS(ALIGN_START,ALIGN_START,24.0f,76.0f),
            ALIGN_SIZE(ALIGN_OFFSET,ALIGN_FIXED,-48.0f,0.0f),
            ALIGN_POS_LEFT,title_font,"标签页",
            theme_get_text_color(TEXT_TITLE));
        view->item_tab_back=widget_button_create(page,120.0f,
            ALIGN_POS(ALIGN_START,ALIGN_START,24.0f,24.0f),ALIGN_SIZE_FIXED,
            "返回",on_item_tab_back,view->item_tab);
        view->vlist_section=layout_label_create(page,100.0f,22.0f,
            ALIGN_POS(ALIGN_START,ALIGN_START,24.0f,132.0f),
            ALIGN_SIZE(ALIGN_OFFSET,ALIGN_FIXED,-48.0f,0.0f),
            ALIGN_POS_LEFT,subtitle_font,"虚拟列表（50000 项，最多生成 12 个）",
            theme_get_text_color(TEXT_TITLE));
        view->vlist=layout_vlist_create(page,100.0f,300.0f,
            ALIGN_POS(ALIGN_START,ALIGN_START,24.0f,162.0f),
            ALIGN_SIZE(ALIGN_OFFSET,ALIGN_FIXED,-48.0f,0.0f),0,
            VLIST_COUNT,showcase_vlist_item,NULL,VLIST_MAX_GENERATED);
    }

#define SHOWCASE_FAILED(field) do{ if((field)==NULL){ SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,#field " is NULL"); return 0; } }while(0)
    SHOWCASE_FAILED(view->title);
    SHOWCASE_FAILED(view->subtitle);
    SHOWCASE_FAILED(view->icon_button);
    SHOWCASE_FAILED(view->button_section);
    SHOWCASE_FAILED(view->window_button);
    SHOWCASE_FAILED(view->html_button);
    SHOWCASE_FAILED(view->subtitle_button);
    SHOWCASE_FAILED(view->text_window_button);
    SHOWCASE_FAILED(view->message_box_button);
    SHOWCASE_FAILED(view->checkbox_section);
    SHOWCASE_FAILED(view->checkbox_text);
    for(int i=0;i<3;i++){
        SHOWCASE_FAILED(view->bars[i]);
    }
    SHOWCASE_FAILED(view->switch_widget);
    SHOWCASE_FAILED(view->switch_label);
    SHOWCASE_FAILED(view->disabled_label);
    SHOWCASE_FAILED(view->progress);
    SHOWCASE_FAILED(view->installing);
    SHOWCASE_FAILED(view->progress_label);
    SHOWCASE_FAILED(view->installing_label);
    SHOWCASE_FAILED(view->selector_section);
    SHOWCASE_FAILED(view->selector);
    SHOWCASE_FAILED(view->input_section);
    SHOWCASE_FAILED(view->input);
    SHOWCASE_FAILED(view->file_input);
    SHOWCASE_FAILED(view->table);
    SHOWCASE_FAILED(view->item_section);
    SHOWCASE_FAILED(view->item_list);
    SHOWCASE_FAILED(view->item_tab_row);
    SHOWCASE_FAILED(view->item_tab);
    SHOWCASE_FAILED(view->item_tab_background);
    SHOWCASE_FAILED(view->item_tab_title);
    SHOWCASE_FAILED(view->item_tab_back);
    SHOWCASE_FAILED(view->vlist_section);
    SHOWCASE_FAILED(view->vlist);
    SHOWCASE_FAILED(view->message_section);
    SHOWCASE_FAILED(view->message_button);
    SHOWCASE_FAILED(view->menu_button);
    SHOWCASE_FAILED(view->menu);
    SHOWCASE_FAILED(view->swatch_section);
    SHOWCASE_FAILED(view->swatches[SWATCH_COUNT-1]);
    SHOWCASE_FAILED(view->list_section);
    SHOWCASE_FAILED(view->slider);
    SHOWCASE_FAILED(view->footer);
    return 1;
}

/* 主题切片切换后控件颜色不会自动更新，重建整页让新配色生效。 */
static int rebuild_page_ui(void){
    if(showcase==NULL||showcase->tab==NULL){
        return 0;
    }
    int on=showcase->switch_widget->on;
    int checked=showcase->checkbox_text->checkbox->on;
    if(showcase->menu!=NULL){
        widget_menu_destroy(showcase->menu);
        showcase->menu=NULL;
    }
    if(showcase->item_tab!=NULL){
        layout_detach(&showcase->item_tab->l.l);
        layout_delete(&showcase->item_tab->l.l);
    }
    layout_detach(&showcase->tab->l);
    layout_delete(&showcase->tab->l);
    showcase=NULL;
    if(!build_page()){
        return 0;
    }
    showcase_point_theme();
    showcase_messages=on;
    set_switch_immediate(showcase->switch_widget,on);
    widget_checkbox_text_set(showcase->checkbox_text,checked);
    layout_root_update();
    return 1;
}

/* 在列表末尾放置不可见的监听节点，验证广播不依赖绘制和滚动位置。 */
static int mode_changes;

static int mode_probe(void *p,layout_event_t ev,...){
    (void)p;
    if(ev==LAYOUT_EV_WINDOW_MODE_CHANGED){
        mode_changes++;
        return 0;
    }
    return LAYOUT_EVENT_UNHANDLED;
}

/* 拖动开始后应只滚动开始时命中的容器；外层页面滚动不能让指针下的列表接管。 */
static int check_scroll_lock(void){
    layout_tab_t *tab=showcase->tab;
    layout_list_t *list=showcase->list;
    float list_before=layout_list_get_slide(list);
    layout_tab_set_slide(tab,0);
    layout_root_update();
    layout_t *example=&showcase->examples[0]->l;
    layout_scroll_begin(example->x+1.0f,example->y+1.0f);
    int ok=layout_scroll_drag(40.0f)==1&&
        SDL_fabsf(layout_tab_get_slide(tab)-40.0f)<0.5f&&
        layout_list_get_slide(list)==list_before;
    layout_scroll_end();
    /* 输入区增高后，先将嵌套列表滚入视口，再验证手势不会带动外层页面。 */
    layout_tab_set_slide(tab,list->l.y-showcase->l.y-tab->l.height/2.0f);
    layout_root_update();
    float tab_before=layout_tab_get_slide(tab);
    layout_scroll_begin(list->l.x+4.0f,list->l.y+20.0f);
    ok=ok&&layout_scroll_drag(40.0f)==1&&
        SDL_fabsf(layout_list_get_slide(list)-(list_before+40.0f))<0.5f&&
        layout_tab_get_slide(tab)==tab_before;
    layout_scroll_end();
    layout_list_set_slide(list,list_before);
    layout_tab_set_slide(tab,0);
    layout_root_update();
    return ok;
}

static int check_window_mode(void){
    layout_t *probe=layout_create(sizeof(*probe),showcase->rows[ROW_COUNT-1],
        1,1,mode_probe,ALIGN_POS_FREE,ALIGN_SIZE_FIXED);
    if(!probe||!showcase->wide){
        return 0;
    }
    probe->enable=0;
    SDL_Window *window=sdlgui_get_window();
    SDL_SetWindowSize(window,360,800+sdlgui_titlebar_height(sdlgui_current));
    layout_root_update();
    int ok=!showcase->wide&&mode_changes==1&&
        showcase->list_panel->l.y>showcase->input->l.y;
    float full_height=showcase->l.height;
    layout_t *example=&showcase->examples[2]->l;
    ok=ok&&example->y+example->height<showcase->list_section->l.y&&
        example->y+example->height<=showcase->tab->l.height;
    ok=ok&&check_scroll_lock();
    /* 滚到底部后文字示例可能已离开视口，先在可见时创建选区。 */
    sdlgui_render_frame();
    layout_tab_set_slide(showcase->tab,10000);
    sdlgui_render_frame();
    sdlgui_render_frame();
    ok=ok&&showcase->l.height==full_height&&showcase->footer->l.y+22<=800&&
        showcase->examples[1]->text.selection&&showcase->examples[2]->text.selection;
    layout_tab_set_slide(showcase->tab,0);
    layout_root_resize(0,0);
    layout_root_resize(LAYOUT_DEFAULT_WIDE_WIDTH-1,480);
    ok=ok&&!showcase->wide&&mode_changes==1;
    SDL_SetWindowSize(window,LAYOUT_DEFAULT_WIDE_WIDTH,480);
    layout_root_update();
    ok=ok&&showcase->wide&&mode_changes==2&&
        showcase->list_panel->l.x>showcase->input->l.x;
    layout_set_wide_width(900);
    layout_root_update();
    ok=ok&&!showcase->wide&&mode_changes==3;
    layout_set_wide_width(0);
    SDL_SetWindowSize(window,(int)WINDOW_W,(int)WINDOW_H);
    layout_root_update();
    layout_root_update();
    return ok&&showcase->wide&&mode_changes==4;
}

static int check_selection_menu(float x,float y,const char *const *items,size_t count){
    sdlgui_set_mouse_pos(x,y);
    sdlgui_set_mouse_button(0,0,1,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();

    layout_t *l=layout_find(layout_root_get(),"selection-menu");
    if(!layout_is(l,WIDGET_MENU)){
        return 0;
    }
    widget_menu_t *menu=(widget_menu_t *)l;
    int ok=menu->enabled&&menu->list->sons.size==count;
    for(size_t i=0;ok&&i<count;i++){
        widget_menu_item_t *item=(widget_menu_item_t *)menu->list->sons.arr[i];
        ok=SDL_strcmp(item->text,items[i])==0;
    }
    widget_menu_disable(menu);
    return ok;
}

static int check_table(void){
    widget_table_t *t=showcase->table;
    uint32_t base=theme_get_color_at("table.background",0,theme_get_color("color.1"));
    uint32_t alternate=theme_get_color_at("table.background",1,theme_get_color("color.0"));
    if(base==alternate||t->toolbar_height!=theme_get_size("table.toolbar_height")||
        t->caret_blink_time!=theme_get_time("table.caret_blink_time")||
        ((widget_input_t *)t->grid->sons[1])->color!=theme_get_color("table.header")||
        ((widget_input_t *)t->grid->sons[4])->color!=base||
        ((widget_input_t *)t->grid->sons[5])->color!=alternate||
        ((widget_input_t *)t->grid->sons[7])->color!=alternate||
        ((widget_input_t *)t->grid->sons[8])->color!=base){
        return 0;
    }
    widget_input_t *upper=(widget_input_t *)t->grid->sons[4];
    widget_input_t *lower=(widget_input_t *)t->grid->sons[7];
    widget_input_focus(upper);
    layout_root_update();
    widget_input_t *corner=(widget_input_t *)t->grid->sons[0];
    if(t->panel->r>0&&(corner->l.x!=SDL_roundf(t->l.x)||corner->l.y!=SDL_roundf(t->l.y))){
        return 0;
    }
    int focused=upper->l.draw_last&&!lower->l.draw_last&&upper->box->border_color==t->accent&&
        upper->l.y+upper->l.height==lower->l.y;
    layout_input_select_all(upper->input);
    focused=focused&&layout_input_has_selection(upper->input);
    layout_input_blur();
    widget_input_focus(lower);
    layout_root_update();
    focused=focused&&!layout_input_has_selection(upper->input)&&!upper->l.draw_last&&lower->l.draw_last;
    layout_input_blur();
    if(!focused||t->panel->r!=theme_get_size("table.rrect")||
        corner->l.active||!t->grid->sons[1]->active||!t->grid->sons[3]->active||!t->grid->sons[4]->active||
        widget_table_set_row_weight(t,0,2)||widget_table_set_column_weight(t,0,2)||
        !widget_table_insert_row(t,1)||!widget_table_insert_column(t,0)||
        widget_table_get_cell_align(t,2,2)!=ALIGN_END||widget_table_get_cell_align(t,1,0)!=ALIGN_START||
        strcmp(widget_table_get_cell(t,2,2),"20")||strcmp(widget_table_get_cell(t,1,0),"")||
        !widget_table_remove_column(t,0)||!widget_table_remove_row(t,1)||
        strcmp(widget_table_get_cell(t,1,1),"20")||widget_table_remove_row(t,2)){
        return 0;
    }
    /* 表头各占一份，数据列为 1:2，数据行为 3:1。 */
    float rows[]={3,0},columns[]={1,2};
    align_axis_t align[]={ALIGN_CENTER,ALIGN_START,ALIGN_START,ALIGN_END};
    t=widget_table_create_raw(
        NULL,400,200,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,2,2,1,1,1,0,0,1,0,0,0,
        rows,columns,align,t->font,0,32,500,t->background,t->header,t->text,t->border,t->accent
    );
    if(!t){
        return 0;
    }
    rows[0]=columns[1]=1;
    int weighted=t->alternate_rows&&!t->alternate_columns&&
        !widget_table_set_row_weight(t,0,0)&&!widget_table_set_column_weight(t,2,1)&&
        widget_table_set_cell(t,0,0,"A")&&widget_table_set_cell(t,1,1,"B")&&
        !widget_table_set_cell_align(t,1,1,ALIGN_FREE);
    layout_dispatch(t,LAYOUT_EV_UPDATE);
    layout_update_sons((sublayout_t *)t);
    upper=(widget_input_t *)t->grid->sons[4];
    lower=(widget_input_t *)t->grid->sons[8];
    layout_input_t *a=upper->input,*b=lower->input;
    weighted=weighted&&upper->l.width==100&&upper->l.height==120&&lower->l.width==200&&lower->l.height==40&&
        upper->l.x+upper->l.width==lower->l.x&&upper->l.y+upper->l.height==lower->l.y&&
        a->text_width>0&&b->text_width>0&&
        SDL_fabsf(layout_input_offset_x(a,0)-a->l.x-(a->l.width-a->text_width)/2)<0.01f&&
        SDL_fabsf(layout_input_offset_x(b,0)-b->l.x-b->l.width+b->text_width)<0.01f;
    layout_delete(&t->l);
    if(!weighted){
        return 0;
    }
    /* 横表头保护列，纵表头保护行；无表头时允许在该方向增删。 */
    for(int mask=0;mask<4;mask++){
        int horizontal=mask&1;
        int vertical=(mask>>1)&1;
        t=widget_table_create(
            NULL,200,100,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,1,1,
            1,1,1,1,1,horizontal,vertical
        );
        if(!t){
            return 0;
        }
        int ok=t->alternate_rows==(vertical||!horizontal)&&t->alternate_columns==(horizontal||!vertical)&&
            t->grid->sons[1]->active==horizontal&&t->grid->sons[2]->active==vertical&&
            (t->buttons[0]!=NULL)==vertical&&(t->buttons[1]!=NULL)==vertical&&
            (t->buttons[2]!=NULL)==horizontal&&(t->buttons[3]!=NULL)==horizontal&&
            widget_table_set_horizontal_header(t,0,"A")&&widget_table_set_vertical_header(t,0,"1")&&
            widget_table_insert_row(t,0)==vertical&&widget_table_insert_column(t,0)==horizontal&&
            widget_table_remove_row(t,0)==vertical&&widget_table_remove_column(t,0)==horizontal&&
            !strcmp(widget_table_get_horizontal_header(t,0),"A")&&
            !strcmp(widget_table_get_vertical_header(t,0),"1");
        layout_delete(&t->l);
        if(!ok){
            return 0;
        }
    }
    t=widget_table_create(NULL,200,100,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,1,1,0,0,1,1,1,0,0);
    if(!t){
        return 0;
    }
    int added=widget_table_insert_row(t,0)&&widget_table_insert_column(t,0);
    layout_delete(&t->l);
    if(!added){
        return 0;
    }
    t=widget_table_create(NULL,200,100,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,1,1,0,0,0,1,1,0,0);
    if(!t){
        return 0;
    }
    int ok=!t->grid->sons[0]->active&&!widget_table_insert_row(t,0)&&
        !widget_table_remove_column(t,0)&&!widget_table_set_horizontal_header(t,0,"A")&&
        widget_table_set_cell(t,0,0,"test")&&!strcmp(widget_table_get_cell(t,0,0),"test");
    layout_delete(&t->l);
    return ok;
}

static int check_input_selection(void){
    widget_input_t *widget=showcase->input;
    widget_input_set_text(widget,"alpha beta");
    sdlgui_render_frame();
    layout_input_t *input=widget->input;
    float x=input->l.x+1;
    sdlgui_set_mouse_pos(x,input->l.y+input->l.height/2);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(x+100,input->l.y+input->l.height/2);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    size_t start,end;
    int ok=layout_input_selection_range(input,&start,&end)&&start==0&&end==10;
    const char *edit[]={"\\cut cut","\\copy copy","\\paste paste"};
    float y=input->l.y+input->l.height/2;
    ok=ok&&check_selection_menu(x+4,y,edit,3);
    ok=ok&&check_selection_menu(x+110,y,&edit[2],1)&&!layout_input_has_selection(input)&&
        layout_input_cursor(input)==10;
    widget_input_set_text(widget,"");
    ok=ok&&check_selection_menu(x+4,y,&edit[2],1);
    layout_input_blur();
    return ok;
}

static int check_input_handles(void){
    SDL_Window *window=sdlgui_get_window();
    widget_input_t *widget=showcase->input;
    layout_input_t *input=widget->input;
    SDL_SetWindowSize(window,360,800+sdlgui_titlebar_height(sdlgui_current));
    sdlgui_render_frame();
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(-1,-1);
    sdlgui_set_mouse_button(0,0,0,0,0);
    widget_input_focus(widget);
    widget_input_set_text(widget,"alpha beta");
    layout_input_set_selection(input,0,5);
    sdlgui_render_frame();

    /* 与选区控件的输入框几何保持一致，按实际文字位置点中竖线和把手。 */
    float handle_size=18.0f;
    float height=widget->line_height+widget->caret_inset;
    if(height<2.0f){
        height=2.0f;
    }
    if(height>input->l.height){
        height=input->l.height;
    }
    float line_top=input->l.y+(input->l.height-height)/2.0f;
    float line_bottom=line_top+height;
    float left_tip=layout_input_offset_x(input,0);
    float right_tip=layout_input_offset_x(input,5);
    float edge_left=input->l.x;
    float edge_right=input->l.x+input->l.width;
    if(left_tip<edge_left){
        left_tip=edge_left;
    }
    if(left_tip>edge_right){
        left_tip=edge_right;
    }
    if(right_tip<edge_left){
        right_tip=edge_left;
    }
    if(right_tip>edge_right){
        right_tip=edge_right;
    }
    /* 按住高亮竖线拖动左端点，越过右端后自动交换。 */
    float press_x=left_tip;
    float press_y=line_top+height*0.5f;
    sdlgui_set_mouse_pos(press_x,press_y);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    float target=layout_input_offset_x(input,8)+(press_x-left_tip);
    sdlgui_set_mouse_pos(target,press_y);
    sdlgui_render_frame();
    size_t start=0,end=0;
    int ok=layout_input_selection_range(input,&start,&end)&&start==5&&end==8;
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();

    /* 再拖右把手越过左端，验证反向交互和自动换边。 */
    right_tip=layout_input_offset_x(input,8);
    if(right_tip<edge_left){
        right_tip=edge_left;
    }
    if(right_tip>edge_right){
        right_tip=edge_right;
    }
    press_x=right_tip+handle_size*0.2f;
    press_y=line_bottom+handle_size*0.6f;
    if(press_y>widget->l.y+widget->l.height-1.0f){
        press_y=widget->l.y+widget->l.height-1.0f;
    }
    sdlgui_set_mouse_pos(press_x,press_y);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    target=layout_input_offset_x(input,2)+(press_x-right_tip);
    sdlgui_set_mouse_pos(target,press_y);
    sdlgui_render_frame();
    ok=ok&&layout_input_selection_range(input,&start,&end)&&start==2&&end==5;
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    layout_window_t *state=sdlgui_window_current();
    ok=ok&&state!=NULL&&state->state->selection_overlay!=NULL&&
        state->state->selection_overlay->parent==(sublayout_t *)layout_root_get()&&
        state->state->selection_overlay->draw_last;
    layout_input_blur();

    SDL_SetWindowSize(window,(int)WINDOW_W,(int)WINDOW_H);
    sdlgui_render_frame();
    sdlgui_render_frame();
    return ok;
}

static int check_selection(void){
    sdlgui_render_frame();
    /* 从直接打开的链接拖出时，不能选中文字或获得全选焦点。 */
    draft_text_t *link=&showcase->examples[1]->text;
    sdlgui_set_mouse_pos(link->x+3,link->y+8);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(link->x+60,link->y+8);
    sdlgui_render_frame();
    int selected=draft_text_selection_range(link,NULL,NULL);
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    SDL_Event select_all={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=SDL_GetWindowID(sdlgui_get_window())}};
    select_all.key.key=SDLK_A;
    select_all.key.mod=SDL_KMOD_CTRL;
    sdlgui_handle_event(&select_all);
    if(selected||draft_text_selection_range(link,NULL,NULL)){
        return 0;
    }
    draft_text_t *text=&showcase->examples[0]->text;
    float y=text->y+text->height/2;
    sdlgui_set_mouse_pos(text->x+1,y);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(text->x+50,y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    size_t start,end;
    if(!draft_text_selection_range(text,&start,&end)||start!=0||end<3||end%3!=0){
        return 0;
    }
    SDL_Event key={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=SDL_GetWindowID(sdlgui_get_window())}};
    key.key.key=SDLK_A;
    key.key.mod=SDL_KMOD_GUI;
    sdlgui_handle_event(&key);
    const char *copy[]={"\\copy copy"};
    return draft_text_selection_range(text,&start,&end)&&start==0&&end==SDL_strlen(text->context)&&
        check_selection_menu(text->x+5,y,copy,1);
}

static int check_progress(void){
    widget_progress_t *progress=showcase->progress;
    if(widget_progress_get_value(progress)!=0.6f||progress->l.height<=0.0f){
        return 0;
    }
    widget_progress_set_value(progress,-1.0f);
    sdlgui_render_frame();
    if(widget_progress_get_value(progress)!=0.0f){
        return 0;
    }
    widget_progress_set_value(progress,1.5f);
    sdlgui_render_frame();
    if(widget_progress_get_value(progress)!=1.0f||progress->l.animating){
        return 0;
    }
    progress->animation_time=10000;
    widget_progress_set_busy(progress,1);
    /* 跨过一个完整周期，再重复上报 100%，亮带仍应在第二圈中点。 */
    progress->l.animation_start=SDL_GetTicks()-15000;
    widget_progress_set_value(progress,1.0f);
    layout_dispatch(progress,LAYOUT_EV_UPDATE);
    if(!progress->l.animating||SDL_fabsf(progress->phase-0.5f)>0.01f){
        return 0;
    }
    progress->l.animation_start=SDL_GetTicks()-9000;
    sdlgui_render_frame();
    widget_progress_set_value(progress,0.8f);
    if(progress->l.animating){
        return 0;
    }
    widget_progress_set_value(progress,1.0f);
    if(!progress->l.animating){
        return 0;
    }
    widget_progress_set_busy(progress,0);
    return !progress->l.animating&&widget_progress_get_value(progress)==1.0f;
}

static void check_click(layout_t *button){
    sdlgui_set_mouse_pos(button->x+button->width/2,button->y+button->height/2);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
}

static int check_button_layout(layout_button_t *button,layout_type_t type){
    layout_t *l=layout_base(button);
    return l&&l->type[0]==type&&layout_is(l,LAYOUT_BUTTON)&&layout_is(l,LAYOUT_DEFAULT)&&
        l->son_size==0&&button->bboxes_size==1&&button->bboxes[0]->parent==(sublayout_t *)l;
}

static int check_file_input(void){
    widget_file_input_t *field=showcase->file_input;
    widget_button_icon_t *file=field->button;
    float height=theme_get_size("input.height");
    if(height>0.0f&&(showcase->input->l.height!=height||field->l.height!=height||
        field->input->l.height!=height||layout_base(file)->height!=height)){
        return 0;
    }
    if(!layout_is(field,WIDGET_FILE_INPUT)||!check_button_layout(&file->l,WIDGET_BUTTON_ICON)||
        !file->label->tex||field->l.y<showcase->input->l.y+showcase->input->l.height||
        field->l.y+field->l.height>showcase->message_section->l.y){
        return 0;
    }
    sdlgui_render_frame();
    if(field->input->l.x+field->input->l.width>layout_base(file)->x||
        layout_base(file)->x+layout_base(file)->width>field->l.x+field->l.width+0.01f){
        return 0;
    }
    widget_input_set_text(field->input,"/tmp/test");
    widget_input_focus(field->input);
    SDL_Event edit={.text={.type=SDL_EVENT_TEXT_INPUT,.windowID=SDL_GetWindowID(sdlgui_get_window()),.text=".txt"}};
    sdlgui_handle_event(&edit);
    if(SDL_strcmp(widget_input_get_text(field->input),"/tmp/test.txt")!=0){
        return 0;
    }
    widget_input_blur(field->input);
    widget_input_set_text(field->input,"");
    return 1;
}

static int check_sidebar_toggle(void){
    widget_sidebar_t *view=(widget_sidebar_t *)layout_find(layout_root_get(),"reading-sidebar");
    if(!layout_is(view,WIDGET_SIDEBAR)||view->tabs->page_count!=3){
        return 0;
    }
    layout_t *page=view->tabs->pages[2];
    widget_button_icon_t *folder=(widget_button_icon_t *)layout_find(page,"pick-folder");
    if(!folder||!check_button_layout(&folder->l,WIDGET_BUTTON_ICON)||!folder->label->tex){
        return 0;
    }
    widget_tabs_select(view->tabs,2);
    sdlgui_render_frame();
    widget_tabs_select(view->tabs,0);
    view->animation_time=0;
    int ok=check_button_layout(&view->toggle->l,WIDGET_BUTTON_ICON);
    for(int i=0;i<4&&ok;i++){
        layout_t *button=layout_base(view->toggle);
        draft_texture_t *before=view->toggle->label;
        int collapsed=view->collapsed;
        SDL_Event event={.button={
            .type=SDL_EVENT_MOUSE_BUTTON_DOWN,.windowID=SDL_GetWindowID(sdlgui_get_window()),
            .button=SDL_BUTTON_LEFT,.x=button->x+16.0f,.y=button->y+16.0f
        }};
        if(i>=2){
            event.button.x=view->l.x+24.0f;
            event.button.y=view->l.y+(i==2?118.0f:80.0f);
        }
        event.button.y+=sdlgui_titlebar_height(sdlgui_current);
        ok=showcase_sidebar_event(&event);
        event.type=SDL_EVENT_MOUSE_BUTTON_UP;
        ok=ok&&showcase_sidebar_event(&event);
        sdlgui_render_frame();
        if(i<2){
            ok=ok&&view->collapsed!=collapsed&&view->toggle->label!=before;
        }else{
            ok=ok&&view->tabs->now_page==(size_t)(3-i);
            if(i==2&&ok){
                layout_t *allow=layout_find(&view->l,"sidebar-collapsible");
                if(!layout_is(allow,WIDGET_SWITCH)){
                    return 0;
                }
                check_click(allow);
                widget_sidebar_set_collapsed(view,1,0);
                event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.x=button->x+16.0f;
                event.button.y=button->y+16.0f+sdlgui_titlebar_height(sdlgui_current);
                ok=!view->collapsible&&!button->enable&&!view->collapsed&&!showcase_sidebar_event(&event);
            }
        }
    }
    widget_sidebar_set_collapsible(view,1);
    return ok&&view->collapsible&&layout_base(view->toggle)->enable;
}

static void count_button_click(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        (*(int *)data)++;
    }
}

static int check_button_release(void){
    int clicks=0;
    widget_button_t *button=widget_button_create(NULL,120,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        _("按钮"),count_button_click,&clicks
    );
    if(!button){
        return 0;
    }
    layout_t *l=layout_base(button);
    layout_dispatch(l,LAYOUT_EV_UPDATE);
    float x=l->x+l->width/2;
    float y=l->y+l->height/2;
    button->duration=0;
    sdlgui_set_mouse_pos(x,y);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_pos(-1,-1);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    layout_dispatch(l,LAYOUT_EV_ANIMATE);
    int ok=clicks==0&&button->l.status==BUTTON_STATUS_OUT&&!button->trigger_hold&&
        button->background->color==button->base_color;

    /* 拖出后返回按钮内松开，仍应且仅应触发一次。 */
    sdlgui_set_mouse_pos(x,y);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_pos(-1,-1);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    sdlgui_set_mouse_pos(x,y);
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_dispatch(l,LAYOUT_EV_MOUSE_UPDATE);
    ok=ok&&clicks==1&&button->l.status==BUTTON_STATUS_TRIGGER;
    layout_delete(l);
    return ok;
}

static int check_button_widgets(void){
    widget_checkbox_text_t *cb=showcase->checkbox_text;
    if(!check_button_release()||!check_button_layout(&showcase->icon_button->l,WIDGET_BUTTON_ICON)||
        !check_button_layout(&showcase->window_button->l,WIDGET_BUTTON)||
        !check_button_layout(&showcase->switch_widget->l,WIDGET_SWITCH)||
        !cb||!layout_is(&cb->l.l,WIDGET_CHECKBOX_TEXT)||
        !layout_is(&cb->l.l,LAYOUT_BUTTON)||!layout_is(&cb->l.l,LAYOUT_DEFAULT)||
        cb->checkbox==NULL||!layout_is(&cb->checkbox->l,WIDGET_CHECKBOX)||cb->text==NULL){
        return 0;
    }

    /* 文本区域按下后拖出再松开不切换，再次点击文本仍能切换复选框。 */
    layout_t *l=layout_base(&cb->l);
    sdlgui_render_frame();
    int before=cb->checkbox->on;
    float x=cb->text->x+cb->text->width/2.0f;
    float y=l->y+l->height/2.0f;
    sdlgui_set_mouse_pos(x,y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(l->x-5,l->y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    if(cb->checkbox->on!=before){
        return 0;
    }
    sdlgui_set_mouse_pos(x,y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    int changed=cb->checkbox->on!=before;
    widget_checkbox_text_set(cb,before);
    return changed;
}

static int check_textbox(void){
    widget_textbox_t *box=(widget_textbox_t *)layout_find(layout_root_get(),"reading");
    if(!layout_is(box,WIDGET_TEXTBOX)||!layout_is(box->slider,WIDGET_SLIDER)){
        return 0;
    }
    widget_slider_t *slider=box->slider;
    float x=box->text.x+2;
    float y=box->text.y+6;
    sdlgui_set_mouse_pos(x,y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(x+80,y+42);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    size_t start,end;
    const char *copy[]={"\\copy copy"};
    if(!widget_textbox_selection_range(box,&start,&end)||start!=0||
        !memchr(widget_textbox_text(box),'\n',end)||!check_selection_menu(x,y,copy,1)){
        return 0;
    }
    SDL_WindowID id=SDL_GetWindowID(sdlgui_get_window());
    SDL_Event key={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=id,.key=SDLK_A,.mod=SDL_KMOD_CTRL}};
    sdlgui_handle_event(&key);
    size_t length=SDL_strlen(widget_textbox_text(box));
    SDL_Event edit={.text={.type=SDL_EVENT_TEXT_INPUT,.windowID=id,.text="edit"}};
    sdlgui_handle_event(&edit);
    if(!widget_textbox_selection_range(box,&start,&end)||start||end!=length||
        SDL_strlen(widget_textbox_text(box))!=length){
        return 0;
    }

    float height=box->text.height;
    /* 禁止收展时缩窄窗口，正文仍应可见并重新排版。 */
    widget_sidebar_t *sidebar=(widget_sidebar_t *)layout_find(layout_root_get(),"reading-sidebar");
    widget_sidebar_set_collapsible(sidebar,0);
    SDL_SetWindowSize(sdlgui_get_window(),310,250);
    sdlgui_render_frame();
    if(!sidebar->compact||!sidebar->tabs->l.enable||box->text.height<=height||!widget_textbox_selection_range(box,&start,&end)||start||end!=length){
        return 0;
    }
    SDL_SetWindowSize(sdlgui_get_window(),500,320);
    sdlgui_render_frame();

    /* 文档高度远大于常见纹理上限，缓存仍不超过视口。 */
    char lines[24001];
    for(int i=0;i<4000;i++){
        SDL_memcpy(lines+i*6,"line!\n",6);
    }
    lines[24000]=0;
    if(!widget_textbox_set_text(box,lines)){
        return 0;
    }
    lines[0]=0;
    sdlgui_set_mouse_wheel(0,-1);
    sdlgui_render_frame();
    if(widget_textbox_text(box)[0]!='l'||widget_textbox_selection_range(box,NULL,NULL)||
        slider->offset<=0||!box->text.cache||box->text.cache_height>slider->l.height+1){
        return 0;
    }
    sdlgui_set_mouse_pos(slider->l.x+1,slider->l.y+1);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(slider->l.x+1,slider->l.y+slider->l.height-1);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    if(slider->offset!=slider->all_height-slider->l.height||box->text.cache_top<32000){
        return 0;
    }
    if(!widget_textbox_set_text(box,"short")){
        return 0;
    }
    sdlgui_render_frame();
    return slider->offset==0&&slider->all_height<slider->l.height&&widget_textbox_set_text(box,NULL);
}

/* 用虚拟手柄验证焦点窗口中的移动、确认动画和鼠标左右键模拟。 */
static int check_controller_point(void){
    widget_controller_point_t *point=showcase_point;
    if(point==NULL||point->outer==NULL||point->inner==NULL||point->shown){
        return 0;
    }

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask=(1u<<SDL_GAMEPAD_AXIS_LEFTX)|(1u<<SDL_GAMEPAD_AXIS_LEFTY)|
        (1u<<SDL_GAMEPAD_AXIS_RIGHTX)|(1u<<SDL_GAMEPAD_AXIS_RIGHTY);
    desc.button_mask=(1u<<SDL_GAMEPAD_BUTTON_SOUTH)|(1u<<SDL_GAMEPAD_BUTTON_WEST);
    desc.name="SDLGUI Test Gamepad";
    SDL_JoystickID id=SDL_AttachVirtualJoystick(&desc);
    if(id==0){
        return 0;
    }
    SDL_PumpEvents();
    /* 虚拟手柄默认映射只覆盖部分按键，补全 Xbox 布局以便测试 X 键。 */
    char guid[33];
    char mapping[512];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(id),guid,sizeof(guid));
    SDL_snprintf(mapping,sizeof(mapping),
        "%s,SDLGUI Test Gamepad,a:b0,b:b1,x:b2,y:b3,leftx:a0,lefty:a1,rightx:a2,righty:a3",
        guid);
    if(!SDL_SetGamepadMapping(id,mapping)){
        SDL_DetachVirtualJoystick(id);
        return 0;
    }
    SDL_Gamepad *gamepad=SDL_OpenGamepad(id);
    SDL_Joystick *joystick=SDL_GetJoystickFromID(id);
    if(gamepad==NULL||joystick==NULL){
        if(gamepad!=NULL){
            SDL_CloseGamepad(gamepad);
        }
        SDL_DetachVirtualJoystick(id);
        return 0;
    }

    SDL_Window *window=sdlgui_get_window();
    int ok=(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0;
    if(ok){
        widget_controller_point_set_position(point,16.0f,16.0f);
        sdlgui_render_frame();
        float start=point->point_x;
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=point->point_x>start&&!point->confirm&&point->shown;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,0);
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,true);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&point->confirm&&sdlgui_get_mouse_left();
        layout_t *l=&point->l;
        if(point->animation_time>0){
            l->animation_start=SDL_GetTicks()-point->animation_time-1;
            sdlgui_render_frame();
        }
        ok=ok&&point->progress==1.0f&&point->inner->width<point->outer->width;

        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,false);
        SDL_UpdateJoysticks();
        sdlgui_render_frame();
        ok=ok&&!point->confirm&&!sdlgui_get_mouse_left();
        if(point->animation_time>0){
            l->animation_start=SDL_GetTicks()-point->animation_time-1;
            sdlgui_render_frame();
        }
        ok=ok&&point->progress==0.0f&&point->shown;

        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,true);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&sdlgui_get_mouse_right()&&point->mouse_right_press&&!point->confirm;
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,false);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&!sdlgui_get_mouse_right()&&!point->mouse_right_press;

        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,true);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&sdlgui_get_mouse_right();

        SDL_WindowID window_id=SDL_GetWindowID(window);
        SDL_Event motion={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=window_id,.x=5.0f,.y=5.0f}};
        ok=ok&&sdlgui_handle_event(&motion);
        sdlgui_render_frame();
        ok=ok&&!point->shown&&!point->confirm&&!sdlgui_get_mouse_left()&&
            !sdlgui_get_mouse_right()&&!point->mouse_right_press;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&point->shown&&!sdlgui_get_mouse_right();

        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,false);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&!sdlgui_get_mouse_right();

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,0);
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTY,-30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&point->shown&&sdlgui_get_mouse_wheel_y()>0.0f;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTY,30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&sdlgui_get_mouse_wheel_y()<0.0f;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTY,0);
        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,-30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&sdlgui_get_mouse_wheel_x()<0.0f;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,30000);
        SDL_UpdateJoysticks();
        SDL_Delay(20);
        sdlgui_render_frame();
        ok=ok&&sdlgui_get_mouse_wheel_x()>0.0f;

        SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,0);
        SDL_UpdateJoysticks();
        sdlgui_render_frame();
        layout_tab_set_slide(showcase->tab,0.0f);
        sdlgui_render_frame();
    }

    SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,0);
    SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,false);
    SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,false);
    SDL_UpdateJoysticks();
    sdlgui_render_frame();
    SDL_CloseGamepad(gamepad);
    SDL_DetachVirtualJoystick(id);
    sdlgui_render_frame();
    int remaining=0;
    SDL_JoystickID *ids=SDL_GetGamepads(&remaining);
    SDL_free(ids);
    return ok&&(remaining>0?point->shown:!point->shown);
}

static int check_child_window(widget_button_t *trigger){
    check_click(layout_base(trigger));
    int count=0;
    SDL_Window **windows=SDL_GetWindows(&count);
    layout_window_t *child=NULL;
    if(windows&&count==2){
        for(int i=0;i<count;i++){
            if(windows[i]!=sdlgui_get_window()){
                child=sdlgui_window_find(SDL_GetWindowID(windows[i]));
            }
        }
    }
    SDL_free(windows);
    if(sdlgui_window_current()!=sdlgui_window_main()||!child||!sdlgui_window_set_current(child)){
        return 0;
    }
    return 1;
}

static int check_html_window(void){
    if(!check_child_window(showcase->html_button)){
        return 0;
    }
    sdlgui_render_frame();
    widget_html_t *html=(widget_html_t *)layout_find(layout_root_get(),"html-sample");
    if(!layout_is(html,WIDGET_HTML)||!html->title||strcmp(SDL_GetWindowTitle(sdlgui_get_window()),html->title)||
        html->l.height<=0||html->content_height<=html->l.height){
        return 0;
    }
    sdlgui_set_mouse_pos(html->l.x+4,html->l.y+4);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    float bottom=html->content_height-html->l.height;
    if(html->offset!=bottom){
        return 0;
    }
    sdlgui_set_mouse_wheel(0,1);
    sdlgui_render_frame();
    if(html->offset>=bottom){
        return 0;
    }
    html->offset=0;
    /* 从链接拖到标题，不能触发页内跳转。 */
    sdlgui_set_mouse_pos(html->l.x+1,html->l.y+3);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(html->l.x+90,html->l.y+36);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    size_t start,end;
    if(html->offset||!draft_text_selection_range(&html->text,&start,&end)||
        !memchr(html->text.context+start,'\n',end-start)){
        return 0;
    }
    SDL_Event key={.key={.type=SDL_EVENT_KEY_DOWN,.windowID=SDL_GetWindowID(sdlgui_get_window()),
        .key=SDLK_A,.mod=SDL_KMOD_CTRL}};
    sdlgui_handle_event(&key);
    if(!draft_text_selection_range(&html->text,&start,&end)||start||end!=strlen(html->text.context)||
        !strstr(html->text.context,"if(doc){\n    html_unload(doc);\n}")){
        return 0;
    }
    key.key.key=SDLK_ESCAPE;
    sdlgui_handle_event(&key);
    sdlgui_render_frame();
    /* 短行右侧的空白仍属于本行，跨行选区应保留代码缩进。 */
    const char *code=strstr(html->text.context,"if(doc){");
    selection_span_t *first=html->spans;
    while(first&&first->start!=(size_t)(code-html->text.context)){
        first=first->next;
    }
    if(!first||!first->next||!first->next->next){
        return 0;
    }
    selection_span_t *last=first->next->next;
    html->offset=SDL_min(bottom,first->rect.y);
    sdlgui_set_mouse_pos(html->l.x+first->rect.x,html->l.y+first->rect.y-html->offset+3);
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_pos(html->l.x+last->rect.x+80,html->l.y+last->rect.y-html->offset+3);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
    if(!draft_text_selection_range(&html->text,&start,&end)||start!=first->start||end!=last->end){
        return 0;
    }
    sdlgui_window_close(sdlgui_window_current());
    sdlgui_render_frame();
    return sdlgui_window_current()==sdlgui_window_main();
}

static int check_open_window(void){
    const layout_t *selector=&showcase->selector->l.l;
    if(selector->type[0]!=WIDGET_SELECTOR||!layout_is(selector,LAYOUT_LIST)||
        !layout_is(selector,LAYOUT_DEFAULT)||layout_is(selector,LAYOUT_BUTTON)){
        return 0;
    }
    sdlgui_render_frame();
    if(!check_child_window(showcase->window_button)){
        return 0;
    }
    SDL_WindowID id=SDL_GetWindowID(sdlgui_get_window());
    layout_t *button=layout_find(layout_root_get(),"close");
    if(!layout_is(button,WIDGET_BUTTON)||!check_sidebar_toggle()||!check_textbox()){
        return 0;
    }
    check_click(button);
    return !sdlgui_window_find(id)&&sdlgui_window_current()==sdlgui_window_main();
}

static int check_control_bar(void){
    widget_control_bar_t *bar=showcase->bars[0];
    for(int i=1;i<3;i++){
        widget_control_bar_t *continuous=showcase->bars[i];
        widget_control_bar_set(continuous,36);
        if(continuous->snap||SDL_fabs(continuous->ratio-0.6)>0.00001){
            return 0;
        }
    }
    widget_input_t *input=bar->input;
    widget_input_set_text(input,"36");
    input->submit_callback(widget_input_get_text(input),input->submit_data);
    if(widget_control_bar_get(bar)!=25||strcmp(widget_input_get_text(input),"25.00")){
        return 0;
    }
    widget_control_bar_set_snap(bar,0);
    input->submit_callback("36",input->submit_data);
    if(SDL_fabs(bar->value-36)>0.00001){
        return 0;
    }
    input->submit_callback("nan",input->submit_data);
    if(strcmp(widget_input_get_text(input),"36.00")){
        return 0;
    }
    input->submit_callback("39.0625",input->submit_data);
    if(strcmp(widget_input_get_text(input),"39.06")||bar->value!=39.0625){
        return 0;
    }
    widget_control_bar_set_precision(bar,0);
    if(strcmp(widget_input_get_text(input),"39")){
        return 0;
    }
    widget_control_bar_set_precision(bar,4);
    if(strcmp(widget_input_get_text(input),"39.0625")||bar->ratio!=0.625){
        return 0;
    }
    widget_control_bar_set_precision(bar,2);
    widget_control_bar_set_snap(bar,1);
    layout_tab_set_slide(showcase->tab,10000);
    layout_root_update();
    layout_root_update();
    sdlgui_render_frame();
    widget_control_bar_t *automatic=showcase->bars[2];
    if(bar->label_count!=5||showcase->bars[1]->label_count!=0||automatic->label_count<2||
        bar->label_font!=theme_obtain_font(theme_get_font(TEXT_DESCRIPTION),theme_get_text_size(TEXT_DESCRIPTION))){
        return 0;
    }
    const char *values[]={"0.00","6.25","25.00","56.25","100.00"};
    float travel=bar->l.width-bar->input->l.width-bar->gap-2*bar->inset;
    for(int i=0;i<5;i++){
        draft_text_t *label=&bar->labels[i];
        float tick=bar->l.x+bar->inset+travel*i/4;
        if(!label->cache||strcmp(label->context,values[i])||
            SDL_fabsf(label->x+label->width/2-tick)>0.01f||
            label->y<bar->knob->y+bar->knob->height||label->y+label->height>bar->l.y+bar->l.height+0.01f){
            return 0;
        }
    }
    float original_gap=bar->label_gap;
    if(original_gap!=theme_get_size("control_bar.label_gap")){
        return 0;
    }
    widget_control_bar_set_label_gap(bar,3);
    layout_dispatch(bar,LAYOUT_EV_DRAW);
    float distance=bar->labels[0].y-bar->knob->y-bar->knob->height;
    widget_control_bar_set_label_gap(bar,original_gap);
    if(SDL_fabsf(distance-3)>0.01f){
        return 0;
    }
    widget_control_bar_t *other=showcase->bars[1];
    sdlgui_window_state_t *state=sdlgui_current->state;
    int ok=1;
    for(int i=0;i<5;i++){
        sdlgui_set_mouse_pos(bar->l.x+1,bar->l.y+bar->l.height/2);
        sdlgui_set_mouse_button(1,0,0,0,0);
        layout_root_mouse();
        ok=ok&&bar->value==0&&state->mouse_owner==&bar->l;
        sdlgui_set_mouse_pos(other->l.x+other->l.width-other->input->l.width-other->gap-1,
            other->l.y+other->l.height/2
        );
        layout_event_func event=bar->l.event;
        if(i==1){
            bar->l.active=0;
        }else if(i==2){
            bar->l.enable=0;
        }else if(i==3){
            bar->l.event=NULL;
        }else if(i==4){
            bar->l.event=layout_default_event;
        }
        layout_root_mouse();
        bar->l.active=1;
        bar->l.enable=1;
        bar->l.event=event;
        layout_root_mouse();
        ok=ok&&bar->value==(i==0?100:0)&&!other->dragging&&
            SDL_fabs(other->value-36)<0.00001&&state->mouse_owner==(i==0?&bar->l:NULL);
        sdlgui_set_mouse_button(0,0,0,0,0);
        layout_root_mouse();
        ok=ok&&!state->mouse_owner&&!bar->dragging;
    }
    layout_tab_set_slide(showcase->tab,0);
    layout_root_update();
    layout_root_update();
    return ok;
}

static int check_switch(int on){
    widget_switch_t *sw=showcase->switch_widget;
    layout_t *l=layout_base(sw);
    /* 先结束切换主题后恢复开关状态的动画。 */
    l->animation_start=SDL_GetTicks()-sw->animation_time;
    layout_root_update();
    layout_t *disabled=layout_base(showcase->disabled_switch);
    sdlgui_set_mouse_pos(disabled->x+disabled->width/2,disabled->y+disabled->height/2);
    layout_root_update();
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_update();
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_update();
    if(showcase->disabled_switch->on||disabled->animating){
        return 0;
    }
    sw->animation_time=10000;
    sdlgui_set_mouse_pos(l->x+l->width/2,l->y+l->height/2);
    layout_root_update();
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_update();
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_update();
    /* 固定在动画中点，检查轨道颜色与旋钮是否同步。 */
    l->animation_start=SDL_GetTicks()-sw->animation_time/2;
    layout_dispatch(sw,LAYOUT_EV_UPDATE);
    float middle=sw->knob->x+sw->knob->width/2;
    if(!l->animating||SDL_fabsf(sw->progress-0.5f)>0.01f||
        SDL_fabsf(middle-sw->track->x-sw->track->width/2)>0.5f||
        (sw->on_color!=sw->off_color&&(sw->track->color==sw->off_color||sw->track->color==sw->on_color))){
        return 0;
    }
    l->animation_start=SDL_GetTicks()-sw->animation_time;
    sdlgui_render_frame();

    float center=sw->knob->x+sw->knob->width/2;
    float end=sw->track->height/2;
    float expected=sw->track->x+(on?sw->track->width-end:end);
    return sw->on==on&&sw->progress==on&&
        sw->track->color==(on?sw->on_color:sw->off_color)&&SDL_fabsf(center-expected)<0.5f;
}

static void showcase_click(float x,float y){
    sdlgui_set_mouse_pos(x,y);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(1,0,0,0,0);
    sdlgui_render_frame();
    sdlgui_set_mouse_button(0,0,0,0,0);
    sdlgui_render_frame();
}

static void showcase_finish_tab_animation(layout_subwindow_t *tab){
    tab->l.l.animation_start=SDL_GetTicks()-tab->duration-1;
    layout_root_update();
}

static int check_item_tab(void){
    layout_subwindow_t *tab=showcase->item_tab;
    if(tab==NULL||tab->opening||tab->l.l.enable){
        return 0;
    }

    /* 没有描述字符串时主字符串仍应垂直居中。 */
    widget_item_t *centered=widget_item_create_raw(
        NULL,0.0f,"无描述","",WIDGET_ITEM_SWITCH,NULL);
    if(centered==NULL||centered->text_draft==NULL){
        return 0;
    }
    float center_y=centered->l.y+(centered->l.height-centered->text_draft->height)/2.0f;
    int centered_ok=SDL_fabsf(centered->text_draft->y-center_y)<0.5f;
    layout_delete((layout_t *)centered);
    if(!centered_ok){
        return 0;
    }

    widget_control_bar_t *existing=widget_control_bar_create(NULL,220,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        0,0,NULL,NULL,NULL,NULL
    );
    if(!existing){
        return 0;
    }
    widget_control_bar_set_precision(existing,3);
    widget_control_bar_set(existing,0.125);
    widget_item_t *raw=widget_item_create_raw(NULL,0,_("控制条"),NULL,WIDGET_ITEM_BAR,existing);
    if(!raw){
        return 0;
    }
    int preserved=raw->widget==existing&&existing->l.parent==(sublayout_t *)raw&&
        existing->l.width==220&&existing->value==0.125&&existing->precision==3;
    layout_delete(&raw->l);
    if(!preserved){
        return 0;
    }

    widget_control_bar_t *tab_bar=widget_control_bar_create(NULL,220,ALIGN_POS_FREE,ALIGN_SIZE_FIXED,
        3,1,NULL,NULL,NULL,NULL
    );
    if(!tab_bar){
        return 0;
    }
    widget_item_t *tab_row=widget_item_create_raw(NULL,0,_("控制条"),NULL,WIDGET_ITEM_TAB,tab_bar);
    if(!tab_row){
        return 0;
    }
    int compact=tab_bar->label_gap==theme_get_size("item.bar.gap")&&
        tab_bar->label_gap<showcase->bars[0]->label_gap;
    layout_delete(&tab_row->l);
    if(!compact){
        return 0;
    }

    layout_list_t *item_list=widget_item_list_get_list(showcase->item_list);
    if(item_list==NULL||item_list->sons.size!=5||item_list->can_be_slided){
        return 0;
    }
    widget_item_t *item0=(widget_item_t *)item_list->sons.arr[0];
    widget_item_t *item1=(widget_item_t *)item_list->sons.arr[1];
    if(item0->background==0||item1->background==0||
       item0->background==item1->background){
        return 0;
    }

    layout_tab_set_slide(showcase->tab,10000.0f);
    layout_root_update();
    widget_item_t *bar_row=(widget_item_t *)item_list->sons.arr[4];
    widget_control_bar_t *bar=bar_row->widget;
    if(bar_row->type!=WIDGET_ITEM_BAR||!layout_is(bar,WIDGET_CONTROL_BAR)||
        bar->l.parent!=(sublayout_t *)bar_row||bar->l.height>bar_row->l.height||
        bar->l.x<=bar_row->l.x||bar->l.x+bar->l.width>bar_row->l.x+bar_row->l.width){
        return 0;
    }
    if(bar->label_gap!=theme_get_size("item.bar.gap")){
        return 0;
    }
    float y=bar->l.y+bar->l.height/2;
    sdlgui_set_mouse_pos(bar->l.x+1,y);
    sdlgui_set_mouse_button(1,0,0,0,0);
    layout_root_mouse();
    int grabbed=sdlgui_current->state->mouse_owner==&bar->l;
    sdlgui_set_mouse_pos(bar->l.x+bar->l.width,y);
    layout_root_mouse();
    sdlgui_set_mouse_button(0,0,0,0,0);
    layout_root_mouse();
    if(!grabbed||bar->value!=100||bar->dragging){
        return 0;
    }
    bar->input->submit_callback("25",bar->input->submit_data);
    if(bar->value!=25){
        return 0;
    }
    widget_item_t *row=showcase->item_tab_row;
    if(row==NULL||row->button==NULL||row->text==NULL||row->description==NULL||
       row->widget_width<=0.0f||row->widget_height<=0.0f){
        return 0;
    }
    showcase_click(row->l.x+row->l.width/2.0f,row->l.y+row->l.height/2.0f);
    if(!tab->opening){
        return 0;
    }
    showcase_finish_tab_animation(tab);
    layout_t *page=layout_subwindow_get_content(tab);
    if(page==NULL||page->son_size==0||page->sons[0]!=&showcase->item_tab_background->l||
       showcase->item_tab_background->color!=theme_get_color("color.1")){
        return 0;
    }
    if(layout_vlist_get_generated(showcase->vlist)==0||
       layout_vlist_get_generated(showcase->vlist)>VLIST_MAX_GENERATED){
        return 0;
    }
    widget_button_t *back=showcase->item_tab_back;
    check_click(layout_base(back));
    if(tab->opening||tab->l.l.active){
        return 0;
    }
    showcase_finish_tab_animation(tab);
    layout_tab_set_slide(showcase->tab,0.0f);
    layout_root_update();
    return !tab->l.l.enable&&layout_root_get()->enable;
}

static SDL_Surface *check_menu_pixels(const SDL_Rect *area){
    SDL_Renderer *renderer=sdlgui_get_renderer();
    layout_root_update();
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    layout_root_draw();
    SDL_Rect physical=*area;
    physical.y+=sdlgui_titlebar_height(sdlgui_current);
    return SDL_RenderReadPixels(renderer,&physical);
}

/* 左侧留白没有文字。直边按主题颜色检查，圆角抗锯齿像素与悬停前对比。 */
static int check_menu_highlight(widget_menu_t *menu,layout_t *item){
    SDL_Rect area={
        .x=(int)menu->l.x,.y=(int)item->y,
        .w=4,.h=(int)item->height
    };
    sdlgui_set_mouse_pos(area.x-5,area.y);
    SDL_Surface *before=check_menu_pixels(&area);
    sdlgui_set_mouse_pos(area.x+3,area.y+area.h-2);
    SDL_Surface *after=check_menu_pixels(&area);
    int ok=before&&after;
    for(int y=0;ok&&y<area.h;y++){
        uint8_t r,g,b,a,r2,g2,b2,a2;
        ok=SDL_ReadSurfacePixel(before,0,y,&r,&g,&b,&a)&&
            SDL_ReadSurfacePixel(after,0,y,&r2,&g2,&b2,&a2)&&
            r==r2&&g==g2&&b==b2;
    }
    for(int x=0;ok&&x<area.w;x++){
        uint8_t r,g,b,a;
        uint32_t expected=x==0?menu->border_color:menu->highlight_color;
        ok=SDL_ReadSurfacePixel(after,x,area.h-2,&r,&g,&b,&a)&&
            r==(expected>>24)&&g==((expected>>16)&255)&&b==((expected>>8)&255);
    }
    SDL_DestroySurface(before);
    SDL_DestroySurface(after);
    return ok;
}

static int check_menu(void){
    widget_menu_t *menu=showcase->menu;
    if(menu==NULL||menu->enabled||menu->l.parent!=NULL){
        return 0;
    }
    for(int i=0;i<4;i++){
        if(widget_menu_add_item(menu,"\\paste paste",on_menu_item,"菜单：粘贴")==NULL){
            return 0;
        }
    }
    widget_menu_enable_at(menu,100.0f,100.0f);
    layout_root_update();
    int ok=menu->enabled&&menu->l.parent==(sublayout_t *)layout_root_get()&&
        menu->list->direction==0&&menu->horizontal==0&&menu->l.x==100.0f&&menu->l.y==100.0f;
    if(!ok||!menu->list->sons.size){
        return 0;
    }
    layout_t *first=menu->list->sons.arr[0];
    if(!check_button_layout((layout_button_t *)first,WIDGET_MENU_ITEM)){
        return 0;
    }
    if(!check_menu_highlight(menu,first)){
        return 0;
    }
    check_click(first);
    if(menu->enabled||menu->l.parent){
        return 0;
    }
    widget_menu_enable_at(menu,100.0f,100.0f);
    SDL_Window *window=sdlgui_get_window();
    SDL_SetWindowSize(window,360,800+sdlgui_titlebar_height(sdlgui_current));
    layout_root_update();
    layout_root_update();
    ok=ok&&menu->list->direction==1&&menu->horizontal==1&&
        menu->horizontal_scroll&&menu->left_button->l.enable&&
        menu->right_button->l.enable;
    ok=ok&&menu->l.x==4.0f&&menu->l.y+menu->l.height<100.0f;
    float before=layout_list_get_slide(menu->list);
    showcase_click(
        menu->right_button->l.x+menu->right_button->l.width/2.0f,
        menu->right_button->l.y+menu->right_button->l.height/2.0f);
    ok=ok&&layout_list_get_slide(menu->list)>before;
    widget_menu_disable(menu);
    ok=ok&&!menu->enabled&&menu->l.parent==NULL;
    widget_menu_t *popup=widget_menu_create();
    if(!popup||!widget_menu_add_item(popup,"copy",on_menu_item,"复制")){
        widget_menu_destroy(popup);
        return 0;
    }
    widget_menu_enable_at(popup,150.0f,300.0f);
    layout_root_update();
    layout_root_update();
    ok=ok&&popup->l.x+popup->l.width/2.0f==150.0f&&popup->l.y+popup->l.height==296.0f;
    widget_menu_set_position(popup,1.0f,1.0f);
    ok=ok&&popup->l.x==4.0f&&popup->l.y==4.0f;
    widget_menu_set_position(popup,359.0f,300.0f);
    ok=ok&&popup->l.x+popup->l.width==356.0f;
    widget_menu_destroy(popup);
    SDL_SetWindowSize(window,(int)WINDOW_W,(int)WINDOW_H);
    layout_root_update();
    layout_root_update();
    return ok;
}

int main(int argc,char *argv[]){
    int running=1;
    int check=0;
    const char *theme=NULL;
    for(int i=1;i<argc;i++){
        if(SDL_strcmp(argv[i],"--check")==0){
            check=1;
        }else if(SDL_strcmp(argv[i],"--theme")==0){
            theme="";
            if(i+1<argc&&SDL_strncmp(argv[i+1],"--",2)!=0){
                /* 命令行不能传入 NUL，也接受字面量反斜杠和 0。 */
                theme=argv[++i];
                if(SDL_strcmp(theme,"\\0")==0){
                    theme="";
                }
            }
        }
    }

#ifdef SDL_PLATFORM_ANDROID
    /* APK 里的 assets 只有 SDL IO 能读，先解压到内部存储再交给主题加载 */
    SDL_Init(SDL_INIT_VIDEO);
    char *asset_dir=sdlgui_prepare_assets("assets",sdlgui_showcase_assets);
    if(asset_dir!=NULL){
        setenv("SDLGUI_THEME_PATH",asset_dir,1);
        SDL_free(asset_dir);
    }
#endif

    sdlgui_init("SDLGUI 控件展示",(int)WINDOW_W,(int)WINDOW_H,NULL,theme,"sdlgui-showcase");
    if(sdlgui_get_window()==NULL){
        return 1;
    }
    sdlgui_set_min_window_size(360,480);
#ifdef SDL_PLATFORM_ANDROID
    SDL_SetWindowFullscreen(sdlgui_get_window(),true);
#endif
    layout_root_update();

    if(!build_page()){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"showcase: failed to build page");
        sdlgui_quit();
        return 1;
    }
    showcase_point=widget_controller_point_create(layout_root_get(),
        ALIGN_POS(ALIGN_END,ALIGN_END,-16.0f,-16.0f),ALIGN_SIZE_FIXED);
    if(showcase_point==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"showcase: controller_point is NULL");
        sdlgui_quit();
        return 1;
    }
    layout_root_update();

    if(check){
        int ok=check_controller_point()&&check_open_window()&&check_html_window()&&check_button_widgets()&&check_window_mode()&&check_table()&&check_file_input()&&check_input_selection()&&check_input_handles()&&check_selection()&&check_progress()&&
            check_control_bar()&&check_switch(0)&&check_item_tab()&&check_menu();
        draft_corner_badge_t *badge=draft_create_corner_badge(
            ALIGN_POS_TOP_LEFT,ALIGN_SIZE_FIXED,42,theme_get_color_at("color",2,0x74a7ffff),theme_obtain_font(NULL,16),"A"
        );
        ok=ok&&draft_draw_corner_badge(badge);
        free(badge);
        if(theme!=NULL&&theme[0]=='\0'){
            ok=ok&&theme_select_slice("light")&&!theme_select_slice("dark");
        }
        float point_x=0.0f,point_y=0.0f;
        widget_controller_point_get_position(showcase_point,&point_x,&point_y);
        on_selector(1,0,NULL);
        ok=ok&&rebuild_page_ui()&&!showcase->switch_widget->on&&
            !layout_base(showcase->switch_widget)->animating;
        float next_x=0.0f,next_y=0.0f;
        widget_controller_point_get_position(showcase_point,&next_x,&next_y);
        ok=ok&&next_x==point_x&&next_y==point_y&&
            showcase_point->outer_color==theme_color_or("controller_point.outer",theme_get_text_color(TEXT_CONTEXT));
        ok=ok&&check_switch(1);
        on_selector(2,0,NULL);
        ok=ok&&rebuild_page_ui()&&showcase->switch_widget->on&&
            !layout_base(showcase->switch_widget)->animating;
        if(!ok){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"showcase: controller, new window, window mode, table, selection, progress or switch check failed");
        }
        sdlgui_quit();
        return ok?0:1;
    }

    while(running){
        SDL_Event event;
        while(SDL_PollEvent(&event)){
            if(!showcase_sidebar_event(&event)&&!sdlgui_handle_event(&event)){
                running=0;
            }
        }

        if(rebuild_requested){
            rebuild_requested=0;
            if(!rebuild_page_ui()){
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"showcase: failed to rebuild page");
                running=0;
            }
        }

        if(showcase!=NULL&&showcase->slider!=NULL&&showcase->list!=NULL){
            showcase->slider->all_height=layout_list_get_content_height(showcase->list);
            widget_slider_set(showcase->slider,layout_list_get_slide(showcase->list));
        }

        sdlgui_render_frame();
    }

    sdlgui_quit();
    return 0;
}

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

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>
#include "sdlgui.h"
#include "layout.h"
#include "input.h"
#include "sdlgui_internal.h"
#include "sdlgui_i18n.h"
#include "fontlookup.h"
#include "CDS/confc.h"
#include <locale.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <memory.h>
#include <string.h>
#include <unistd.h>

#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif

#include "CDS/darray.h"

#define TRUE  1
#define FALSE 0

/* ---- 路径工具：主题/资源搜索用 ---- */

static char *sdlgui_join_path(const char *left,const char *right){
    if(left==NULL){ left=""; }
    if(right==NULL){ right=""; }

    size_t left_size=strlen(left);
    size_t right_size=strlen(right);
    int slash=left_size>0&&left[left_size-1]!='/';

    char *result=malloc(left_size+(size_t)slash+right_size+1);
    if(result==NULL){
        return NULL;
    }

    memcpy(result,left,left_size);
    size_t pos=left_size;
    if(slash){
        result[pos++]='/';
    }
    memcpy(result+pos,right,right_size+1);
    return result;
}

static int sdlgui_path_readable(const char *path){
    return path!=NULL&&path[0]!='\0'&&access(path,R_OK)==0;
}

static char *sdlgui_strdup(const char *text){
    if(text==NULL){
        return NULL;
    }
    size_t size=strlen(text)+1;
    char *copy=malloc(size);
    if(copy!=NULL){
        memcpy(copy,text,size);
    }
    return copy;
}

/* 把一项追加到搜索路径列表；Windows 用 ';' 分隔（绝对路径里带盘符冒号），
 * 其他平台用 ':'。失败返回 0，原指针保持有效。 */
static int sdlgui_path_list_add(char **list,const char *entry){
    if(entry==NULL||entry[0]=='\0'){
        return 1;
    }

    size_t old_size=(*list!=NULL)?strlen(*list):0;
    size_t entry_size=strlen(entry);
    int colon=old_size>0;

    char *grown=realloc(*list,old_size+(size_t)colon+entry_size+1);
    if(grown==NULL){
        return 0;
    }
    size_t pos=old_size;
    if(colon){
#ifdef _WIN32
        grown[pos++]=';';
#else
        grown[pos++]=':';
#endif
    }
    memcpy(grown+pos,entry,entry_size+1);
    *list=grown;
    return 1;
}

/* 环境 locale 不可用（例如 LANG=C）时，只在 LC_CTYPE 上退回常见 UTF-8
 * locale。CDS/input 的 UTF-8 光标移动依赖 MB_CUR_MAX>1，而 LC_MESSAGES
 * 继续留在 C，避免内建主题意外启用了系统 messages 域的翻译。 */
static void sdlgui_setup_ctype(void){
    if(MB_CUR_MAX>1){
        return;
    }
    if(setlocale(LC_CTYPE,"")!=NULL&&MB_CUR_MAX>1){
        return;
    }

    static const char *const candidates[]={
        "C.UTF-8","C.utf8","en_US.UTF-8","en_US.utf8","UTF-8","zh_CN.UTF-8"
    };
    for(size_t i=0;i<sizeof(candidates)/sizeof(candidates[0]);i++){
        if(setlocale(LC_CTYPE,candidates[i])!=NULL&&MB_CUR_MAX>1){
            return;
        }
    }
}

/* 加载外部主题后按环境 locale 启用完整的本地化（含 LC_MESSAGES）。 */
static void sdlgui_setup_locale(void){
    if(setlocale(LC_ALL,"")==NULL){
        setlocale(LC_ALL,"C");
    }
    sdlgui_setup_ctype();
}

#ifdef SDLGUI_HAVE_GETTEXT
/* 主题可在启动后重新加载，保留域名副本，不借用调用者的字符串。 */
static char *gettext_name=NULL;

static int sdlgui_try_locale_dir(const char *domain,const char *dir){
    /* /usr/bin/locale 可能是命令，全局目录也可能只有其他应用的翻译。 */
    SDL_PathInfo info;
    if(!sdlgui_path_readable(dir)||!SDL_GetPathInfo(dir,&info)||info.type!=SDL_PATHTYPE_DIRECTORY){
        return 0;
    }
    if(!bindtextdomain(domain,dir)){
        return 0;
    }
    /* 空 msgid 返回翻译文件头，让 gettext 自行处理语言列表和地区回退。 */
    return dgettext(domain,"")[0]!='\0';
}
#endif

void sdlgui_i18n_init(void){
    sdlgui_setup_locale();
#ifdef SDLGUI_HAVE_GETTEXT
    const char *domain=gettext_name;
    if(domain==NULL&&sdlgui_get_window()!=NULL){
        domain=SDL_GetWindowTitle(sdlgui_get_window());
    }
    if(domain==NULL||domain[0]=='\0'){
        domain=SDLGUI_TEXT_DOMAIN;
    }
    bind_textdomain_codeset(domain,"UTF-8");
    textdomain(domain);
    if(sdlgui_try_locale_dir(domain,SDLGUI_LOCALEDIR)){
        return;
    }
#if defined(__linux__)&&!defined(__ANDROID__)
    if(strcmp(SDLGUI_LOCALEDIR,"/usr/share/locale")!=0&&sdlgui_try_locale_dir(domain,"/usr/share/locale")){
        return;
    }
#endif

    static const char *paths[]={"locale","../locale","../Resources/locale"};
    const char *base=SDL_GetBasePath();
    for(size_t i=0;base!=NULL&&i<SDL_arraysize(paths);i++){
        char *dir=sdlgui_join_path(base,paths[i]);
        int found=sdlgui_try_locale_dir(domain,dir);
        free(dir);
        if(found){
            return;
        }
    }
    bindtextdomain(domain,SDLGUI_LOCALEDIR);
#endif
}


static int embedded=0;
static SDL_Window *window=NULL;
SDL_Renderer *renderer=NULL;

static float ui_scale=1.0f;   /* 逻辑点 -> 物理像素，启动时锁定 */
static int ui_scale_locked=0; /* 字体/纹理缓存按启动时的缩放栅格化 */
static int logical_width=0;   /* 当前逻辑呈现尺寸，0 表示还没设置 */
static int logical_height=0;

#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
static int fontconfig_ready=0;
#endif

int sdlgui_is_embedded(void){
    return embedded;
}

float sdlgui_get_scale(void){
    return ui_scale;
}

void sdlgui_get_logical_size(int *width,int *height){
    if(width!=NULL){
        *width=logical_width;
    }
    if(height!=NULL){
        *height=logical_height;
    }
}

/* 让逻辑坐标与窗口点一一对应，物理输出由 SDL 放大到 Retina 像素。
 * ui_scale 供字体栅格化使用，避免高分屏上文字只有一半大小。
 * Android 的窗口坐标是物理像素，显示密度就是 HiDPI 比例，逻辑坐标取
 * 像素尺寸除以密度，这样同一套布局在手机上按 dp 渲染。 */
void sdlgui_sync_render_geometry(void){
    if(window==NULL||renderer==NULL){
        return;
    }

    if(embedded){
        /* 宿主控制逻辑分辨率和视口，不能改写游戏的呈现模式。 */
        SDL_Rect viewport;
        if(SDL_GetRenderViewport(renderer,&viewport)){
            logical_width=viewport.w;
            logical_height=viewport.h;
        }
        return;
    }

    int w=0,h=0;
    if(!SDL_GetWindowSize(window,&w,&h)||w<=0||h<=0){
        return;
    }

#ifdef SDL_PLATFORM_ANDROID
    if(!ui_scale_locked){
        float density=SDL_GetWindowDisplayScale(window);
        if(density>0.0f){
            ui_scale=density;
        }
    }
    if(ui_scale<=0.0f){
        ui_scale=1.0f;
    }
    int logical_w=(int)SDL_roundf((float)w/ui_scale);
    int logical_h=(int)SDL_roundf((float)h/ui_scale);
    if(logical_w<1||logical_h<1){
        return;
    }
    if(logical_w!=logical_width||logical_h!=logical_height){
        if(SDL_SetRenderLogicalPresentation(renderer,logical_w,logical_h,SDL_LOGICAL_PRESENTATION_STRETCH)){
            logical_width=logical_w;
            logical_height=logical_h;
        }else{
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        _("SetRenderLogicalPresentation failed: %s"),SDL_GetError());
        }
    }
#else
    int pixel_w=0,pixel_h=0;
    if(SDL_GetWindowSizeInPixels(window,&pixel_w,&pixel_h)&&pixel_w>0&&pixel_h>0){
        float scale=(float)pixel_w/(float)w;
        /* 字体和文字纹理在启动时按当时的缩放栅格化；之后换显示器只调整
         * 逻辑呈现，避免纹理尺寸和坐标比例对不上（会裁掉一半文字）。 */
        if(scale>0.0f&&!ui_scale_locked){
            ui_scale=scale;
        }
    }

    if(w!=logical_width||h!=logical_height){
        if(SDL_SetRenderLogicalPresentation(renderer,w,h,SDL_LOGICAL_PRESENTATION_STRETCH)){
            logical_width=w;
            logical_height=h;
        }else{
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        _("SetRenderLogicalPresentation failed: %s"),SDL_GetError());
        }
    }
#endif
}


static float mouse_pos[]={0,0};   /* 鼠标在窗口内的位置 */
static int mouse_buttons[]={0,0,0,0,0};   /* 左 中 右 X1 X2，1=按下 0=未按下 */
static float mouse_wheel[]={0.0f,0.0f};   /* 两次 update 之间累积的滚动增量 */




void sdlgui_set_mouse_pos(float x,float y){
    mouse_pos[0]=x;
    mouse_pos[1]=y;
}
void sdlgui_set_mouse_wheel(float x,float y){
    mouse_wheel[0]+=x;
    mouse_wheel[1]+=y;
}
float sdlgui_get_mouse_x(void){
    return mouse_pos[0];
}
float sdlgui_get_mouse_y(void){
    return mouse_pos[1];
}
float sdlgui_get_mouse_wheel_x(void){
    return mouse_wheel[0];
}
float sdlgui_get_mouse_wheel_y(void){
    return mouse_wheel[1];
}

void sdlgui_consume_wheel(void){
    mouse_wheel[0]=0.0f;
    mouse_wheel[1]=0.0f;
}

void sdlgui_set_mouse_button(int left,int mid,int right,int x1,int x2){
    mouse_buttons[0]=left?1:0;
    mouse_buttons[1]=mid?1:0;
    mouse_buttons[2]=right?1:0;
    mouse_buttons[3]=x1?1:0;
    mouse_buttons[4]=x2?1:0;
}
int sdlgui_get_mouse_left(void){
    return mouse_buttons[0];
}
int sdlgui_get_mouse_mid(void){
    return mouse_buttons[1];
}
int sdlgui_get_mouse_right(void){
    return mouse_buttons[2];
}
int sdlgui_get_mouse_x1(void){
    return mouse_buttons[3];
}
int sdlgui_get_mouse_x2(void){
    return mouse_buttons[4];
}


/* 在主题搜索路径中查找 <name>/config.toml，返回 malloc 路径 */
static char *sdlgui_find_theme_config(const char *theme_path,const char *name){
#ifdef _WIN32
    /* confc 在 Windows 上直接打开含分隔符的 target，故将主题名
     * 追加到各个搜索目录，只把文件名交给 confc 查找。 */
    if(name[0]=='/'||name[0]=='\\'||name[1]==':'){
        return confc_find_path(name,"config.toml");
    }
    char *dirs=NULL;
    const char *entry=theme_path;
    while(entry!=NULL){
        const char *end=strchr(entry,';');
        size_t n=end!=NULL?(size_t)(end-entry):strlen(entry);
        char *dir=NULL;
        if(SDL_asprintf(&dir,"%.*s/%s",n?(int)n:1,n?entry:".",name)<0||
            !sdlgui_path_list_add(&dirs,dir)){
            SDL_free(dir);
            free(dirs);
            return NULL;
        }
        SDL_free(dir);
        entry=end!=NULL?end+1:NULL;
    }
    char *found=confc_find_path(dirs,"config.toml");
    free(dirs);
#else
    char *target=sdlgui_join_path(name,"config.toml");
    char *found=confc_find_path(theme_path,target);
    free(target);
#endif
    return found;
}

/* 运行时主题目录：可执行文件/应用包里的 assets、当前平台的用户/系统目录。
 * SDLGUI_THEME_PATH 环境变量会完全覆盖这份列表（见 load_theme_by_name）。 */
static char *sdlgui_build_theme_search_path(void){
    char *list=NULL;

    const char *base=SDL_GetBasePath();
    if(base!=NULL){
        static const char *subdirs[]={"assets","../assets","themes"};
        for(size_t i=0;i<sizeof(subdirs)/sizeof(subdirs[0]);i++){
            char *entry=sdlgui_join_path(base,subdirs[i]);
            if(entry!=NULL){
                sdlgui_path_list_add(&list,entry);
                free(entry);
            }
        }
    }

    sdlgui_path_list_add(&list,SDLGUI_THEME_PATH);
    return list;
}

/* 主题搜索路径：SDLGUI_THEME_PATH 完全覆盖，否则用内建列表。 */
static const char *sdlgui_theme_search_path(char **owned){
    *owned=NULL;
    const char *path=getenv("SDLGUI_THEME_PATH");
    if(path==NULL||path[0]=='\0'){
        *owned=sdlgui_build_theme_search_path();
        path=*owned!=NULL?*owned:SDLGUI_THEME_PATH;
    }
    return path;
}

/* theme.toml 里保存 theme 名到实际主题目录名的映射。 */
static const char default_theme_name[]="default";

static void sdlgui_load_theme_config(const char *theme_path,const char *name){
    char *found=sdlgui_find_theme_config(theme_path,name);
    if(found==NULL&&strcmp(name,default_theme_name)!=0){
        found=sdlgui_find_theme_config(theme_path,default_theme_name);
    }
    if(found==NULL){
        return;   /* 保持内置主题 */
    }

    if(found[0]=='/'){
        theme_set(NULL,found);
    }else{
        theme_set(".",found);
    }
    free(found);
}

/* 独立的主题加载：先查 theme.toml 映射，再按主题名加载配置并应用切片设置。 */
void sdlgui_theme_init(const char *theme){
    char *owned=NULL;
    const char *theme_path=sdlgui_theme_search_path(&owned);

    char *file=confc_find_path(theme_path,"theme.toml");
    confc_t config={0};
    if(file!=NULL){
        config=confc_load(file);
        free(file);
    }
    const char *key=theme!=NULL&&theme[0]!='\0'?theme:default_theme_name;
    const char *mapped=confc_take_string(confc_find(config.root,key));
    sdlgui_load_theme_config(theme_path,mapped!=NULL&&mapped[0]!='\0'?mapped:key);

    confc_type_t *slice=confc_find(config.root,"slice");
    const char *name=confc_take_string(slice);
    int cover=confc_take_boolean(confc_find(config.root,"system_cover"))==1;
    theme_apply_preferences(slice!=NULL&&name==NULL?"":name,cover);
    confc_unload(&config);
    free(owned);
}

/* 找资源文件：先按当前目录/绝对路径找，再找可执行文件旁边和上一级。
 * 应用包里的 assets 在 Contents/Resources/assets，开发时在仓库 assets。 */
static char *sdlgui_resolve_asset_path(const char *path){
    if(path==NULL||path[0]=='\0'){
        return NULL;
    }
    if(sdlgui_path_readable(path)){
        return sdlgui_strdup(path);
    }
    if(path[0]=='/'){
        return NULL;
    }

    const char *base=SDL_GetBasePath();
    if(base==NULL){
        return NULL;
    }

    char *result=NULL;
    char *candidate=sdlgui_join_path(base,path);
    if(sdlgui_path_readable(candidate)){
        result=candidate;
        candidate=NULL;
    }
    free(candidate);

    if(result==NULL){
        char *parent=sdlgui_join_path(base,"..");
        if(parent!=NULL){
            candidate=sdlgui_join_path(parent,path);
            if(sdlgui_path_readable(candidate)){
                result=candidate;
                candidate=NULL;
            }
            free(candidate);
            free(parent);
        }
    }

    return result;
}

#ifdef SDL_PLATFORM_ANDROID
static bool SDLCALL sdlgui_android_pointer_watch(void *userdata,SDL_Event *event);
#endif

static SDL_Window *owned_window=NULL;
static SDL_Renderer *owned_renderer=NULL;
static int video_ready=0;
static int standalone=0;
static int fonts_ready=0;
static int gui_ready=0;
static int live_resize=0;

int sdlgui_init_video(void){
    if(video_ready||window!=NULL||renderer!=NULL){
        return SDL_SetError(_("SDLGUI video already initialized"));
    }
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO)){
        return 0;
    }
    video_ready=1;
    return 1;
}

static int sdlgui_init_layout(void){
    sdlgui_sync_render_geometry();
    if(logical_width<=0||logical_height<=0){
        return SDL_SetError(_("Invalid SDLGUI render size"));
    }
    layout_root_resize(logical_width,logical_height);
    return 1;
}

int sdlgui_create_window(const char *title,int width,int height){
    if(!video_ready||window!=NULL||renderer!=NULL){
        return SDL_SetError(_("Initialize SDLGUI video before creating a window"));
    }
    if(!SDL_CreateWindowAndRenderer(title,width,height,
        SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY,&owned_window,&owned_renderer)){
        return 0;
    }
    window=owned_window;
    renderer=owned_renderer;
    SDL_SetRenderVSync(renderer,1);
#ifdef SDL_PLATFORM_ANDROID
    SDL_AddEventWatch(sdlgui_android_pointer_watch,NULL);
#endif
    return sdlgui_init_layout();
}

int sdlgui_attach_renderer(SDL_Window *w,SDL_Renderer *r){
    if(window!=NULL||renderer!=NULL||w==NULL||r==NULL||SDL_GetRenderWindow(r)!=w){
        return SDL_SetError(_("SDLGUI requires an unused context and a matching window and renderer"));
    }
    window=w;
    renderer=r;
    embedded=1;
    if(!sdlgui_init_layout()){
        window=NULL;
        renderer=NULL;
        embedded=0;
        return 0;
    }
    return 1;
}

int sdlgui_init_fonts(void){
    if(window==NULL||renderer==NULL||fonts_ready){
        return SDL_SetError(_("SDLGUI fonts require a bound renderer and a fresh font context"));
    }
    if(!TTF_Init()){
        return 0;
    }
#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
    if(!FcInit()){
        TTF_Quit();
        return SDL_SetError(_("FcInit failed"));
    }
    fontconfig_ready=1;
#endif
    fonts_ready=1;
    return 1;
}

int sdlgui_init_theme(const char *theme){
    if(!fonts_ready||gui_ready){
        return SDL_SetError(_("Initialize SDLGUI fonts before loading the initial theme"));
    }
    if(!theme_init()){
        return SDL_SetError(_("Failed to initialize the theme"));
    }
    if(theme==NULL||theme[0]!='\0'){
        sdlgui_theme_init(theme);
    }
    ui_scale_locked=1;
    if(!embedded){
        sdlgui_setup_ctype();
    }
    gui_ready=1;
    return 1;
}

int sdlgui_set_window_icon(const char *iconpath){
    if(window==NULL||iconpath==NULL){
        return SDL_SetError(_("A window and an icon path are required"));
    }
#ifndef SDL_PLATFORM_ANDROID
    char *resolved=sdlgui_resolve_asset_path(iconpath);
    SDL_Surface *icon=IMG_Load(resolved!=NULL?resolved:iconpath);
    free(resolved);
    if(icon==NULL){
        return 0;
    }
    int ok=SDL_SetWindowIcon(window,icon);
    SDL_DestroySurface(icon);
    return ok;
#else
    return 1;
#endif
}

int sdlgui_init_embedded(SDL_Window *w,SDL_Renderer *r,const char *theme){
    if(!sdlgui_attach_renderer(w,r)){
        return 0;
    }
    if(!sdlgui_init_fonts()||!sdlgui_init_theme(theme)){
        /* 清理图形资源可能覆盖产生错误的 SDL 调用留下的诊断。 */
        char error[512];
        SDL_strlcpy(error,SDL_GetError(),sizeof(error));
        sdlgui_quit();
        SDL_SetError("%s",error);
        return 0;
    }
    return 1;
}

void sdlgui_init(const char *title,int width,int height,const char *theme,
    const char *iconpath,const char *gettextname){
    /* 独立应用沿用原有的语言环境和失败退出行为。 */
#ifdef SDLGUI_HAVE_GETTEXT
    const char *domain=gettextname!=NULL?gettextname:title;
    if(domain!=NULL){
        gettext_name=SDL_strdup(domain);
        if(gettext_name==NULL){
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Failed to copy gettext domain"));
            exit(1);
        }
    }
#else
    (void)gettextname;
#endif
    standalone=SDL_WasInit(0)==0;
    setlocale(LC_ALL,"C");
    if(!sdlgui_init_video()||!sdlgui_create_window(title,width,height)||
        !sdlgui_init_fonts()||!sdlgui_init_theme(theme)){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("SDLGUI initialization failed: %s"),SDL_GetError());
        sdlgui_quit();
        exit(1);
    }
    if(iconpath!=NULL&&!sdlgui_set_window_icon(iconpath)){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,_("Icon load failed: %s"),SDL_GetError());
    }
}

void sdlgui_quit(void){
#ifdef SDLGUI_HAVE_GETTEXT
    SDL_free(gettext_name);
    gettext_name=NULL;
#endif
    if(live_resize){
        sdlgui_disable_live_resize();
    }
#ifdef SDL_PLATFORM_ANDROID
    if(owned_window!=NULL){
        SDL_RemoveEventWatch(sdlgui_android_pointer_watch,NULL);
    }
#endif
    if(renderer!=NULL){
        selection_quit();
        input_quit();
        layout_quit();
        theme_quit();
    }
    if(owned_renderer!=NULL){
        SDL_DestroyRenderer(owned_renderer);
        owned_renderer=NULL;
    }
    if(owned_window!=NULL){
        SDL_DestroyWindow(owned_window);
        owned_window=NULL;
    }
    renderer=NULL;
    window=NULL;
#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
    /* FcFini 会释放整个进程的缓存，嵌入时交由宿主处理。 */
    if(fontconfig_ready&&standalone){
        FcFini();
    }
    fontconfig_ready=0;
#endif
    if(fonts_ready){
        TTF_Quit();
        fonts_ready=0;
    }
    if(video_ready){
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        video_ready=0;
    }
    if(standalone){
        SDL_Quit();
        standalone=0;
    }
    embedded=0;
    gui_ready=0;
    ui_scale_locked=0;
    ui_scale=1.0f;
    logical_width=logical_height=0;
    memset(mouse_pos,0,sizeof(mouse_pos));
    memset(mouse_buttons,0,sizeof(mouse_buttons));
    memset(mouse_wheel,0,sizeof(mouse_wheel));
}

void sdlgui_message(const char *text){
    if(text==NULL){
        return;
    }

    size_t length=strlen(text);
    fputs(text,stdout);
    if(length==0||text[length-1]!='\n'){
        fputc('\n',stdout);
    }
    fflush(stdout);

    if(renderer!=NULL&&length>0){
        widget_message_create(text);
    }
}

void sdlgui_message_fmt(const char *format,...){
    if(format==NULL){
        return;
    }

    va_list args,copy;
    va_start(args,format);
    va_copy(copy,args);
    int length=vsnprintf(NULL,0,format,copy);
    va_end(copy);
    if(length>=0){
        size_t size=(size_t)length+1;
        char *text=malloc(size);
        if(text!=NULL){
            if(vsnprintf(text,size,format,args)==length){
                sdlgui_message(text);
            }
            free(text);
        }
    }
    va_end(args);
}

void sdlgui_set_window(SDL_Window *w){
    window=w;
}
SDL_Window *sdlgui_get_window(void){
    return window;
}
void sdlgui_set_renderer(SDL_Renderer *r){
    renderer=r;
}
SDL_Renderer *sdlgui_get_renderer(void){
    return renderer;
}

void sdlgui_set_min_window_size(int width,int height){
#ifdef SDL_PLATFORM_ANDROID
    /* Android 的窗口随时由系统全屏管理，没有可拖拽的最小尺寸 */
    (void)width;
    (void)height;
#else
    if(window==NULL){
        return;
    }
    SDL_SetWindowMinimumSize(window,width>0?width:0,height>0?height:0);
#endif
}



#ifdef SDL_PLATFORM_ANDROID
/* Android 的鼠标/触摸事件坐标是物理像素，布局和控件使用逻辑 dp。
 * 在事件入队前统一换算，控件拿到的坐标和桌面平台一致。 */
static bool SDLCALL sdlgui_android_pointer_watch(void *userdata,SDL_Event *event){
    (void)userdata;
    float scale=ui_scale>0.0f?ui_scale:1.0f;
    switch(event->type){
    case SDL_EVENT_MOUSE_MOTION:
        event->motion.x/=scale;
        event->motion.y/=scale;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        event->button.x/=scale;
        event->button.y/=scale;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        event->wheel.mouse_x/=scale;
        event->wheel.mouse_y/=scale;
        break;
    default:
        break;
    }
    return true;
}
#endif

/* ---- 统一事件处理 ---- */

int sdlgui_handle_event(const SDL_Event *event){
    if(event==NULL){
        return 1;
    }


    /* 宿主仍需原始事件，坐标换算只作用于本地副本。 */
    SDL_Event local;
    if(embedded){
        SDL_Window *target=SDL_GetWindowFromEvent(event);
        if(target!=NULL&&target!=window){
            return 1;
        }
        if(event->type==SDL_EVENT_MOUSE_MOTION||event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||
            event->type==SDL_EVENT_MOUSE_BUTTON_UP||event->type==SDL_EVENT_MOUSE_WHEEL){
            local=*event;
            if(SDL_ConvertEventToRenderCoordinates(renderer,&local)){
                event=&local;
            }
        }
    }

#ifdef SDL_PLATFORM_ANDROID
    /* 单指上下拖动滚动手指下的 list/tab；点击仍由合成的鼠标事件处理。
     * 手指坐标是窗口归一化坐标，乘逻辑窗口尺寸换算成 dp。 */
    {
        static int touch_active=0;
        static int touch_moved=0;
        static float touch_start_x=0.0f;
        static float touch_start_y=0.0f;
        static float touch_last_y=0.0f;

        if(event->type==SDL_EVENT_FINGER_DOWN&&!touch_active){
            int logical_w=0,logical_h=0;
            sdlgui_get_logical_size(&logical_w,&logical_h);
            touch_active=1;
            touch_moved=0;
            touch_start_x=event->tfinger.x;
            touch_start_y=event->tfinger.y;
            touch_last_y=event->tfinger.y;
            /* 滚动目标在手指按下时确定，滑动过程中不随布局移动重新命中。 */
            layout_scroll_begin(touch_start_x*(float)logical_w,
                touch_start_y*(float)logical_h);
        }else if(event->type==SDL_EVENT_FINGER_MOTION&&touch_active){
            int logical_w=0,logical_h=0;
            sdlgui_get_logical_size(&logical_w,&logical_h);
            if(!touch_moved&&SDL_fabsf((event->tfinger.y-touch_start_y)*(float)logical_h)>10.0f){
                touch_moved=1;
            }
            if(touch_moved){
                float delta=-(event->tfinger.y-touch_last_y)*(float)logical_h;
                layout_scroll_drag(delta);
            }
            touch_last_y=event->tfinger.y;
        }else if(event->type==SDL_EVENT_FINGER_UP||event->type==SDL_EVENT_FINGER_CANCELED){
            layout_scroll_end();
            touch_active=0;
            touch_moved=0;
        }
    }
#endif

    /* 焦点输入框优先处理文本和编辑键 */
    if(layout_input_event(event)||selection_key_event(event)){
        return 1;
    }

    SDL_Window *w=sdlgui_get_window();

    switch(event->type){
    case SDL_EVENT_QUIT:
        return 0;
    case SDL_EVENT_KEY_DOWN:
        /* Android 返回键：正常退出应用，不进入游戏的二次确认流程。 */
        if(event->key.key==SDLK_AC_BACK){
            return 0;
        }
        break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        layout_root_update();
        break;
    case SDL_EVENT_SYSTEM_THEME_CHANGED:
        theme_select_system();
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if(w!=NULL&&event->motion.windowID==SDL_GetWindowID(w)){
            sdlgui_set_mouse_pos(event->motion.x,event->motion.y);
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if(w!=NULL&&event->button.windowID==SDL_GetWindowID(w)){
            sdlgui_set_mouse_pos(event->button.x,event->button.y);
            SDL_MouseButtonFlags buttons=SDL_GetMouseState(NULL,NULL);
            sdlgui_set_mouse_button((buttons&SDL_BUTTON_LMASK)!=0,
                (buttons&SDL_BUTTON_MMASK)!=0,
                (buttons&SDL_BUTTON_RMASK)!=0,
                (buttons&SDL_BUTTON_X1MASK)!=0,
                (buttons&SDL_BUTTON_X2MASK)!=0);
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if(w!=NULL&&event->wheel.windowID==SDL_GetWindowID(w)){
            sdlgui_set_mouse_pos(event->wheel.mouse_x,event->wheel.mouse_y);
            sdlgui_set_mouse_wheel(event->wheel.x,event->wheel.y);
        }
        break;
    default:
        break;
    }

    return 1;
}

void sdlgui_render_overlay(void){
    if(renderer==NULL||!gui_ready){
        return;
    }
    float r,g,b,a;
    SDL_BlendMode blend;
    if(!SDL_GetRenderDrawColorFloat(renderer,&r,&g,&b,&a)||!SDL_GetRenderDrawBlendMode(renderer,&blend)){
        return;
    }
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    layout_root_update();
    layout_root_draw();
    SDL_SetRenderDrawColorFloat(renderer,r,g,b,a);
    SDL_SetRenderDrawBlendMode(renderer,blend);
}

void sdlgui_render_frame(void){
    static int rendering=0;
    if(renderer==NULL||rendering){
        return;
    }
    rendering=1;

    /* 先同步窗口尺寸和逻辑呈现，再清屏/绘制。缩放窗口时如果先清屏、
     * 后更新逻辑尺寸，这一帧会按旧尺寸绘制，下一帧才恢复，看起来像
     * 旧画面留下的虚影。 */
    layout_root_update();

    unsigned background=theme_get_color("color.0");
    SDL_SetRenderDrawColor(renderer,
        (background>>24)&0xFF,(background>>16)&0xFF,
        (background>>8)&0xFF,background&0xFF);
    SDL_RenderClear(renderer);

    layout_root_draw();

    SDL_RenderPresent(renderer);
    rendering=0;
}

/* live resize 时主循环要等事件处理完才渲染，窗口尺寸变化到下一帧之间
 * 合成器会把旧 buffer 拉伸到新尺寸，表现为拖影/虚影。这里在尺寸事件
 * 到达时立刻重绘，EXPOSED 仍然保留（macOS 拖动边缘时主要靠它）。 */
static bool SDLCALL sdlgui_live_resize_watch(void *userdata,SDL_Event *event){
    (void)userdata;
    switch(event->type){
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        break;
    default:
        return true;
    }

    SDL_Window *w=sdlgui_get_window();
    if(w!=NULL&&event->window.windowID==SDL_GetWindowID(w)){
        sdlgui_render_frame();
    }
    return true;
}

void sdlgui_enable_live_resize(void){
    if(!live_resize&&!embedded){
        live_resize=SDL_AddEventWatch(sdlgui_live_resize_watch,NULL);
    }
}

void sdlgui_disable_live_resize(void){
    if(live_resize){
        SDL_RemoveEventWatch(sdlgui_live_resize_watch,NULL);
        live_resize=0;
    }
}

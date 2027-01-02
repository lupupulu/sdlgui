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
#include "sdlgui.h"
#include "layout.h"
#include "input.h"
#include "sdlgui_app.h"
#include "fontlookup.h"
#include "sdlgui_internal.h"
#include "theme_search.h"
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

/* Android 返回键连续两次按下的有效间隔，第一次仅提示等待退出。 */
#define SDLGUI_BACK_EXIT_INTERVAL 2000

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
 * locale。CDS/input 的 UTF-8 光标移动依赖 MB_CUR_MAX>1，LC_MESSAGES
 * 由 sdlgui_app_init() 设置。 */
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


#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
static int fontconfig_ready=0;
#endif

int sdlgui_is_embedded(void){
    return sdlgui_current->state->embedded;
}

float sdlgui_get_scale(void){
    return sdlgui_current->state->ui_scale;
}

void sdlgui_get_logical_size(int *width,int *height){
    if(width!=NULL){
        *width=sdlgui_current->state->logical_width;
    }
    if(height!=NULL){
        *height=SDL_max(0,sdlgui_current->state->logical_height-sdlgui_titlebar_height(sdlgui_current));
    }
}

/* 让逻辑坐标与窗口点一一对应，物理输出由 SDL 放大到 Retina 像素。
 * ui_scale 供字体栅格化使用，避免高分屏上文字只有一半大小。
 * Android 的窗口坐标是物理像素，显示密度就是 HiDPI 比例，逻辑坐标取
 * 像素尺寸除以密度，这样同一套布局在手机上按 dp 渲染。 */
void sdlgui_sync_render_geometry(void){
    if(sdlgui_current->window==NULL||sdlgui_current->renderer==NULL){
        return;
    }

    if(sdlgui_current->state->embedded){
        /* 宿主控制逻辑分辨率和视口，不能改写游戏的呈现模式。 */
        SDL_Rect viewport;
        if(SDL_GetRenderViewport(sdlgui_current->renderer,&viewport)){
            sdlgui_current->state->logical_width=viewport.w;
            sdlgui_current->state->logical_height=viewport.h;
        }
        return;
    }

    int w=0,h=0;
    if(!SDL_GetWindowSize(sdlgui_current->window,&w,&h)||w<=0||h<=0){
        return;
    }

#ifdef SDL_PLATFORM_ANDROID
    if(!sdlgui_current->state->ui_scale_locked){
        float density=SDL_GetWindowDisplayScale(sdlgui_current->window);
        if(density>0.0f){
            sdlgui_current->state->ui_scale=density;
        }
    }
    if(sdlgui_current->state->ui_scale<=0.0f){
        sdlgui_current->state->ui_scale=1.0f;
    }
    int logical_w=(int)SDL_roundf((float)w/sdlgui_current->state->ui_scale);
    int logical_h=(int)SDL_roundf((float)h/sdlgui_current->state->ui_scale);
    if(logical_w<1||logical_h<1){
        return;
    }
    if(logical_w!=sdlgui_current->state->logical_width||logical_h!=sdlgui_current->state->logical_height){
        if(SDL_SetRenderLogicalPresentation(sdlgui_current->renderer,logical_w,logical_h,SDL_LOGICAL_PRESENTATION_STRETCH)){
            sdlgui_current->state->logical_width=logical_w;
            sdlgui_current->state->logical_height=logical_h;
        }else{
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        _("SetRenderLogicalPresentation failed: %s"),SDL_GetError());
        }
    }
#else
    int pixel_w=0,pixel_h=0;
    if(SDL_GetWindowSizeInPixels(sdlgui_current->window,&pixel_w,&pixel_h)&&pixel_w>0&&pixel_h>0){
        float scale=(float)pixel_w/(float)w;
        /* 字体和文字纹理在启动时按当时的缩放栅格化；之后换显示器只调整
         * 逻辑呈现，避免纹理尺寸和坐标比例对不上（会裁掉一半文字）。 */
        if(scale>0.0f&&!sdlgui_current->state->ui_scale_locked){
            sdlgui_current->state->ui_scale=scale;
        }
    }

    if(w!=sdlgui_current->state->logical_width||h!=sdlgui_current->state->logical_height){
        if(SDL_SetRenderLogicalPresentation(sdlgui_current->renderer,w,h,SDL_LOGICAL_PRESENTATION_STRETCH)){
            sdlgui_current->state->logical_width=w;
            sdlgui_current->state->logical_height=h;
        }else{
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        _("SetRenderLogicalPresentation failed: %s"),SDL_GetError());
        }
    }
    /* 内容坐标仍从 (0,0) 开始，标题栏在独立视口中绘制。 */
    if(sdlgui_current->state->no_decoration){
        int top=sdlgui_titlebar_height(sdlgui_current);
        SDL_Rect content={.y=top,.w=w,.h=SDL_max(1,h-top)};
        SDL_SetRenderViewport(sdlgui_current->renderer,top?&content:NULL);
    }
#endif
}

/* SDL 光标由所有窗口共享，后台窗口刷新时不能覆盖前台的光标。 */
void sdlgui_window_cursor(SDL_Cursor *cursor){
    if(SDL_GetMouseFocus()==sdlgui_current->window){
        SDL_SetCursor(cursor);
    }
}

void sdlgui_set_mouse_pos(float x,float y){
    if(sdlgui_current->state->mouse_pos[0]!=x||sdlgui_current->state->mouse_pos[1]!=y){
        sdlgui_current->state->pointer_activity++;
    }
    sdlgui_current->state->mouse_pos[0]=x;
    sdlgui_current->state->mouse_pos[1]=y;
}
void sdlgui_set_mouse_wheel(float x,float y){
    if(x!=0.0f||y!=0.0f){
        sdlgui_current->state->pointer_activity++;
    }
    sdlgui_current->state->mouse_wheel[0]+=x;
    sdlgui_current->state->mouse_wheel[1]+=y;
}
float sdlgui_get_mouse_x(void){
    return sdlgui_current->state->mouse_pos[0];
}
float sdlgui_get_mouse_y(void){
    return sdlgui_current->state->mouse_pos[1];
}
float sdlgui_get_mouse_wheel_x(void){
    return sdlgui_current->state->mouse_wheel[0];
}
float sdlgui_get_mouse_wheel_y(void){
    return sdlgui_current->state->mouse_wheel[1];
}

void sdlgui_consume_wheel(void){
    sdlgui_current->state->mouse_wheel[0]=0.0f;
    sdlgui_current->state->mouse_wheel[1]=0.0f;
}

void sdlgui_set_mouse_button(int left,int mid,int right,int x1,int x2){
    int buttons[5]={left?1:0,mid?1:0,right?1:0,x1?1:0,x2?1:0};
    int changed=0;
    for(size_t i=0;i<sizeof(buttons)/sizeof(buttons[0]);i++){
        if(sdlgui_current->state->mouse_buttons[i]!=buttons[i]){
            changed=1;
        }
        sdlgui_current->state->mouse_buttons[i]=buttons[i];
    }
    if(changed){
        sdlgui_current->state->pointer_activity++;
    }
}
int sdlgui_get_mouse_left(void){
    return sdlgui_current->state->mouse_buttons[0];
}
int sdlgui_get_mouse_mid(void){
    return sdlgui_current->state->mouse_buttons[1];
}
int sdlgui_get_mouse_right(void){
    return sdlgui_current->state->mouse_buttons[2];
}
int sdlgui_get_mouse_x1(void){
    return sdlgui_current->state->mouse_buttons[3];
}
int sdlgui_get_mouse_x2(void){
    return sdlgui_current->state->mouse_buttons[4];
}


/* 在主题搜索路径中查找 <name>/config.toml，返回 malloc 路径 */
static char *sdlgui_find_theme_config(const char *theme_path,const char *name){
#ifdef _WIN32
    /* confc 在 Windows 上直接打开含分隔符的 target，故将主题名
     * 追加到各个搜索目录，只把文件名交给 confc 查找。 */
    if(name[0]=='/'||name[0]=='\\'||name[1]==':'){
        return confc_find_path(name,"config.toml");
    }
    char *dir=sdlgui_join_path(theme_path,name);
    char *found=confc_find_path(dir,"config.toml");
    free(dir);
#else
    char *target=sdlgui_join_path(name,"config.toml");
    char *found=confc_find_path(theme_path,target);
    free(target);
#endif
    return found;
}

/* 仅调试构建自动搜索构建目录及源码树中的主题。 */
static char *sdlgui_build_theme_search_path(void){
    char *list=NULL;
#ifdef DEBUG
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

#endif
#if defined(_WIN32) || defined(__APPLE__)
    sdlgui_path_list_add(&list,"~/.config/sdlgui");
#endif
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

void theme_roots_close(theme_root_t *roots){
    while(roots){
        theme_root_t *next=roots->next;
        confc_unload(&roots->index);
        free(roots->path);
        free(roots);
        roots=next;
    }
}

theme_root_t *theme_roots_open(void){
    char *owned=NULL;
    char *paths=sdlgui_strdup(sdlgui_theme_search_path(&owned));
    free(owned);
    theme_root_t *roots=NULL;
    theme_root_t **tail=&roots;
    const char *override=getenv("SDLGUI_THEME_PATH");
    for(char *entry=paths;entry;){
#ifdef _WIN32
        char *next=strchr(entry,';');
#else
        char *next=strchr(entry,':');
#endif
        if(next){
            *next++=0;
        }
        theme_root_t *root=calloc(1,sizeof(*root));
        if(!root||(root->path=sdlgui_strdup(*entry?entry:"."))==NULL){
            free(root);
            theme_roots_close(roots);
            free(paths);
            return NULL;
        }
        char *file=confc_find_path(root->path,"theme.toml");
        if(file){
            root->index=confc_load(file);
            free(file);
        }
        root->low=confc_take_boolean(confc_find(root->index.root,"low-priority"))==1;
        /* 显式的用户选择优先于开发目录；环境变量指定的顺序始终保持。 */
        if((!override||!*override)&&roots&&strcmp(entry,"~/.config/sdlgui")==0&&
            confc_take_string(confc_find(root->index.root,"default"))){
            root->next=roots;
            roots=root;
        }else{
            *tail=root;
            tail=&root->next;
        }
        entry=next;
    }
    free(paths);
    return roots;
}

static int theme_no_decoration(theme_root_t *root){
    return root&&confc_take_boolean(confc_find(root->index.root,"no_decoration"))==1;
}

static void theme_root_preferences(theme_root_t *root){
    confc_type_t *slice=confc_find(root->index.root,"slice");
    const char *name=confc_take_string(slice);
    int cover=confc_take_boolean(confc_find(root->index.root,"system_cover"))==1;
    theme_apply_preferences(slice!=NULL&&name==NULL?"":name,cover);
    sdlgui_titlebar_enable(sdlgui_current,theme_no_decoration(root));
}

static const char *theme_mapping(confc_type_t *index,const char *key){
    /* 引号包裹的应用名可以含点，先匹配完整字符串，再按嵌套路径查找。
     * CDS 的 confc_lookup_table 只返回表和表数组，不能直接取字符串。 */
    const char *group=!strncmp(key,"class.",6)?"class":!strncmp(key,"app.",4)?"app":NULL;
    if(group){
        confc_type_t *node=confc_find(index,group);
        if(node&&*node==CONFC_TABLE){
            confc_table_t *table=(confc_table_t *)node;
            const char *name=key+strlen(group)+1;
            for(size_t i=0;i<table->size;i++){
                if(!strcmp(table->pairs[i].key,name)){
                    return confc_take_string(table->pairs[i].value);
                }
            }
        }
    }
    return confc_take_string(confc_find(index,key));
}

/* 同时考虑映射所在目录和资源所在目录的优先级。无效配置只用于诊断。 */
static char *theme_search_name(theme_root_t *roots,const char *key,theme_query_t *query,int low,int literal){
    for(theme_root_t *root=roots;root;root=root->next){
        if(root->low>low){
            continue;
        }
        const char *mapped=NULL;
        if(!literal&&strcmp(key,"slice")!=0){
            mapped=theme_mapping(root->index.root,key);
            if(mapped&&!*mapped){
                mapped=NULL;
            }
        }
        const char *target=mapped?mapped:key;
        for(theme_root_t *dir=mapped?roots:root;dir;dir=mapped?dir->next:NULL){
            if((root->low||dir->low)!=low){
                continue;
            }
            char *file=sdlgui_find_theme_config(dir->path,target);
            if(!file){
                continue;
            }
            if(query->mode==THEME_FIND||theme_try_config(file[0]=='/'?NULL:".",file,query->mode==THEME_LOAD)){
                if(query->mode==THEME_LOAD){
                    theme_root_preferences(root);
                }
                query->no_decoration=theme_no_decoration(root);
                query->target=target;
                return file;
            }
            free(file);
        }
    }
    return NULL;
}

char *theme_resolve(theme_root_t *roots,const char *name,theme_query_t *query){
    const char *key=name&&*name?name:"default";
    /* 应用映射未命中时先尝试调用者指定的主题，不能提前回退 default。 */
    const char *app=sdlgui_app_theme_key();
    if(app&&(query->mode==THEME_LOAD||query->mode==THEME_FIND)&&strcmp(app,key)){
        for(int low=0;low<=1;low++){
            char *file=theme_search_name(roots,app,query,low,0);
            if(file){
                return file;
            }
        }
    }
    if(strcmp(key,"default")!=0){
        for(int low=0;low<=1;low++){
            char *file=theme_search_name(roots,key,query,low,0);
            if(file){
                return file;
            }
        }
        if(query->mode==THEME_EXACT||query->mode==THEME_SELECT){
            return NULL;
        }
    }

    /* 映射失效时回退到原始目录；--set default 则优先选原始目录。 */
    for(int low=0;low<=1;low++){
        int literal=query->mode==THEME_SELECT;
        char *file=theme_search_name(roots,"default",query,low,literal);
        if(!file){
            file=theme_search_name(roots,"default",query,low,!literal);
        }
        if(file){
            return file;
        }
    }
    return NULL;
}

char *sdlgui_theme_find_config(const char *theme){
    theme_root_t *roots=theme_roots_open();
    char *file=theme_resolve(roots,theme,&(theme_query_t){.mode=THEME_FIND});
    theme_roots_close(roots);
    return file;
}

void sdlgui_theme_init(const char *theme){
    theme_root_t *roots=theme_roots_open();
    char *file=theme_resolve(roots,theme,&(theme_query_t){.mode=THEME_LOAD});
    if(!file){
        theme_root_preferences(roots?roots:&(theme_root_t){0});
    }
    free(file);
    theme_roots_close(roots);
}

/* 保留调用方明确指定的资源路径，调试时额外查找源码树。 */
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

#ifdef DEBUG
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
#endif
    return result;
}

#ifdef SDL_PLATFORM_ANDROID
static bool SDLCALL sdlgui_android_pointer_watch(void *userdata,SDL_Event *event);
#endif

static int video_ready=0;
static int standalone=0;
static int fonts_ready=0;
static int gui_ready=0;
static int live_resize=0;

int sdlgui_init_video(void){
    if(video_ready||sdlgui_current->window!=NULL||sdlgui_current->renderer!=NULL){
        return SDL_SetError(_("SDLGUI video already initialized"));
    }
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO)){
        return 0;
    }
    video_ready=1;
    return 1;
}

static int sdlgui_init_layout(void){
    sdlgui_current->l.window_id=SDL_GetWindowID(sdlgui_current->window);
    sdlgui_sync_render_geometry();
    if(sdlgui_current->state->logical_width<=0||sdlgui_current->state->logical_height<=0){
        return SDL_SetError(_("Invalid SDLGUI render size"));
    }
    layout_root_resize(sdlgui_current->state->logical_width,sdlgui_current->state->logical_height);
    return 1;
}

static int sdlgui_create_themed_window(const char *title,int width,int height,const char *theme){
    if(!video_ready||sdlgui_current->window!=NULL||sdlgui_current->renderer!=NULL){
        return SDL_SetError(_("Initialize SDLGUI video before creating a window"));
    }
    SDL_WindowFlags flags=SDLGUI_DEFAULT_WINDOW_FLAG;
#if defined(SDL_PLATFORM_WINDOWS)||defined(SDL_PLATFORM_LINUX)
    /* 创建前只查索引，避免先显示系统边框。加载阶段仍会校验主题和处理回退。 */
    if(!theme||*theme){
        theme_root_t *roots=theme_roots_open();
        theme_query_t query={.mode=THEME_FIND};
        char *file=theme_resolve(roots,theme,&query);
        if(file?query.no_decoration:theme_no_decoration(roots)){
            flags|=SDL_WINDOW_BORDERLESS;
        }
        free(file);
        theme_roots_close(roots);
    }
#else
    (void)theme;
#endif
    if(!SDL_CreateWindowAndRenderer(title,width,height,
        flags,&sdlgui_current->state->owned_window,&sdlgui_current->state->owned_renderer)){
        return 0;
    }
    sdlgui_current->window=sdlgui_current->state->owned_window;
    sdlgui_current->renderer=sdlgui_current->state->owned_renderer;
    SDL_SetRenderVSync(sdlgui_current->renderer,1);
#ifdef SDL_PLATFORM_ANDROID
    SDL_AddEventWatch(sdlgui_android_pointer_watch,NULL);
#endif
    if(!sdlgui_init_layout()){
        return 0;
    }
    if(flags&SDL_WINDOW_BORDERLESS){
        sdlgui_titlebar_enable(sdlgui_current,1);
    }
    return 1;
}

int sdlgui_create_window(const char *title,int width,int height){
    return sdlgui_create_themed_window(title,width,height,"");
}

int sdlgui_attach_renderer(SDL_Window *w,SDL_Renderer *r){
    if(sdlgui_current->window!=NULL||sdlgui_current->renderer!=NULL||w==NULL||r==NULL||SDL_GetRenderWindow(r)!=w){
        return SDL_SetError(_("SDLGUI requires an unused context and a matching window and renderer"));
    }
    sdlgui_current->window=w;
    sdlgui_current->renderer=r;
    sdlgui_current->state->embedded=1;
    if(!sdlgui_init_layout()){
        sdlgui_current->window=NULL;
        sdlgui_current->renderer=NULL;
        sdlgui_current->state->embedded=0;
        return 0;
    }
    return 1;
}

int sdlgui_init_fonts(void){
    if(sdlgui_current->window==NULL||sdlgui_current->renderer==NULL||fonts_ready){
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
    sdlgui_current->state->ui_scale_locked=1;
    if(!sdlgui_current->state->embedded){
        sdlgui_setup_ctype();
    }
    gui_ready=1;
    return 1;
}

int sdlgui_set_window_icon(const char *iconpath){
    if(sdlgui_current->window==NULL||iconpath==NULL){
        return SDL_SetError(_("A window and an icon path are required"));
    }
#ifndef SDL_PLATFORM_ANDROID
    char *resolved=sdlgui_resolve_asset_path(iconpath);
    SDL_Surface *icon=IMG_Load(resolved!=NULL?resolved:iconpath);
    free(resolved);
    if(icon==NULL){
        return 0;
    }
    int ok=SDL_SetWindowIcon(sdlgui_current->window,icon);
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

void sdlgui_init(const char *title,int width,int height,const char *iconpath,const char *theme,const char *app_name){
    sdlgui_app_init(app_name);
    standalone=SDL_WasInit(0)==0;
    if(!sdlgui_init_video()||!sdlgui_create_themed_window(title,width,height,theme)||
        !sdlgui_init_fonts()||!sdlgui_init_theme(theme)){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("SDLGUI initialization failed: %s"),SDL_GetError());
        sdlgui_quit();
        exit(1);
    }
    if(iconpath!=NULL&&!sdlgui_set_window_icon(iconpath)){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,_("Icon load failed: %s"),SDL_GetError());
    }
}

/* 主窗口静态存储，兼容初始化前的布局操作。附加窗口按创建顺序的逆序回收。 */
const layout_type_t layout_window_type[]={LAYOUT_WINDOW,LAYOUT_DEFAULT,TYPE_END};

static sdlgui_window_state_t main_window_state={
    .ui_scale=1.0f,
    .wide_width=LAYOUT_DEFAULT_WIDE_WIDTH
};
static layout_window_t main_window={
    .l={.type=layout_window_type,.son_resizable=1,.enable=1,.active=1,.event=layout_default_event},
    .forced_window_mode=LAYOUT_WINDOW_AUTO,
    .state=&main_window_state
};
layout_window_t *sdlgui_current=&main_window;
static int dispatch_depth;

static void sdlgui_window_reset(layout_window_t *w,sdlgui_window_state_t *state){
    *w=(layout_window_t){
        .l={.type=layout_window_type,.son_resizable=1,.enable=1,.active=1,.event=layout_default_event},
        .forced_window_mode=LAYOUT_WINDOW_AUTO,
        .state=state
    };
    *state=(sdlgui_window_state_t){
        .ui_scale=1.0f,
        .wide_width=LAYOUT_DEFAULT_WIDE_WIDTH
    };
}

layout_window_t *sdlgui_window_main(void){
    return &main_window;
}

layout_window_t *sdlgui_window_current(void){
    return sdlgui_current;
}

layout_window_t *sdlgui_window_find(SDL_WindowID id){
    for(layout_window_t *w=&main_window;w;w=w->next){
        if(id&&w->l.window_id==id){
            return w;
        }
    }
    return NULL;
}

int sdlgui_window_set_current(layout_window_t *w){
    for(layout_window_t *it=&main_window;it;it=it->next){
        if(it==w&&!it->state->closing){
            sdlgui_current=w;
            return 1;
        }
    }
    return 0;
}

layout_t *sdlgui_window_root(layout_window_t *w){
    return layout_base(w);
}

layout_window_t *layout_get_window(const void *node){
    if(layout_is(node,LAYOUT_WINDOW)){
        return (layout_window_t *)node;
    }
    return (layout_window_t *)layout_find_parent(node,LAYOUT_WINDOW);
}

static void sdlgui_window_clear(void){
    if(sdlgui_current->renderer!=NULL){
        selection_quit();
        input_quit();
        layout_quit();
        if(sdlgui_current==&main_window){
            theme_quit();
        }else{
            theme_window_clear();
        }
    }
    SDL_free(sdlgui_current->state->title_text);
    if(sdlgui_current->state->title_texture){
        SDL_DestroyTexture(sdlgui_current->state->title_texture);
    }
    if(sdlgui_current->state->owned_renderer!=NULL){
        SDL_DestroyRenderer(sdlgui_current->state->owned_renderer);
        sdlgui_current->state->owned_renderer=NULL;
    }
    if(sdlgui_current->state->owned_window!=NULL){
        SDL_DestroyWindow(sdlgui_current->state->owned_window);
        sdlgui_current->state->owned_window=NULL;
    }
    free(sdlgui_current->state->subwindows);
    sdlgui_current->state->subwindows=NULL;
    sdlgui_current->state->subwindow_count=0;
    sdlgui_current->state->subwindow_capacity=0;
    sdlgui_current->state->back_pressed=0;
    sdlgui_current->state->back_press_time=0;
    sdlgui_current->renderer=NULL;
    sdlgui_current->window=NULL;
}

static int sdlgui_window_init(layout_window_t *w,sdlgui_window_state_t *state,const char *title,int width,int height,SDL_WindowFlags flags){
    if(!gui_ready||main_window.state->embedded){
        SDL_SetError(_("Initialize a standalone SDLGUI window first"));
        return 0;
    }
    sdlgui_window_reset(w,state);
    int custom=main_window.state->no_decoration&&!(flags&(SDL_WINDOW_BORDERLESS|SDL_WINDOW_POPUP_MENU|SDL_WINDOW_TOOLTIP));
    if(custom){
        flags|=SDL_WINDOW_BORDERLESS;
    }
    if(!SDL_CreateWindowAndRenderer(title,width,height,flags,&state->owned_window,&state->owned_renderer)){
        return 0;
    }
    w->window=state->owned_window;
    w->renderer=state->owned_renderer;
    layout_window_t *previous=sdlgui_current;
    sdlgui_current=w;
    if(!sdlgui_init_layout()){
        sdlgui_window_clear();
        sdlgui_current=previous;
        return 0;
    }
    if(custom){
        sdlgui_titlebar_enable(w,1);
    }
    state->ui_scale_locked=1;
    sdlgui_current=previous;
    w->next=main_window.next;
    main_window.next=w;
    return 1;
}

int sdlgui_window_create_in(layout_window_t *storage,const char *title,int width,int height,SDL_WindowFlags flags){
    if(storage==NULL){
        return SDL_SetError(_("Window storage is required"));
    }
    sdlgui_window_state_t *state=calloc(1,sizeof(*state));
    if(state==NULL){
        SDL_OutOfMemory();
        return 0;
    }
    if(!sdlgui_window_init(storage,state,title,width,height,flags)){
        storage->state=NULL;
        free(state);
        return 0;
    }
    return 1;
}

layout_window_t *sdlgui_window_create(const char *title,int width,int height,SDL_WindowFlags flags){
    if(!gui_ready||main_window.state->embedded){
        SDL_SetError(_("Initialize a standalone SDLGUI window first"));
        return NULL;
    }
    layout_window_t *w=malloc(sizeof(*w));
    if(!w){
        SDL_OutOfMemory();
        return NULL;
    }
    sdlgui_window_state_t *state=calloc(1,sizeof(*state));
    if(state==NULL){
        SDL_OutOfMemory();
        free(w);
        return NULL;
    }
    if(!sdlgui_window_init(w,state,title,width,height,flags)){
        free(state);
        free(w);
        return NULL;
    }
    w->owned_storage=1;
    return w;
}

void sdlgui_window_close(layout_window_t *w){
    if(w&&w!=&main_window){
        w->state->closing=1;
    }
}

static void sdlgui_collect_windows(int all){
    layout_window_t *previous=sdlgui_current;
    layout_window_t **link=&main_window.next;
    while(*link){
        layout_window_t *w=*link;
        if(!all&&!w->state->closing){
            link=&w->next;
            continue;
        }
        *link=w->next;
        if(previous==w){
            previous=&main_window;
        }
        sdlgui_current=w;
        sdlgui_window_clear();
        sdlgui_current=previous;
        sdlgui_window_state_t *state=w->state;
        w->state=NULL;
        free(state);
        if(w->owned_storage){
            free(w);
        }
    }
}

void sdlgui_quit(void){
    sdlgui_current=&main_window;
    if(live_resize){
        sdlgui_disable_live_resize();
    }
#ifdef SDL_PLATFORM_ANDROID
    if(sdlgui_current->state->owned_window!=NULL){
        SDL_RemoveEventWatch(sdlgui_android_pointer_watch,NULL);
    }
#endif
    gui_ready=0;
    sdlgui_collect_windows(1);
    sdlgui_window_clear();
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
    sdlgui_app_quit();
    if(standalone){
        SDL_Quit();
        standalone=0;
    }
    sdlgui_window_reset(&main_window,&main_window_state);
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

    if(sdlgui_current->renderer!=NULL&&length>0){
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
    sdlgui_current->window=w;
    sdlgui_current->l.window_id=w?SDL_GetWindowID(w):0;
}
SDL_Window *sdlgui_get_window(void){
    return sdlgui_current->window;
}
void sdlgui_set_renderer(SDL_Renderer *r){
    sdlgui_current->renderer=r;
}
SDL_Renderer *sdlgui_get_renderer(void){
    return sdlgui_current->renderer;
}

void sdlgui_set_min_window_size(int width,int height){
#ifdef SDL_PLATFORM_ANDROID
    /* Android 的窗口随时由系统全屏管理，没有可拖拽的最小尺寸 */
    (void)width;
    (void)height;
#else
    if(sdlgui_current->window==NULL){
        return;
    }
    SDL_SetWindowMinimumSize(sdlgui_current->window,width>0?width:0,height>0?height:0);
#endif
}



#ifdef SDL_PLATFORM_ANDROID
/* Android 的鼠标/触摸事件坐标是物理像素，布局和控件使用逻辑 dp。
 * 在事件入队前统一换算，控件拿到的坐标和桌面平台一致。 */
static bool SDLCALL sdlgui_android_pointer_watch(void *userdata,SDL_Event *event){
    (void)userdata;
    float scale=sdlgui_current->state->ui_scale>0.0f?sdlgui_current->state->ui_scale:1.0f;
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

void sdlgui_set_drop_callback(void (*callback)(const SDL_Event *,void *),void *data){
    if(sdlgui_current&&sdlgui_current->state){
        sdlgui_current->state->drop_callback=callback;
        sdlgui_current->state->drop_data=data;
    }
}

static int sdlgui_dispatch_event(const SDL_Event *event){
    if(sdlgui_titlebar_event(sdlgui_current,event)){
        return 1;
    }
    if(event->type>=SDL_EVENT_DROP_FILE&&event->type<=SDL_EVENT_DROP_POSITION){
        sdlgui_window_state_t *state=sdlgui_current->state;
        if(state->drop_callback){
            SDL_Event drop=*event;
            if((state->embedded||state->no_decoration)&&event->type!=SDL_EVENT_DROP_BEGIN){
                SDL_RenderCoordinatesFromWindow(sdlgui_current->renderer,event->drop.x,event->drop.y,
                    &drop.drop.x,&drop.drop.y);
            }
            state->drop_callback(&drop,state->drop_data);
        }
        return 1;
    }
    /* 宿主仍需原始事件，坐标换算只作用于本地副本。 */
    SDL_Event local;
    if(sdlgui_current->state->embedded||sdlgui_current->state->no_decoration){
        if(event->type==SDL_EVENT_MOUSE_MOTION||event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||
            event->type==SDL_EVENT_MOUSE_BUTTON_UP||event->type==SDL_EVENT_MOUSE_WHEEL){
            local=*event;
            if(SDL_ConvertEventToRenderCoordinates(sdlgui_current->renderer,&local)){
                event=&local;
            }
        }
    }

#ifdef SDL_PLATFORM_ANDROID
    /* 单指上下拖动滚动手指下的 list/tab；点击仍由合成的鼠标事件处理。
     * 手指坐标是窗口归一化坐标，乘逻辑窗口尺寸换算成 dp。 */
    {

        if(event->type==SDL_EVENT_FINGER_DOWN&&!sdlgui_current->state->touch_active){
            int logical_w=0,logical_h=0;
            sdlgui_get_logical_size(&logical_w,&logical_h);
            sdlgui_current->state->touch_active=1;
            sdlgui_current->state->touch_moved=0;
            sdlgui_current->state->touch_start_x=event->tfinger.x;
            sdlgui_current->state->touch_start_y=event->tfinger.y;
            sdlgui_current->state->touch_last_y=event->tfinger.y;
            /* 滚动目标在手指按下时确定，滑动过程中不随布局移动重新命中。 */
            float touch_x=sdlgui_current->state->touch_start_x*(float)logical_w;
            float touch_y=sdlgui_current->state->touch_start_y*(float)logical_h;
            if(selection_handle_at(touch_x,touch_y)){
                sdlgui_current->state->selection_handle_drag=1;
            }else{
                layout_scroll_begin(touch_x,touch_y);
            }
        }else if(event->type==SDL_EVENT_FINGER_MOTION&&sdlgui_current->state->touch_active){
            int logical_w=0,logical_h=0;
            sdlgui_get_logical_size(&logical_w,&logical_h);
            if(sdlgui_current->state->selection_handle_drag||sdlgui_current->state->mouse_owner){
                sdlgui_current->state->touch_moved=0;
            }else if(!sdlgui_current->state->touch_moved&&SDL_fabsf((event->tfinger.y-sdlgui_current->state->touch_start_y)*(float)logical_h)>10.0f){
                sdlgui_current->state->touch_moved=1;
            }
            if(sdlgui_current->state->touch_moved){
                float delta=-(event->tfinger.y-sdlgui_current->state->touch_last_y)*(float)logical_h;
                layout_scroll_drag(delta);
            }
            sdlgui_current->state->touch_last_y=event->tfinger.y;
        }else if(event->type==SDL_EVENT_FINGER_UP||event->type==SDL_EVENT_FINGER_CANCELED){
            if(event->type==SDL_EVENT_FINGER_CANCELED){
                sdlgui_set_mouse_pos(-1,-1);
                sdlgui_set_mouse_button(0,0,0,0,0);
                layout_root_mouse();
            }
            layout_scroll_end();
            sdlgui_current->state->touch_active=0;
            sdlgui_current->state->touch_moved=0;
            sdlgui_current->state->selection_handle_drag=0;
        }
    }
    /* 触屏没有悬停帧，短按的两个事件也可能在同一帧到达。 */
    if((event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||event->type==SDL_EVENT_MOUSE_BUTTON_UP)&&
        event->button.which==SDL_TOUCH_MOUSEID&&event->button.button==SDL_BUTTON_LEFT&&
        sdlgui_get_window()&&event->button.windowID==SDL_GetWindowID(sdlgui_get_window())){
        float x=event->button.x,y=event->button.y;
        if(event->type==SDL_EVENT_MOUSE_BUTTON_DOWN){
            sdlgui_set_mouse_pos(x,y);
            layout_root_mouse();
            sdlgui_set_mouse_button(1,0,0,0,0);
            layout_root_mouse();
        }else{
            sdlgui_set_mouse_pos(x,y);
            sdlgui_set_mouse_button(0,0,0,0,0);
            layout_root_mouse();
        }
        return 1;
    }
#endif

    /* 焦点输入框优先处理文本和编辑键 */
    if(layout_input_event(event)||selection_key_event(event)){
        return 1;
    }

    SDL_Window *w=sdlgui_get_window();

    switch(event->type){
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if(sdlgui_current->state->embedded){
            return 1;
        }
        if(sdlgui_current==&main_window){
            return 0;
        }
        sdlgui_window_close(sdlgui_current);
        return 1;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        layout_mouse_release();
        sdlgui_current->state->mouse_last_left=0;
        memset(sdlgui_current->state->mouse_buttons,0,sizeof(sdlgui_current->state->mouse_buttons));
        layout_scroll_end();
        sdlgui_current->state->selection_handle_drag=0;
        sdlgui_current->state->back_pressed=0;
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        sdlgui_set_mouse_pos(-1,-1);
        sdlgui_current->state->pointer_activity++;
        break;
    case SDL_EVENT_QUIT:
        return 0;
    case SDL_EVENT_KEY_DOWN:
        /* Android 返回键：先关闭最后打开的页面，没有页面时按两次才退出。 */
        if(event->key.key==SDLK_AC_BACK){
            if(layout_subwindow_back()){
                return 1;
            }
            uint64_t now=SDL_GetTicks();
            if(sdlgui_current->state->back_pressed&&
                now-sdlgui_current->state->back_press_time<=SDLGUI_BACK_EXIT_INTERVAL){
                sdlgui_current->state->back_pressed=0;
                return 0;
            }
            sdlgui_current->state->back_pressed=1;
            sdlgui_current->state->back_press_time=now;
            return 1;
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
            sdlgui_current->state->pointer_activity++;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if(w!=NULL&&event->button.windowID==SDL_GetWindowID(w)){
            sdlgui_set_mouse_pos(event->button.x,event->button.y);
            sdlgui_current->state->pointer_activity++;
            uint8_t button=event->button.button;
            if(button>=SDL_BUTTON_LEFT&&button<=SDL_BUTTON_X2){
                int down=event->type==SDL_EVENT_MOUSE_BUTTON_DOWN;
                int changed=sdlgui_current->state->mouse_buttons[button-1]!=down;
                sdlgui_current->state->mouse_buttons[button-1]=down;
                /* 在下一次移动覆盖按键坐标前派发，保留拖选起点和松开位置。 */
                if(button==SDL_BUTTON_LEFT&&changed){
                    layout_root_mouse();
                }
            }
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if(w!=NULL&&event->wheel.windowID==SDL_GetWindowID(w)){
            sdlgui_set_mouse_pos(event->wheel.mouse_x,event->wheel.mouse_y);
            sdlgui_set_mouse_wheel(event->wheel.x,event->wheel.y);
            sdlgui_current->state->pointer_activity++;
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        sdlgui_current->state->pointer_activity++;
        break;
    default:
        break;
    }

    return 1;
}

/* 已销毁窗口仍可能有排队事件。保留原始 ID，避免误投递给当前窗口。 */
static SDL_WindowID sdlgui_event_window_id(const SDL_Event *event){
    if(event->type>=SDL_EVENT_WINDOW_FIRST&&event->type<=SDL_EVENT_WINDOW_LAST){
        return event->window.windowID;
    }
    switch(event->type){
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_COMPLETE:
        return event->drop.windowID;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return event->key.windowID;
    case SDL_EVENT_TEXT_INPUT:
        return event->text.windowID;
    case SDL_EVENT_TEXT_EDITING:
        return event->edit.windowID;
    case SDL_EVENT_MOUSE_MOTION:
        return event->motion.windowID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event->button.windowID;
    case SDL_EVENT_MOUSE_WHEEL:
        return event->wheel.windowID;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED:
        return event->tfinger.windowID;
    default:
        return 0;
    }
}

int sdlgui_handle_event(const SDL_Event *event){
    if(!event){
        return 1;
    }
    layout_window_t *previous=sdlgui_current;
    SDL_WindowID id=sdlgui_event_window_id(event);
    if(id){
        layout_window_t *w=sdlgui_window_find(id);
        if(!w||w->state->closing){
            return 1;
        }
        sdlgui_current=w;
    }
    dispatch_depth++;
    int result=sdlgui_dispatch_event(event);
    dispatch_depth--;
    sdlgui_current=previous;
    return result;
}

void sdlgui_render_overlay(void){
    if(sdlgui_current->renderer==NULL||!gui_ready||dispatch_depth){
        return;
    }
    float r,g,b,a;
    SDL_BlendMode blend;
    if(!SDL_GetRenderDrawColorFloat(sdlgui_current->renderer,&r,&g,&b,&a)||!SDL_GetRenderDrawBlendMode(sdlgui_current->renderer,&blend)){
        return;
    }
    dispatch_depth++;
    SDL_SetRenderDrawBlendMode(sdlgui_current->renderer,SDL_BLENDMODE_BLEND);
    layout_root_update();
    layout_root_draw();
    SDL_SetRenderDrawColorFloat(sdlgui_current->renderer,r,g,b,a);
    SDL_SetRenderDrawBlendMode(sdlgui_current->renderer,blend);
    dispatch_depth--;
}

static void sdlgui_render_current(void){
    if(sdlgui_current->renderer==NULL||sdlgui_current->state->rendering){
        return;
    }
    sdlgui_current->state->rendering=1;

    /* 先同步窗口尺寸和逻辑呈现，再清屏/绘制。缩放窗口时如果先清屏、
     * 后更新逻辑尺寸，这一帧会按旧尺寸绘制，下一帧才恢复，看起来像
     * 旧画面留下的虚影。 */
    layout_root_update();

    uint32_t background=theme_get_color("color.0");
    SDL_SetRenderDrawColor(sdlgui_current->renderer,
        (background>>24)&0xFF,(background>>16)&0xFF,
        (background>>8)&0xFF,background&0xFF);
    SDL_RenderClear(sdlgui_current->renderer);

    layout_root_draw();

    SDL_RenderPresent(sdlgui_current->renderer);
    sdlgui_current->state->rendering=0;
}

void sdlgui_render_frame(void){
    if(dispatch_depth){
        return;
    }
    dispatch_depth++;
    layout_window_t *previous=sdlgui_current;
    for(layout_window_t *w=&main_window;w;w=w->next){
        if(!w->state->closing&&!w->state->embedded){
            sdlgui_current=w;
            sdlgui_render_current();
        }
    }
    sdlgui_current=previous;
    sdlgui_collect_windows(0);
    dispatch_depth--;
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

    if(!SDL_IsMainThread()||dispatch_depth){
        return true;
    }
    layout_window_t *w=sdlgui_window_find(event->window.windowID);
    if(w&&!w->state->closing&&!w->state->embedded){
        layout_window_t *previous=sdlgui_current;
        dispatch_depth++;
        sdlgui_current=w;
        sdlgui_render_current();
        sdlgui_current=previous;
        dispatch_depth--;
    }
    return true;
}

void sdlgui_enable_live_resize(void){
    if(!live_resize&&!sdlgui_current->state->embedded){
        live_resize=SDL_AddEventWatch(sdlgui_live_resize_watch,NULL);
    }
}

void sdlgui_disable_live_resize(void){
    if(live_resize){
        SDL_RemoveEventWatch(sdlgui_live_resize_watch,NULL);
        live_resize=0;
    }
}

SDL_FRect sdlgui_fit_rect(SDL_FRect bounds,int width,int height){
    if(width<=0||height<=0||bounds.w<=0||bounds.h<=0){
        return (SDL_FRect){0};
    }
    float scale=SDL_min(bounds.w/width,bounds.h/height);
    float w=width*scale,h=height*scale;
    return (SDL_FRect){.x=bounds.x+(bounds.w-w)/2,.y=bounds.y+(bounds.h-h)/2,.w=w,.h=h};
}

int sdlgui_rect_pixel(SDL_FRect rect,int width,int height,float x,float y,int *px,int *py){
    if(!px||!py||width<=0||height<=0||!(x>=rect.x&&x<rect.x+rect.w&&y>=rect.y&&y<rect.y+rect.h)){
        return 0;
    }
    *px=SDL_min((int)((x-rect.x)/rect.w*width),width-1);
    *py=SDL_min((int)((y-rect.y)/rect.h*height),height-1);
    return 1;
}

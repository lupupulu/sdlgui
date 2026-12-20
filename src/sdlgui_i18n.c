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
#include <ctype.h>
#include <locale.h>
#include <stdint.h>
#include <string.h>
#include "sdlgui.h"
#include "sdlgui_i18n.h"

#ifdef SDLGUI_HAVE_GETTEXT

/* 域名在 gettext 当前的 textdomain 中仍会被引用，退出前需要保留副本。 */
static char *i18n_domain=NULL;

typedef struct {
    char *data;
    size_t size;
    size_t capacity;
}i18n_buffer_t;

static int i18n_buffer_append(i18n_buffer_t *buf,const char *text,size_t size){
    if(size==0){
        return 1;
    }
    if(buf->size+size+1>buf->capacity){
        size_t capacity=buf->capacity>0?buf->capacity:64;
        while(capacity<buf->size+size+1){
            if(capacity>SIZE_MAX/2){
                return 0;
            }
            capacity*=2;
        }
        char *grown=SDL_realloc(buf->data,capacity);
        if(grown==NULL){
            return 0;
        }
        buf->data=grown;
        buf->capacity=capacity;
    }
    memcpy(buf->data+buf->size,text,size);
    buf->size+=size;
    buf->data[buf->size]='\0';
    return 1;
}

static int i18n_buffer_append_string(i18n_buffer_t *buf,const char *text){
    return i18n_buffer_append(buf,text,strlen(text));
}

/* 变量名过长时按未定义处理，避免为环境变量名额外分配内存。 */
static const char *i18n_env_value(const char *name,size_t size){
    if(size==0||size>=64){
        return NULL;
    }
    char key[64];
    memcpy(key,name,size);
    key[size]='\0';
    const char *value=SDL_getenv(key);
    return value!=NULL&&value[0]!='\0'?value:NULL;
}

/* 展开路径项开头的 ~ 以及 $VAR / ${VAR}；未定义的变量保持原样。 */
static char *i18n_expand_entry(const char *entry){
    i18n_buffer_t buf={0};
    const char *p=entry;
    if(p[0]=='~'&&(p[1]=='\0'||p[1]=='/'||p[1]=='\\')){
        const char *home=SDL_getenv("HOME");
#ifdef _WIN32
        if(home==NULL||home[0]=='\0'){
            home=SDL_getenv("USERPROFILE");
        }
#endif
        if(home!=NULL&&home[0]!='\0'){
            if(!i18n_buffer_append_string(&buf,home)){
                goto fail;
            }
            p++;
        }
    }

    while(p[0]!='\0'){
        if(p[0]=='$'){
            const char *name=NULL;
            size_t name_size=0;
            const char *after=NULL;
            if(p[1]=='{'){
                const char *close=strchr(p+2,'}');
                if(close!=NULL){
                    name=p+2;
                    name_size=(size_t)(close-name);
                    after=close+1;
                }
            }else if(isalpha((unsigned char)p[1])||p[1]=='_'){
                const char *end=p+1;
                while(isalnum((unsigned char)end[0])||end[0]=='_'){
                    end++;
                }
                name=p+1;
                name_size=(size_t)(end-name);
                after=end;
            }
            if(name!=NULL&&name_size>0){
                const char *value=i18n_env_value(name,name_size);
                if(value!=NULL){
                    if(!i18n_buffer_append_string(&buf,value)){
                        goto fail;
                    }
                }else if(!i18n_buffer_append(&buf,p,(size_t)(after-p))){
                    goto fail;
                }
                p=after;
                continue;
            }
        }
        if(!i18n_buffer_append(&buf,p,1)){
            goto fail;
        }
        p++;
    }
    if(buf.data==NULL){
        return SDL_strdup("");
    }
    return buf.data;

fail:
    SDL_free(buf.data);
    return NULL;
}

static int i18n_path_is_absolute(const char *path){
    if(path[0]=='/'||path[0]=='\\'){
        return 1;
    }
#ifdef _WIN32
    if(isalpha((unsigned char)path[0])&&path[1]==':'){
        return 1;
    }
#endif
    return 0;
}

/* 相对路径以可执行文件目录为基准，与主题里的相对图标类似。 */
static char *i18n_resolve_entry(const char *entry,const char *base){
    char *expanded=i18n_expand_entry(entry);
    if(expanded==NULL||i18n_path_is_absolute(expanded)||base==NULL||base[0]=='\0'){
        return expanded;
    }
    size_t base_size=strlen(base);
    size_t entry_size=strlen(expanded);
    int slash=base[base_size-1]!='/'&&base[base_size-1]!='\\';
    char *path=SDL_malloc(base_size+(size_t)slash+entry_size+1);
    if(path==NULL){
        SDL_free(expanded);
        return NULL;
    }
    memcpy(path,base,base_size);
    size_t pos=base_size;
    if(slash){
        path[pos++]='/';
    }
    memcpy(path+pos,expanded,entry_size+1);
    SDL_free(expanded);
    return path;
}

/* SDLGUI_GETTEXT_PATH 始终使用 ':'；Windows 盘符后的冒号保留。 */
static const char *i18n_next_entry(const char *path,size_t *length){
    const char *p=path;
    while(p[0]!='\0'){
        if(p[0]==':'){
#ifdef _WIN32
            if(p==path+1&&isalpha((unsigned char)path[0])&&(p[1]=='/'||p[1]=='\\')){
                p++;
                continue;
            }
#endif
            *length=(size_t)(p-path);
            return p+1;
        }
        p++;
    }
    *length=(size_t)(p-path);
    return NULL;
}

static char *i18n_entry_copy(const char *entry,size_t size){
    char *copy=SDL_malloc(size+1);
    if(copy!=NULL){
        memcpy(copy,entry,size);
        copy[size]='\0';
    }
    return copy;
}

static int i18n_try_dir(const char *domain,const char *dir){
    SDL_PathInfo info;
    if(dir==NULL||dir[0]=='\0'||!SDL_GetPathInfo(dir,&info)||info.type!=SDL_PATHTYPE_DIRECTORY){
        return 0;
    }
    if(bindtextdomain(domain,dir)==NULL){
        return 0;
    }
    /* 空 msgid 返回翻译文件头，让 gettext 自行处理语言列表和地区回退。 */
    return dgettext(domain,"")[0]!='\0';
}

#endif

void sdlgui_i18n_init(const char *domain){
    if(setlocale(LC_ALL,"")==NULL){
        setlocale(LC_ALL,"C");
    }
#ifdef SDLGUI_HAVE_GETTEXT
    if(domain==NULL||domain[0]=='\0'){
        domain=SDLGUI_TEXT_DOMAIN;
    }
    char *copy=SDL_strdup(domain);
    if(copy==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("sdlgui_i18n_init: failed to copy text domain"));
        return;
    }
    SDL_free(i18n_domain);
    i18n_domain=copy;
    bind_textdomain_codeset(i18n_domain,"UTF-8");
    textdomain(i18n_domain);

    const char *base=SDL_GetBasePath();
    char *fallback=NULL;
    int found=0;
    const char *cursor=SDLGUI_GETTEXT_PATH;
    while(cursor!=NULL){
        size_t length=0;
        const char *next=i18n_next_entry(cursor,&length);
        if(length>0){
            char *entry=i18n_entry_copy(cursor,length);
            char *dir=entry!=NULL?i18n_resolve_entry(entry,base):NULL;
            SDL_free(entry);
            if(dir!=NULL){
                if(fallback==NULL){
                    fallback=SDL_strdup(dir);
                }
                if(i18n_try_dir(i18n_domain,dir)){
                    found=1;
                    SDL_free(dir);
                    break;
                }
                SDL_free(dir);
            }
        }
        cursor=next;
    }
    if(!found&&fallback!=NULL){
        /* 没有任何翻译时与旧行为一致，绑定到列表首项。 */
        bindtextdomain(i18n_domain,fallback);
    }
    SDL_free(fallback);
#else
    (void)domain;
#endif
}

void sdlgui_i18n_quit(void){
#ifdef SDLGUI_HAVE_GETTEXT
    if(i18n_domain!=NULL){
        textdomain(SDLGUI_TEXT_DOMAIN);
        SDL_free(i18n_domain);
        i18n_domain=NULL;
    }
#endif
}

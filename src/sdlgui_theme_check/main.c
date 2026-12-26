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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdlgui.h"
#include "sdlgui_i18n.h"
#include "theme.h"
#include "theme_data.h"
#include "fontlookup.h"
#include "CDS/confc.h"

#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif

/* 字体解析复用主题的字体名称、样式和平台后端规则。 */
static int theme_check_font(const char *name,size_t index){
    printf(_("font[%zu]: %s\n"),index,name!=NULL?name:_("(missing)"));
    if(name==NULL||name[0]=='\0'){
        printf("  %s\n",_("path: (not found)"));
        printf("  %s\n",_("usable: no"));
        return 0;
    }

    int face=0;
    char *file=theme_find_font(name,&face,NULL);
    if(file==NULL){
        printf("  %s\n",_("path: (not found)"));
        printf("  %s\n",_("usable: no"));
        return 0;
    }

    printf(_("  path: %s\n"),file);
    if(face!=0){
        printf(_("  face: %d\n"),face);
    }
    printf("  %s\n",_("usable: yes"));
    free(file);
    return 1;
}

/* 当前主题生效的四个字体级别；数组不足或缺失时沿用规则由 theme_get_font() 处理。 */
static int theme_check_effective_fonts(void){
    int ok=1;
    const char *seen[4]={0};
    size_t seen_size=0;
    for(int i=TEXT_TITLE;i<=TEXT_DESCRIPTION;i++){
        const char *name=theme_get_font((theme_text_t)i);
        int duplicate=0;
        for(size_t j=0;j<seen_size;j++){
            if(seen[j]!=NULL&&name!=NULL&&strcmp(seen[j],name)==0){
                duplicate=1;
                break;
            }
        }
        if(duplicate){
            continue;
        }
        seen[seen_size]=name;
        if(!theme_check_font(name,seen_size)){
            ok=0;
        }
        seen_size++;
    }
    return ok;
}

/* 主题加载失败时仍检查配置里显式声明的字体，便于定位配置问题。 */
static int theme_check_config_fonts(confc_t *doc){
    confc_type_t *node=confc_find(doc->root,"fonts");
    if(node==NULL){
        printf("  %s\n",_("fonts: (not specified)"));
        return 1;
    }
    if(*node!=CONFC_ARRAY||((confc_array_t *)node)->size==0){
        printf("  %s\n",_("fonts: (must be a non-empty array)"));
        return 0;
    }

    confc_array_t *fonts=(confc_array_t *)node;
    int ok=1;
    for(size_t i=0;i<fonts->size;i++){
        if(!theme_check_font(confc_take_string(fonts->items[i]),i)){
            ok=0;
        }
    }
    return ok;
}

static void theme_check_metadata(confc_t *doc){
    if(doc->root==NULL){
        printf("%s\n",_("theme metadata: (configuration could not be parsed)"));
        return;
    }

    const char *name=confc_take_string(confc_find(doc->root,"name"));
    if(name!=NULL&&name[0]!='\0'){
        printf(_("theme name: %s\n"),name);
    }
    const char *version=confc_take_string(confc_find(doc->root,"version"));
    if(version!=NULL&&version[0]!='\0'){
        printf(_("theme version: %s\n"),version);
        if(strcmp(version,theme_versions[0])!=0){
            fprintf(stderr,
                    _("warning: theme version %s differs from the latest supported version %s\n"),
                    version,theme_versions[0]);
        }
    }else{
        printf("%s\n",_("theme version: (missing)"));
        fprintf(stderr,
                _("warning: theme version is missing; the latest supported version is %s\n"),
                theme_versions[0]);
    }
}

static void theme_check_usage(const char *program){
    fprintf(stderr,_("usage: %s [--theme [NAME]] [--path DIRS]\n"),program);
    fprintf(stderr,"  %s\n",_("--theme [NAME]  theme name, same as the showcase; omit NAME for the built-in theme"));
    fprintf(stderr,"  %s\n",_("--path DIRS     search path, same as setting SDLGUI_THEME_PATH"));
}

int main(int argc,char *argv[]){
    const char *theme=NULL;
    const char *path=NULL;
    for(int i=1;i<argc;i++){
        if(SDL_strcmp(argv[i],"--theme")==0){
            theme="";
            if(i+1<argc&&SDL_strncmp(argv[i+1],"--",2)!=0){
                /* 命令行不能传入 NUL，也接受字面量反斜杠和 0。 */
                theme=argv[++i];
                if(SDL_strcmp(theme,"\\0")==0){
                    theme="";
                }
            }
        }else if(SDL_strcmp(argv[i],"--path")==0){
            if(i+1>=argc){
                theme_check_usage(argv[0]);
                return 2;
            }
            path=argv[++i];
        }else if(SDL_strcmp(argv[i],"--help")==0||SDL_strcmp(argv[i],"-h")==0){
            theme_check_usage(argv[0]);
            return 0;
        }else{
            fprintf(stderr,_("unknown argument: %s\n"),argv[i]);
            theme_check_usage(argv[0]);
            return 2;
        }
    }

    if(path!=NULL&&SDL_setenv_unsafe("SDLGUI_THEME_PATH",path,1)!=0){
        fprintf(stderr,_("failed to set SDLGUI_THEME_PATH: %s\n"),SDL_GetError());
        return 1;
    }
    if(!SDL_Init(0)){
        fprintf(stderr,_("failed to initialize SDL: %s\n"),SDL_GetError());
        return 1;
    }
    SDL_SetLogPriorities(SDL_LOG_PRIORITY_WARN);
    if(!TTF_Init()){
        fprintf(stderr,_("failed to initialize SDL_ttf: %s\n"),SDL_GetError());
        SDL_Quit();
        return 1;
    }
#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
    if(!FcInit()){
        fprintf(stderr,"%s\n",_("failed to initialize fontconfig"));
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
#endif

    int status=0;
    int requested_builtin=theme!=NULL&&theme[0]=='\0';
    if(requested_builtin){
        printf("%s\n",_("theme: (built-in)"));
        printf("%s\n",_("theme usable: yes"));
        if(!theme_check_effective_fonts()){
            status=1;
        }
    }else{
        sdlgui_theme_init(theme);
        const char *loaded=theme_get_config_path();
        int usable=loaded!=NULL;
        char *candidate=NULL;
        const char *config=loaded;
        if(config==NULL){
            candidate=sdlgui_theme_find_config(theme);
            config=candidate;
        }

        if(config==NULL){
            printf("%s\n",_("theme: (not found; falling back to the built-in theme)"));
            printf("%s\n",_("theme usable: no"));
            status=1;
        }else{
            printf(_("theme: %s\n"),config);
            confc_t doc=confc_load(config);
            theme_check_metadata(&doc);
            printf(_("theme usable: %s\n"),usable?_("yes"):_("no"));
            if(!usable){
                printf("%s\n",_("theme: (falling back to the built-in theme)"));
            }

            int fonts_ok=1;
            if(usable){
                fonts_ok=theme_check_effective_fonts();
            }else if(doc.root!=NULL){
                fonts_ok=theme_check_config_fonts(&doc);
            }else{
                printf("%s\n",_("fonts: (theme configuration could not be parsed)"));
                fonts_ok=0;
            }
            if(!usable||!fonts_ok){
                status=1;
            }
            confc_unload(&doc);
        }
        free(candidate);
    }

    theme_quit();
    TTF_Quit();
#ifdef SDLGUI_FONT_BACKEND_FONTCONFIG
    FcFini();
#endif
    SDL_Quit();
    return status;
}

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

/* Android 平台辅助：APK 里的 assets 只能通过 SDL_IOFromFile 读取，
 * 而 CDS（confc）等库仍用 fopen。启动时按构建期生成的文件清单把 assets
 * 解压到应用内部存储，之后就可以用普通文件路径访问主题、图标和字体。 */

#include <SDL3/SDL.h>
#include "sdlgui.h"

#if defined(SDL_PLATFORM_ANDROID)

#include <stdlib.h>
#include <string.h>

static int android_copy_file(const char *asset_path,const char *dest_root){
    char *dest_path=NULL;
    if(SDL_asprintf(&dest_path,"%s/%s",dest_root,asset_path)<0){
        return 0;
    }

    /* SDL_CreateDirectory 会一并创建缺失的上级目录 */
    char *slash=strrchr(dest_path,'/');
    if(slash!=NULL){
        *slash='\0';
        int ok=SDL_CreateDirectory(dest_path);
        *slash='/';
        if(!ok){
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "android assets: mkdir for %s failed: %s",dest_path,SDL_GetError());
            SDL_free(dest_path);
            return 0;
        }
    }

    size_t size=0;
    void *data=SDL_LoadFile(asset_path,&size);
    if(data==NULL){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "android assets: failed to read %s: %s",asset_path,SDL_GetError());
        SDL_free(dest_path);
        return 0;
    }
    int ok=SDL_SaveFile(dest_path,data,size);
    if(!ok){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "android assets: failed to write %s: %s",dest_path,SDL_GetError());
    }
    SDL_free(data);
    SDL_free(dest_path);
    return ok;
}

char *sdlgui_prepare_assets(const char *asset_root,const char *const *files){
    if(asset_root==NULL||asset_root[0]=='\0'||files==NULL){
        return NULL;
    }

    char *pref=SDL_GetPrefPath("lupupulu","sdlgui");
    if(pref==NULL){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "android assets: SDL_GetPrefPath failed: %s",SDL_GetError());
        return NULL;
    }
    char *dest=NULL;
    if(SDL_asprintf(&dest,"%sandroid-assets/%s",pref,asset_root)<0){
        SDL_free(pref);
        return NULL;
    }
    SDL_free(pref);

    size_t copied=0;
    for(size_t i=0;files[i]!=NULL;i++){
        if(android_copy_file(files[i],dest)){
            copied++;
        }
    }
    if(copied==0){
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "android assets: no files extracted from %s",asset_root);
        SDL_free(dest);
        return NULL;
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "android assets: extracted %zu files to %s",copied,dest);
    return dest;
}

#else

char *sdlgui_prepare_assets(const char *asset_root,const char *const *files){
    (void)asset_root;
    (void)files;
    return NULL;
}

#endif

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
#include "sdlgui_app.h"
#include "theme.h"
#include "theme_data.h"
#include "fontlookup.h"
#include "theme_search.h"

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

typedef struct theme_asset_t{
    const char *name;
    const unsigned char *data;
    size_t size;
}theme_asset_t;

#include "default_theme.h"

static char *theme_path(const char *dir,const char *name){
    char *path=NULL;
    if(SDL_asprintf(&path,"%s/%s",dir,name)<0){
        return NULL;
    }
    return path;
}

/* 目录名和索引别名共用一个有序集合；保留的配置键不作为别名。 */
static int theme_list(theme_root_t *roots){
    confc_table_t *names=calloc(1,sizeof(*names));
    if(!names){
        return 0;
    }
    names->tp=CONFC_TABLE;
    confc_t doc={.root=&names->tp};
    int ok=1;
    for(theme_root_t *root=roots;root&&ok;root=root->next){
        confc_table_t *index=(confc_table_t *)root->index.root;
        if(index&&index->tp==CONFC_TABLE){
            for(size_t i=0;i<index->size&&ok;i++){
                confc_pair_t *pair=&index->pairs[i];
                const char *value=confc_take_string(pair->value);
                if(value&&*value&&strcmp(pair->key,"slice")&&strcmp(pair->key,"system_cover")&&
                    strcmp(pair->key,"low-priority")){
                    ok=confc_add_pair(names,pair->key,NULL)==0;
                }
            }
        }
        char *dir=confc_find_path(root->path,".");
        if(!dir){
            continue;
        }
        char **files=SDL_GlobDirectory(dir,"*/config.toml",0,NULL);
        for(int i=0;files&&files[i]&&ok;i++){
            char *end=strpbrk(files[i],"/\\");
            if(end&&files[i][0]!='.'){
                *end=0;
                ok=confc_add_pair(names,files[i],NULL)==0;
            }
        }
        SDL_free(files);
        free(dir);
    }
    for(size_t i=0;i<names->size&&ok;i++){
        const char *name=names->pairs[i].key;
        char *file=theme_resolve(roots,name,&(theme_query_t){.mode=THEME_EXACT});
        if(file){
            puts(name);
            free(file);
        }
    }
    confc_unload(&doc);
    return ok;
}

/* 先在同目录下写完资源，再整体替换。已有的 default 保留为备份。 */
static int theme_unpack(const char *dir,const char *stage){
    char *icons=theme_path(stage,"icon");
    int ok=icons&&SDL_CreateDirectory(icons);
    SDL_free(icons);
    for(size_t i=0;ok&&i<SDL_arraysize(assets);i++){
        char *path=theme_path(stage,assets[i].name);
        ok=path&&SDL_SaveFile(path,assets[i].data,assets[i].size);
        SDL_free(path);
    }
    if(!ok||!theme_try_config(stage,"config.toml",0)){
        return 0;
    }
    char *target=theme_path(dir,"default");
    char *backup=NULL;
    if(!target||SDL_asprintf(&backup,"%s.old",stage)<0){
        SDL_free(target);
        return 0;
    }
    int exists=SDL_GetPathInfo(target,NULL);
    ok=!exists||SDL_RenamePath(target,backup);
    if(ok&&!SDL_RenamePath(stage,target)){
        if(exists){
            SDL_RenamePath(backup,target);
        }
        ok=0;
    }
    if(ok&&exists){
        printf(_("Previous theme saved in %s\n"),backup);
    }
    SDL_free(target);
    SDL_free(backup);
    return ok;
}

static int theme_update_index(confc_t *doc,const char *name,int low){
    if(!doc->root||*doc->root!=CONFC_TABLE){
        return 0;
    }
    confc_table_t *table=(confc_table_t *)doc->root;
    confc_string_t *value=calloc(1,sizeof(*value));
    if(!value){
        return 0;
    }
    value->tp=CONFC_STRING;
    value->size=strlen(name);
    value->str=malloc(value->size+1);
    if(!value->str){
        free(value);
        return 0;
    }
    memcpy(value->str,name,value->size+1);
    if(confc_add_pair(table,"default",&value->tp)){
        return 0;
    }
    confc_boolean_t *priority=calloc(1,sizeof(*priority));
    if(!priority){
        return 0;
    }
    priority->tp=CONFC_BOOLEAN;
    priority->v=low;
    return confc_add_pair(table,"low-priority",&priority->tp)==0;
}

static int theme_write_user(const char *name,int repair){
    const char *home=getenv("HOME");
#ifdef _WIN32
    if(!home||!*home){
        home=getenv("USERPROFILE");
    }
#endif
    if(!home||!*home){
        fprintf(stderr,"%s\n",_("Cannot determine the home directory"));
        return 0;
    }
    SDL_Time now;
    if(!SDL_GetCurrentTime(&now)){
        return 0;
    }
    char *dir=theme_path(home,".config/sdlgui");
    char *index=NULL,*temp=NULL,*stage=NULL,*backup=NULL;
    confc_t doc={0};
    int ok=0;
    if(!dir||!SDL_CreateDirectory(dir)||!(index=theme_path(dir,"theme.toml"))||
        SDL_asprintf(&temp,"%s.%" SDL_PRIs64 ".tmp",index,now)<0||
        SDL_asprintf(&stage,"%s/.default-%" SDL_PRIs64,dir,now)<0){
        goto done;
    }
    int exists=SDL_GetPathInfo(index,NULL);
    doc=exists?confc_load(index):toml_load_from_memory("default = \"default\"\n");
    if(exists&&repair){
        /* 解析器可能只返回部分键，修复前始终保留原始索引。 */
        if(SDL_asprintf(&backup,"%s.toml.bak",stage)<0||!SDL_CopyFile(index,backup)){
            goto done;
        }
        printf(_("Previous index saved in %s\n"),backup);
        if(!doc.root){
            doc=toml_load_from_memory("default = \"default\"\n");
        }
    }
    if(!theme_update_index(&doc,name,repair)){
        fprintf(stderr,_("Cannot update %s\n"),index);
        goto done;
    }
    FILE *fp=fopen(temp,"wb");
    if(!fp){
        goto done;
    }
    confc_write_toml(fp,&doc);
    int failed=ferror(fp);
    if(fclose(fp)||failed||(repair&&!theme_unpack(dir,stage))){
        goto done;
    }
    ok=SDL_RenamePath(temp,index);
    if(ok){
        printf(_("Updated %s\n"),index);
    }
done:
    if(!ok){
        fprintf(stderr,_("Failed to save theme: %s\n"),SDL_GetError());
        if(temp){
            SDL_RemovePath(temp);
        }
    }
    confc_unload(&doc);
    SDL_free(backup);
    SDL_free(stage);
    SDL_free(temp);
    SDL_free(index);
    SDL_free(dir);
    return ok;
}

static int theme_manage(const char *name,int list,int repair){
    theme_root_t *roots=theme_roots_open();
    if(!roots){
        return 0;
    }
    int ok=0;
    if(list){
        ok=theme_list(roots);
    }else{
        theme_query_t query={.mode=repair?THEME_EXACT:THEME_SELECT};
        char *file=theme_resolve(roots,name,&query);
        if(repair){
            if(file){
                confc_t doc=confc_load(file);
                const char *version=confc_take_string(confc_find(doc.root,"version"));
                ok=version&&strcmp(version,theme_versions[0])==0;
                confc_unload(&doc);
            }
            if(ok){
                printf(_("Theme is up to date: %s\n"),file);
            }else{
                ok=theme_write_user("default",1);
            }
        }else if(!file){
            fprintf(stderr,_("Theme not available: %s\n"),name);
        }else{
            ok=theme_write_user(query.target,0);
        }
        free(file);
    }
    theme_roots_close(roots);
    return ok;
}

static confc_t theme_index_template(void){
    char *text=malloc(sizeof(theme_index_data)+1);
    if(text==NULL){
        return (confc_t){0};
    }
    memcpy(text,theme_index_data,sizeof(theme_index_data));
    text[sizeof(theme_index_data)]='\0';
    confc_t doc=toml_load_from_memory(text);
    free(text);
    return doc;
}

static void theme_node_free(confc_type_t *node){
    confc_t doc={.root=node};
    confc_unload(&doc);
}

static confc_type_t *theme_node_clone(const confc_type_t *src){
    if(src==NULL){
        return NULL;
    }
    switch(*src){
        case CONFC_NULL: {
            confc_type_t *node=malloc(sizeof(*node));
            if(node!=NULL){
                *node=CONFC_NULL;
            }
            return node;
        }
        case CONFC_STRING: {
            const confc_string_t *source=(const confc_string_t *)src;
            confc_string_t *node=calloc(1,sizeof(*node));
            if(node==NULL){
                return NULL;
            }
            node->tp=CONFC_STRING;
            node->size=source->size;
            node->str=malloc(source->size+1);
            if(node->str==NULL){
                free(node);
                return NULL;
            }
            memcpy(node->str,source->str,source->size+1);
            return (confc_type_t *)node;
        }
        case CONFC_INTEGER: {
            confc_integer_t *node=malloc(sizeof(*node));
            if(node!=NULL){
                *node=*(const confc_integer_t *)src;
            }
            return (confc_type_t *)node;
        }
        case CONFC_FLOAT: {
            confc_float_t *node=malloc(sizeof(*node));
            if(node!=NULL){
                *node=*(const confc_float_t *)src;
            }
            return (confc_type_t *)node;
        }
        case CONFC_BOOLEAN: {
            confc_boolean_t *node=malloc(sizeof(*node));
            if(node!=NULL){
                *node=*(const confc_boolean_t *)src;
            }
            return (confc_type_t *)node;
        }
        case CONFC_DATETIME: {
            confc_datetime_t *node=malloc(sizeof(*node));
            if(node!=NULL){
                *node=*(const confc_datetime_t *)src;
            }
            return (confc_type_t *)node;
        }
        case CONFC_ARRAY:
        case CONFC_ARRAY_OF_TABLES: {
            const confc_array_t *source=(const confc_array_t *)src;
            confc_array_t *node=calloc(1,sizeof(*node));
            if(node==NULL){
                return NULL;
            }
            node->tp=*src;
            if(source->size>0){
                node->items=calloc(source->size,sizeof(*node->items));
                if(node->items==NULL){
                    free(node);
                    return NULL;
                }
                for(size_t i=0;i<source->size;i++){
                    node->items[i]=theme_node_clone(source->items[i]);
                    if(node->items[i]==NULL){
                        node->size=i;
                        theme_node_free((confc_type_t *)node);
                        return NULL;
                    }
                    node->size=i+1;
                }
            }
            return (confc_type_t *)node;
        }
        case CONFC_TABLE: {
            const confc_table_t *source=(const confc_table_t *)src;
            confc_table_t *node=calloc(1,sizeof(*node));
            if(node==NULL){
                return NULL;
            }
            node->tp=CONFC_TABLE;
            for(size_t i=0;i<source->size;i++){
                confc_type_t *value=theme_node_clone(source->pairs[i].value);
                if(value==NULL){
                    theme_node_free((confc_type_t *)node);
                    return NULL;
                }
                if(confc_add_pair(node,source->pairs[i].key,value)!=0){
                    theme_node_free((confc_type_t *)node);
                    return NULL;
                }
            }
            return (confc_type_t *)node;
        }
    }
    return NULL;
}

static confc_pair_t *theme_pair_find(confc_table_t *table,const char *key){
    for(size_t i=0;i<table->size;i++){
        if(strcmp(table->pairs[i].key,key)==0){
            return &table->pairs[i];
        }
    }
    return NULL;
}

/* 目标索引已有的键保持不变，只在内联模板中有而目标缺少时补入初始值。 */
static int theme_merge_missing(confc_table_t *target,const confc_table_t *source){
    for(size_t i=0;i<source->size;i++){
        const confc_pair_t *pair=&source->pairs[i];
        if(strcmp(pair->key,"default")==0){
            continue;
        }
        confc_pair_t *existing=theme_pair_find(target,pair->key);
        if(existing==NULL){
            confc_type_t *value=theme_node_clone(pair->value);
            if(value==NULL||confc_add_pair(target,pair->key,value)!=0){
                return 0;
            }
        }else if(*existing->value==CONFC_TABLE&&*pair->value==CONFC_TABLE){
            if(!theme_merge_missing((confc_table_t *)existing->value,
                (const confc_table_t *)pair->value)){
                return 0;
            }
        }
    }
    return 1;
}

static confc_t theme_cover_index(confc_t existing){
    confc_t template=theme_index_template();
    confc_t result={0};
    if(template.root==NULL||*template.root!=CONFC_TABLE){
        confc_unload(&template);
        return result;
    }
    confc_table_t *table=calloc(1,sizeof(*table));
    if(table==NULL){
        confc_unload(&template);
        return result;
    }
    table->tp=CONFC_TABLE;
    result.root=(confc_type_t *)table;
    if(existing.root!=NULL&&*existing.root==CONFC_TABLE){
        confc_table_t *old=(confc_table_t *)existing.root;
        for(size_t i=0;i<old->size;i++){
            if(strcmp(old->pairs[i].key,"default")==0){
                continue;
            }
            confc_type_t *value=theme_node_clone(old->pairs[i].value);
            if(value==NULL||confc_add_pair(table,old->pairs[i].key,value)!=0){
                confc_unload(&result);
                confc_unload(&template);
                return (confc_t){0};
            }
        }
    }
    if(!theme_merge_missing(table,(const confc_table_t *)template.root)){
        confc_unload(&result);
        confc_unload(&template);
        return (confc_t){0};
    }
    confc_unload(&template);
    return result;
}

/* 激进覆盖：不检查版本，始终替换 default 目录并重写索引。 */
static int theme_cover_root(const char *dir){
    if(dir==NULL||dir[0]=='\0'){
        return 0;
    }
    if(!SDL_CreateDirectory(dir)){
        fprintf(stderr,_("Cannot create %s: %s\n"),dir,SDL_GetError());
        return 0;
    }
    SDL_Time now;
    if(!SDL_GetCurrentTime(&now)){
        return 0;
    }
    char *index=NULL,*temp=NULL,*stage=NULL,*backup=NULL;
    confc_t existing={0};
    confc_t merged={0};
    int ok=0;
    if(SDL_asprintf(&index,"%s/theme.toml",dir)<0||
        SDL_asprintf(&temp,"%s/.theme-%" SDL_PRIs64 ".tmp",dir,now)<0||
        SDL_asprintf(&stage,"%s/.default-%" SDL_PRIs64,dir,now)<0||
        SDL_asprintf(&backup,"%s/.theme-%" SDL_PRIs64 ".toml.bak",dir,now)<0){
        goto done;
    }
    int exists=SDL_GetPathInfo(index,NULL);
    if(exists){
        existing=confc_load(index);
        if(!SDL_CopyFile(index,backup)){
            fprintf(stderr,_("Cannot back up %s: %s\n"),index,SDL_GetError());
            goto done;
        }
        printf(_("Previous index saved in %s\n"),backup);
    }
    merged=theme_cover_index(existing);
    if(merged.root==NULL){
        fprintf(stderr,_("Cannot prepare %s\n"),index);
        goto done;
    }
    FILE *fp=fopen(temp,"wb");
    if(fp==NULL){
        fprintf(stderr,_("Cannot write %s: %s\n"),temp,SDL_GetError());
        goto done;
    }
    confc_write_toml(fp,&merged);
    int failed=ferror(fp);
    if(fclose(fp)||failed||!theme_unpack(dir,stage)){
        goto done;
    }
    ok=SDL_RenamePath(temp,index);
    if(ok){
        printf(_("Updated %s\n"),index);
    }
done:
    if(!ok){
        fprintf(stderr,_("Failed to cover theme: %s\n"),SDL_GetError());
        if(temp){
            SDL_RemovePath(temp);
        }
    }
    confc_unload(&merged);
    confc_unload(&existing);
    SDL_free(backup);
    SDL_free(stage);
    SDL_free(temp);
    SDL_free(index);
    return ok;
}

static int theme_root_coverable(theme_root_t *root){
    if(root==NULL){
        return 0;
    }
    char *index=confc_find_path(root->path,"theme.toml");
    if(index){
        free(index);
        return 1;
    }
    char *config=confc_find_path(root->path,"default/config.toml");
    if(config){
        free(config);
        return 1;
    }
    return 0;
}

static int theme_cover(const char *dir){
    theme_root_t *roots=NULL;
    char **paths=NULL;
    size_t count=0;
    int ok=0;
    if(dir!=NULL){
        paths=calloc(1,sizeof(*paths));
        if(paths==NULL){
            return 0;
        }
        paths[0]=SDL_strdup(dir);
        if(paths[0]==NULL){
            free(paths);
            return 0;
        }
        count=1;
    }else{
        roots=theme_roots_open();
        if(roots==NULL){
            return 0;
        }
        for(theme_root_t *root=roots;root;root=root->next){
            if(theme_root_coverable(root)){
                count++;
            }
        }
        if(count>0){
            paths=calloc(count,sizeof(*paths));
            if(paths==NULL){
                goto done;
            }
            size_t i=0;
            for(theme_root_t *root=roots;root;root=root->next){
                if(theme_root_coverable(root)){
                    paths[i]=SDL_strdup(root->path);
                    if(paths[i]==NULL){
                        goto done;
                    }
                    i++;
                }
            }
        }
    }
    if(count==0){
        printf("%s\n",_("No theme found to cover"));
        ok=1;
        goto done;
    }
    for(size_t i=0;i<count;i++){
        printf("  %s\n",paths[i]);
    }
    if(count==1){
        printf(_("Overwrite the default theme in %s? [y/N] "),paths[0]);
    }else{
        printf(_("Overwrite the default theme in %zu directories? [y/N] "),count);
    }
    fflush(stdout);
    char answer[32];
    int yes=0;
    if(fgets(answer,sizeof(answer),stdin)!=NULL){
        char *p=answer;
        while(*p==' '||*p=='\t'){
            p++;
        }
        yes=*p=='y'||*p=='Y';
    }
    if(!yes){
        printf("%s\n",_("Cancelled"));
        ok=1;
        goto done;
    }
    ok=1;
    for(size_t i=0;i<count&&ok;i++){
        ok=theme_cover_root(paths[i]);
    }
done:
    if(paths){
        for(size_t i=0;i<count;i++){
            SDL_free(paths[i]);
        }
        free(paths);
    }
    theme_roots_close(roots);
    return ok;
}

static void theme_check_usage(const char *program){
    fprintf(stderr,_("usage: %s [--theme [NAME]] [--path DIRS] [--list | --fix | --set NAME | --cover-default [DIR]]\n"),program);
    fprintf(stderr,"  %s\n",_("-l, --list      list usable themes"));
    fprintf(stderr,"  %s\n",_("-f, --fix       install the embedded default if missing or outdated"));
    fprintf(stderr,"  %s\n",_("--set NAME      select a default theme for this user"));
    fprintf(stderr,"  %s\n",_("--cover-default [DIR]  overwrite default themes with the embedded default after y/N"));
    fprintf(stderr,"  %s\n",_("--theme [NAME]  theme name, same as the showcase; omit NAME for the built-in theme"));
    fprintf(stderr,"  %s\n",_("--path DIRS     search path, same as setting SDLGUI_THEME_PATH"));
}

int main(int argc,char *argv[]){
    const char *theme=NULL;
    const char *path=NULL,*select=NULL;
    const char *cover=NULL;
    int list=0,repair=0,cover_mode=0;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--list")||!strcmp(argv[i],"-l")){
            list=1;
        }else if(!strcmp(argv[i],"--fix")||!strcmp(argv[i],"-f")){
            repair=1;
        }else if(!strcmp(argv[i],"--cover-default")){
            cover_mode=1;
            if(i+1<argc&&argv[i+1][0]&&argv[i+1][0]!='-'){
                cover=argv[++i];
            }
        }else if(!strcmp(argv[i],"--set")&&i+1<argc&&argv[i+1][0]&&argv[i+1][0]!='-'){
            select=argv[++i];
        }else if(SDL_strcmp(argv[i],"--theme")==0){
            theme="";
            if(i+1<argc&&argv[i+1][0]!='-'){
                /* 命令行不能传入 NUL，也接受字面量反斜杠和 0。 */
                theme=argv[++i];
                if(SDL_strcmp(theme,"\\0")==0){
                    theme="";
                }
            }
        }else if(SDL_strcmp(argv[i],"--path")==0){
            if(i+1>=argc||argv[i+1][0]=='-'){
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

    if(list+repair+(select!=NULL)+cover_mode>1||
        (theme&&(list||select||cover_mode||(repair&&!*theme)))){
        theme_check_usage(argv[0]);
        return 2;
    }
    if(path!=NULL&&SDL_setenv_unsafe("SDLGUI_THEME_PATH",path,1)!=0){
        fprintf(stderr,_("failed to set SDLGUI_THEME_PATH: %s\n"),SDL_GetError());
        return 1;
    }
    if(!SDL_Init(0)){
        fprintf(stderr,_("failed to initialize SDL: %s\n"),SDL_GetError());
        return 1;
    }
    SDL_SetLogPriorities(list?SDL_LOG_PRIORITY_CRITICAL:SDL_LOG_PRIORITY_WARN);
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
    if(cover_mode){
        status=!theme_cover(cover);
    }else if(list||select||repair){
        status=!theme_manage(select?select:theme,list,repair);
    }else if(requested_builtin){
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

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
#include <stdlib.h>
#include "CDS/confc.h"
#include <locale.h>
#include <stdint.h>
#include <string.h>
#include "sdlgui.h"
#include "sdlgui_internal.h"
#include "sdlgui_app.h"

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

static void config_quit(void);
static char *app_theme_key;

const char *sdlgui_app_theme_key(void){
    return app_theme_key;
}

void sdlgui_app_init(const char *name){
    int named=name&&*name;
#ifdef DEBUG
    named=named||SDL_getenv("SDLGUI_APP_NAME")!=NULL;
#endif
    if(!name||!*name){
        name=SDLGUI_TEXT_DOMAIN;
    }
#ifdef DEBUG
    int overwrite=0;
#else
    int overwrite=1;
#endif
    if(SDL_setenv_unsafe("SDLGUI_APP_NAME",name,overwrite)<0){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Failed to set SDLGUI_APP_NAME"));
        return;
    }
    const char *domain=SDL_getenv("SDLGUI_APP_NAME");
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(),"SDLGUI_APP_NAME",domain,true);
    SDL_free(app_theme_key);
    app_theme_key=NULL;
    if(named&&domain&&*domain&&!strpbrk(domain,"/\\:")){
        SDL_asprintf(&app_theme_key,"app.%s",domain);
    }
    if(setlocale(LC_ALL,"")==NULL){
        setlocale(LC_ALL,"C");
    }
#ifdef SDLGUI_HAVE_GETTEXT
    if(domain==NULL||domain[0]=='\0'){
        domain=SDLGUI_TEXT_DOMAIN;
    }
    char *copy=SDL_strdup(domain);
    if(copy==NULL){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("sdlgui_app_init: failed to copy text domain"));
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

void sdlgui_app_quit(void){
    config_quit();
    SDL_free(app_theme_key);
    app_theme_key=NULL;
#ifdef SDLGUI_HAVE_GETTEXT
    if(i18n_domain!=NULL){
        textdomain(SDLGUI_TEXT_DOMAIN);
        SDL_free(i18n_domain);
        i18n_domain=NULL;
    }
#endif
}

static int app_relative(const char *path){
    if(!path||!*path||*path=='/'||strpbrk(path,"\\:")){
        return 0;
    }
    while(path){
        const char *end=strchr(path,'/');
        size_t n=end?(size_t)(end-path):strlen(path);
        if(!n||(n==1&&*path=='.')||(n==2&&!strncmp(path,"..",2))){
            return 0;
        }
        path=end?end+1:NULL;
    }
    return 1;
}

/* 优先使用环境变量，Android 等没有 HOME 的环境回退到 SDL 用户目录。 */
static const char *app_home(void){
    const char *home=SDL_getenv("HOME");
#ifdef _WIN32
    if(home==NULL||home[0]=='\0'){
        home=SDL_getenv("USERPROFILE");
    }
#endif
    if(home==NULL||home[0]=='\0'){
        home=SDL_GetUserFolder(SDL_FOLDER_HOME);
    }
    return home!=NULL&&home[0]!='\0'?home:NULL;
}

static char *app_path(sdlgui_app_dir_t dir,int global,const char *path){
    static const char *user_dirs[]={".config",".local/share",".cache"};
    static const char *global_dirs[]={"/etc","/usr/share","/var/cache"};
    const char *name=SDL_getenv("SDLGUI_APP_NAME");
    /* 分阶段初始化时可能尚未调用 sdlgui_app_init()，沿用默认域名作为目录名。 */
    if(name==NULL||name[0]=='\0'){
        name=SDLGUI_TEXT_DOMAIN;
    }
    const char *home=app_home();
    size_t home_length=home?strlen(home):0;
    int home_slash=home_length>0&&(home[home_length-1]=='/'||home[home_length-1]=='\\');
    /* 显式配置路径只打开指定位置，不再尝试全局目录。 */
    if(dir==SDLGUI_APP_CONFIG&&path&&*path){
        if(*path=='/'){
            return !global&&app_relative(path+1)?SDL_strdup(path):NULL;
        }
        if(*path=='~'||!strncmp(path,"～/",sizeof("～/")-1)){
            path+=*path=='~'?1:sizeof("～")-1;
            if(global||*path!='/'||!home||!*home||!app_relative(path+1)){
                return NULL;
            }
            if(home_slash){
                while(*path=='/'||*path=='\\'){
                    path++;
                }
            }
            char *expanded=NULL;
            SDL_asprintf(&expanded,"%s%s",home,path);
            return expanded;
        }
    }
    if(!app_relative(name)||strchr(name,'/')||(path&&*path&&!app_relative(path))){
        return NULL;
    }
    char *result=NULL;
    if(global){
        if(path&&*path){
            SDL_asprintf(&result,"%s/%s/%s",global_dirs[dir],name,path);
        }else{
            SDL_asprintf(&result,"%s/%s",global_dirs[dir],name);
        }
    }else if(home&&*home){
        const char *separator=home_slash?"":"/";
        if(path&&*path){
            SDL_asprintf(&result,"%s%s%s/%s/%s",home,separator,user_dirs[dir],name,path);
        }else{
            SDL_asprintf(&result,"%s%s%s/%s",home,separator,user_dirs[dir],name);
        }
    }
    return result;
}

static FILE *app_open(sdlgui_app_dir_t dir,const char *path,const char *mode,char **resolved){
    if(!path||!*path||!mode||!*mode){
        return NULL;
    }
    int create=*mode=='w'||*mode=='a';
    for(int global=0;global<=!create;global++){
        char *file=app_path(dir,global,path);
        if(!file){
            continue;
        }
        if(create&&strrchr(file,'/')!=file){
            char *slash=strrchr(file,'/');
            *slash='\0';
            SDL_CreateDirectory(file);
            *slash='/';
        }
        FILE *fp=fopen(file,mode);
        if(fp&&resolved){
            *resolved=file;
        }else{
            SDL_free(file);
        }
        if(fp){
            return fp;
        }
    }
    return NULL;
}

FILE *sdlgui_app_get_config(const char *path,const char *mode){
    return app_open(SDLGUI_APP_CONFIG,path,mode,NULL);
}

FILE *sdlgui_app_get_data(const char *path,const char *mode){
    return app_open(SDLGUI_APP_DATA,path,mode,NULL);
}

FILE *sdlgui_app_get_cache(const char *path,const char *mode){
    return app_open(SDLGUI_APP_CACHE,path,mode,NULL);
}

char *sdlgui_app_get_dir(sdlgui_app_dir_t dir,const char *path,int create){
    if(dir!=SDLGUI_APP_CONFIG&&dir!=SDLGUI_APP_DATA&&dir!=SDLGUI_APP_CACHE){
        return NULL;
    }
    char *result=app_path(dir,0,path);
    if(result!=NULL&&create&&!SDL_CreateDirectory(result)){
        SDL_free(result);
        result=NULL;
    }
    return result;
}

typedef struct config_file_t{
    char *path;
    int writable;
    confc_t doc;
    struct config_file_t *next;
}config_file_t;

static config_file_t *configs;

/* 对同一文件的相对、绝对和用户目录写法共用一份配置。 */
static config_file_t *config_match(const char *file,int allow_suffix){
    if(!file||!*file){
        return NULL;
    }
    char *paths[]={app_path(SDLGUI_APP_CONFIG,0,file),app_path(SDLGUI_APP_CONFIG,1,file)};
    config_file_t *match=NULL;
    int ambiguous=0;
    for(int i=0;i<2;i++){
        if(!paths[i]){
            continue;
        }
        for(config_file_t *c=configs;c;c=c->next){
            if(!strcmp(c->path,paths[i])){
                match=c;
                ambiguous=0;
                goto done;
            }
            const char *dot=strrchr(c->path,'.');
            if(allow_suffix&&dot&&!strchr(dot,'/')&&
                (size_t)(dot-c->path)==strlen(paths[i])&&
                !strncmp(c->path,paths[i],strlen(paths[i]))){
                ambiguous|=match!=NULL&&match!=c;
                match=c;
            }
        }
    }
done:
    SDL_free(paths[0]);
    SDL_free(paths[1]);
    return ambiguous?NULL:match;
}

static config_file_t *config_lookup(const char *file,const char **key){
    if(!*key||!**key){
        return NULL;
    }
    if(file){
        return config_match(file,1);
    }
    const char *colon=strchr(*key,':');
    if(!colon||!colon[1]){
        return NULL;
    }
    char *name=SDL_strndup(*key,(size_t)(colon-*key));
    config_file_t *c=config_match(name,1);
    SDL_free(name);
    *key=colon+1;
    return c;
}

static void config_free(config_file_t *c){
    confc_unload(&c->doc);
    SDL_free(c->path);
    free(c);
}

int config_add(const char *path,int w){
    config_file_t *c=config_match(path,0);
    if(c){
        if(w&&!c->writable){
            FILE *fp=fopen(c->path,"r+b");
            if(!fp){
                return 0;
            }
            fclose(fp);
            c->writable=1;
        }
        return 1;
    }
    c=calloc(1,sizeof(*c));
    if(!c){
        return 0;
    }
    c->writable=w;
    FILE *fp=app_open(SDLGUI_APP_CONFIG,path,w?"r+b":"rb",&c->path);
    if(!fp&&w){
        /* 排他创建，不能截断已经存在但不可读的配置。 */
        fp=app_open(SDLGUI_APP_CONFIG,path,"w+bx",&c->path);
    }
    if(!fp){
        config_free(c);
        return 0;
    }
    int empty=fgetc(fp)==EOF&&feof(fp);
    fclose(fp);
    c->doc=empty?json_load_from_memory("{}"):confc_load(c->path);
    if(!c->doc.root){
        config_free(c);
        return 0;
    }
    c->next=configs;
    configs=c;
    return 1;
}

config_type_t *config_find_a(const char *file,const char *key){
    config_file_t *c=config_lookup(file,&key);
    return c?(config_type_t *)confc_find(c->doc.root,key):NULL;
}

config_type_t *config_find(const char *key){
    return config_find_a(NULL,key);
}

const char *config_take_string(config_type_t *node){
    return confc_take_string((confc_type_t *)node);
}

int64_t config_take_integer(config_type_t *node){
    return confc_take_integer((confc_type_t *)node);
}

double config_take_float(config_type_t *node){
    return confc_take_float((confc_type_t *)node);
}

int config_take_boolean(config_type_t *node){
    return confc_take_boolean((confc_type_t *)node);
}

static int config_suffix(config_file_t *c,const char *suffix){
    const char *ext=strrchr(c->path,'.');
    return ext&&SDL_strcasecmp(ext,suffix)==0;
}

static int config_yaml(config_file_t *c){
    return config_suffix(c,".yaml")||config_suffix(c,".yml");
}

int config_set(const char *file,const char *key,const char *value){
    config_file_t *c=config_lookup(file,&key);
    if(!c||!c->writable||!value){
        return 0;
    }
    confc_type_t *parent=c->doc.root;
    const char *dot=strrchr(key,'.');
    if(dot){
        char *prefix=SDL_strndup(key,(size_t)(dot-key));
        parent=prefix?confc_find(parent,prefix):NULL;
        SDL_free(prefix);
        key=dot+1;
    }
    if(!parent||*parent!=CONFC_TABLE||!*key){
        return 0;
    }
    confc_t v=json_load_from_memory(value);
    if(!v.root){
        return 0;
    }
    int toml=config_suffix(c,".toml");
    if((toml&&*v.root==CONFC_NULL)||
        (!toml&&!config_yaml(c)&&!config_suffix(c,".json")&&*v.root!=CONFC_STRING)){
        confc_unload(&v);
        return 0;
    }
    return confc_add_pair((confc_table_t *)parent,key,v.root)==0;
}

static void config_write_ini(FILE *fp,confc_table_t *table){
    for(size_t i=0;i<table->size;i++){
        confc_pair_t *pair=&table->pairs[i];
        if(*pair->value==CONFC_STRING){
            fprintf(fp,"%s=%s\n",pair->key,confc_take_string(pair->value));
        }
    }
    for(size_t i=0;i<table->size;i++){
        confc_pair_t *pair=&table->pairs[i];
        if(*pair->value==CONFC_TABLE){
            fprintf(fp,"[%s]\n",pair->key);
            config_write_ini(fp,(confc_table_t *)pair->value);
        }
    }
}

static int config_save(config_file_t *c){
    if(!c->writable){
        return 1;
    }
    FILE *fp=fopen(c->path,"wb");
    int failed=!fp;
    if(fp){
        if(config_suffix(c,".toml")){
            confc_write_toml(fp,&c->doc);
        }else if(config_suffix(c,".json")){
            confc_write_json(fp,&c->doc);
        }else if(config_yaml(c)){
            confc_write_yaml(fp,&c->doc);
        }else{
            config_write_ini(fp,(confc_table_t *)c->doc.root);
        }
        failed=ferror(fp);
        failed|=fclose(fp)!=0;
    }
    if(failed){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Failed to save %s"),c->path);
    }
    return !failed;
}

int config_sub(const char *path){
    config_file_t *c=config_match(path,1);
    if(!c||!config_save(c)){
        return 0;
    }
    config_file_t **link=&configs;
    while(*link!=c){
        link=&(*link)->next;
    }
    *link=c->next;
    config_free(c);
    return 1;
}

static void config_quit(void){
    while(configs){
        config_file_t *c=configs;
        configs=c->next;
        config_save(c);
        config_free(c);
    }
}

char *sdlgui_app_icon_path(const char *file,int index){
    if(!app_relative(file)){
        return NULL;
    }
    int data=index%2;
    char *relative=NULL;
    SDL_asprintf(&relative,"%s/%s",data?"icon":"theme/icon",file);
    char *path=app_path(data?SDLGUI_APP_DATA:SDLGUI_APP_CONFIG,index>=2,relative);
    SDL_free(relative);
    return path;
}

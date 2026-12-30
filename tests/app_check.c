/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include "sdlgui_app.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"app_check:%d: %s\n",__LINE__,#expr); \
        return 1; \
    } \
}while(0)

int main(void){
    sdlgui_app_init("app-test");
#ifdef DEBUG
    const char *expected="app-override";
#else
    const char *expected="app-test";
#endif
    CHECK(getenv("SDLGUI_APP_NAME")&&!strcmp(getenv("SDLGUI_APP_NAME"),expected));
#ifdef SDLGUI_HAVE_GETTEXT
    CHECK(!strcmp(textdomain(NULL),expected));
#endif
    CHECK(!sdlgui_app_get_config(NULL,"rb"));
    CHECK(!sdlgui_app_get_config("","rb"));
    CHECK(!sdlgui_app_get_data("../outside","w"));
    CHECK(!sdlgui_app_get_cache("nested/cache","r"));
    char expected_dir[4096];
    char *dir=NULL;
    SDL_PathInfo info;
    snprintf(expected_dir,sizeof(expected_dir),"%s/.cache/%s/nested/dir",getenv("HOME"),expected);
    dir=sdlgui_app_get_dir(SDLGUI_APP_CACHE,"nested/dir",1);
    CHECK(dir&&!strcmp(dir,expected_dir));
    CHECK(SDL_GetPathInfo(dir,&info)&&info.type==SDL_PATHTYPE_DIRECTORY);
    SDL_free(dir);
    snprintf(expected_dir,sizeof(expected_dir),"%s/.config/%s",getenv("HOME"),expected);
    dir=sdlgui_app_get_dir(SDLGUI_APP_CONFIG,NULL,1);
    CHECK(dir&&!strcmp(dir,expected_dir));
    SDL_free(dir);
    CHECK(!sdlgui_app_get_dir(SDLGUI_APP_CONFIG,"../escape",1));
    CHECK(!sdlgui_app_get_dir(SDLGUI_APP_CACHE,"/absolute",0));
    FILE *fp=sdlgui_app_get_cache("nested/cache","ab");
    CHECK(fp&&fputc('a',fp)=='a'&&fclose(fp)==0);
    fp=sdlgui_app_get_cache("nested/cache","rb");
    CHECK(fp&&fgetc(fp)=='a'&&fclose(fp)==0);
    fp=sdlgui_app_get_config("prefs.toml","w");
    CHECK(fp&&fputs("[ui]\nsize=12\n",fp)>=0&&fclose(fp)==0);
    CHECK(config_add("prefs.toml",1)&&config_add("other.json",1));
    CHECK(config_take_integer(config_find("prefs:ui.size"))==12);
    CHECK(config_set(NULL,"prefs.toml:ui.size","24"));
    CHECK(config_set("other","enabled","true"));
    char absolute[4096];
    snprintf(absolute,sizeof(absolute),"%s/.config/%s/nested/test.json",getenv("HOME"),expected);
    CHECK(!config_add("../escape.json",1));
    CHECK(config_add("nested/test.json",1));
    CHECK(config_set(absolute,"count","17"));
    CHECK(config_take_integer(config_find("nested/test:count"))==17);
    CHECK(config_sub(absolute)&&!config_sub("nested/test"));
    CHECK(!config_find("nested/test:count"));
    CHECK(config_add(absolute,0));
    CHECK(config_take_integer(config_find("nested/test:count"))==17);
    CHECK(config_add("~/outside/test.toml",1));
    CHECK(config_set(NULL,"~/outside/test:number","42"));
    CHECK(config_sub("nested/test")&&config_sub("～/outside/test"));
    snprintf(absolute,sizeof(absolute),"%s/outside/test.toml",getenv("HOME"));
    CHECK(config_add(absolute,0));
    CHECK(config_take_integer(config_find("~/outside/test:number"))==42);
    CHECK(config_sub(absolute)&&!config_find("~/outside/test:number"));
    CHECK(!config_find("bad")&&!config_find("prefs:missing"));
    sdlgui_app_quit();
    CHECK(!config_find("prefs:ui.size"));
    sdlgui_app_init("app-test");
    CHECK(config_add("prefs.toml",0)&&config_add("other.json",0));
    CHECK(config_take_integer(config_find_a("prefs.toml","ui.size"))==24);
    CHECK(config_take_boolean(config_find_a(NULL,"other:enabled"))==1);
    CHECK(!config_set("prefs","ui.size","36"));
    sdlgui_app_quit();
    return 0;
}

#include <SDL3/SDL.h>
#include "sdlgui.h"
#include "sdlgui_i18n.h"

int main(int argc,char **argv){
#ifdef SDLGUI_HAVE_GETTEXT
    const char *name=argc>3?argv[3]:NULL;
    const char *title="sdlgui-locale-test";
    const char *domain=name!=NULL?name:title;
    sdlgui_init(title,320,240,NULL,NULL,name);
    if(SDL_strcmp(textdomain(NULL),domain)!=0){
        SDL_Log("domain: expected %s, got %s",domain,textdomain(NULL));
        return 1;
    }
    const char *dir=bindtextdomain(domain,NULL);
    const char *expected=argc>1?argv[1]:SDLGUI_LOCALEDIR;
    if(argc>2&&SDL_strcmp(_("Test"),argv[2])!=0){
        SDL_Log("translation: expected %s, got %s",argv[2],_("Test"));
        return 1;
    }
    if(!dir||SDL_strcmp(dir,expected)!=0){
        SDL_Log("locale: expected %s, got %s",expected,dir?dir:"NULL");
        return 1;
    }
    sdlgui_quit();
#else
    (void)argc;
    (void)argv;
#endif
    return 0;
}

#include <SDL3/SDL.h>
#include "sdlgui_i18n.h"

int main(int argc,char **argv){
#ifdef SDLGUI_HAVE_GETTEXT
    sdlgui_i18n_init();
    const char *dir=bindtextdomain(SDLGUI_TEXT_DOMAIN,NULL);
    const char *expected=argc>1?argv[1]:SDLGUI_LOCALEDIR;
    if(argc>2&&SDL_strcmp(_("Test"),argv[2])!=0){
        SDL_Log("translation: expected %s, got %s",argv[2],_("Test"));
        return 1;
    }
    if(!dir||SDL_strcmp(dir,expected)!=0){
        SDL_Log("locale: expected %s, got %s",expected,dir?dir:"NULL");
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
    return 0;
}

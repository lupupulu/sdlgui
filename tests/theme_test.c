/* 验证多目录查找、主题映射和非 TOML 切片的加载。 */
#include <SDL3_ttf/SDL_ttf.h>
#include "sdlgui.h"

int main(void){
    if(!TTF_Init()){
        return 1;
    }
    sdlgui_theme_init(NULL);
    int ok=theme_get_color("color.0")==0x123456FFu;
    theme_quit();
    TTF_Quit();
    return ok?0:1;
}

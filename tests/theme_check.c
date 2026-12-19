/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include "theme.h"

#define CHECK(expr) do{ \
    if(!(expr)){ \
        fprintf(stderr,"theme_check:%d: %s\n",__LINE__,#expr); \
        return 1; \
    } \
}while(0)

static int load_theme(const char *config,const char *slice){
    if(slice!=NULL&&!SDL_SaveFile("build/test-slice.toml",slice,strlen(slice))){
        return 0;
    }
    if(!SDL_SaveFile("build/test-theme.toml",config,strlen(config))){
        return 0;
    }
    theme_set("build","test-theme.toml");
    return 1;
}

int main(void){
    CHECK(theme_select_slice("light")&&!theme_select_slice("dark"));
    CHECK(theme_get_color("color.0")==0xC0C0C0FF);
    CHECK(theme_get_color("progress.fill")==0x000080FF);
    CHECK(theme_get_size("button.rrect")==0.0f);

    const char *old="version='0.0.2'\nname='old'\n[button]\nrrect=3\n"
        "[slider]\nwidth=11\n[progress]\nanimation_time=0\n[slices]\nold='test-slice.toml'\n";
    const char *palette="color=[0x111111FF,0x222222FF,0x333333FF,0x444444FF]\n"
        "text=[0x000000FF]\n[button]\nnormal=0\n";
    CHECK(load_theme(old,palette));
    CHECK(theme_select_slice("old"));
    CHECK(theme_get_color("button.normal")==0);
    CHECK(theme_get_color("progress.track")==0x111111FF);
    CHECK(theme_get_color("checkbox.check")==0x222222FF);
    CHECK(theme_get_color("progress.fill")==0x333333FF);
    CHECK(theme_get_color("divider")==0x444444FF);
    CHECK(theme_get_size("progress.height")==11.0f);
    CHECK(theme_get_size("progress.rrect")==3.0f);
    CHECK(theme_get_size("checkbox.size")==16.0f);
    CHECK(theme_get_time("progress.animation_time")==0);

    CHECK(load_theme(old,"color=[0x123456FF]\ntext=[0]\n"));
    CHECK(theme_get_color("slider.normal")==0x123456FF);
    /* 失败的配置不能替换正在使用的主题。 */
    CHECK(load_theme(old,"text=[0]\n"));
    CHECK(load_theme(old,"color=[]\ntext=[0]\n"));
    CHECK(load_theme(old,"color=['bad']\ntext=[0]\n"));
    CHECK(load_theme(old,"color=[1]\ntext=[0]\n[progress]\nfill='bad'\n"));
    CHECK(theme_get_color("color.0")==0x123456FF);

    CHECK(load_theme("version='0.0.1'\nname='legacy'\nslider_width=13\n"
        "[Bright]\ncolor=[1,2,3,4,5,6,7,8,9]\ntext_color=[0]\ndivider_color=10\n",NULL));
    CHECK(theme_select_slice("Bright"));
    CHECK(theme_get_color("divider")==10);
    CHECK(theme_get_color("slider.highlight")==9);
    CHECK(theme_get_color("progress.fill")==3);
    CHECK(theme_get_size("progress.height")==13.0f);

    CHECK(load_theme("version='0.0.3'\nname='current'\n[button]\nheight=26\n[slider]\nwidth=11\n"
        "[slices]\ncurrent='test-slice.toml'\n",palette));
    CHECK(theme_select_slice("current"));
    CHECK(theme_get_color("color.2")==0x333333FF);
    CHECK(theme_get_color("progress.fill")==0);
    CHECK(theme_get_size("progress.height")==0.0f);
    CHECK(theme_get_size("button.height")==26.0f);
    CHECK(load_theme("version='9.9.9'\nname='unknown'\n[slices]\nother='test-slice.toml'\n",palette));
    CHECK(theme_select_slice("current"));
    theme_quit();
    return 0;
}

/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <stdint.h>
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
    CHECK(theme_get_color("html.link")==0x000080FF);
    CHECK(theme_get_color("html.code")==0xC0C0C0FF);
    CHECK(theme_get_size("html.gap")==8.0f);
    CHECK(theme_get_color("control_bar.fill")==0x000080FF);
    CHECK(theme_get_size("control_bar.label_gap")==6.0f);
    CHECK(theme_get_size("control_bar.interval")==32.0f);
    CHECK(theme_get_color("progress.fill")==0x000080FF);
    CHECK(theme_get_color("controller_point.confirm")==0x000080FF);
    CHECK(theme_get_size("controller_point.size")==32.0f);
    CHECK(theme_get_size("controller_point.speed")==600.0f);
    CHECK(theme_get_size("controller_point.scroll_speed")==10.0f);
    CHECK(theme_get_time("controller_point.animation_time")==150);
    CHECK(theme_get_size("confirm.default_width")==480.0f);
    CHECK(theme_get_size("confirm.default_height")==640.0f);
    CHECK(theme_get_size("confirm.min_width")==320.0f);
    CHECK(theme_get_size("confirm.min_height")==240.0f);
    CHECK(theme_get_size("message_box.width")==240.0f);
    CHECK(theme_get_size("message_box.max_width_offset")==0.85f);
    CHECK(theme_get_size("file_input.gap")==6.0f);
    CHECK(theme_get_color("file_input.highlight")==0xDFDFDFFF);
    CHECK(theme_get_size("button_icon.rrect")==5.0f);
    CHECK(theme_get_color("button_icon.highlight")==0xDFDFDFFF);
    CHECK(theme_get_size("button.rrect")==0.0f);
    CHECK(theme_get_size("item.height")==40.0f);
    CHECK(theme_get_size("item.bar.gap")==1.0f);
    CHECK(theme_get_size("input.height")==40.0f);
    CHECK(theme_get_text_size(TEXT_TITLE)==18.0f);
    CHECK(theme_get_text_size(TEXT_SUBTITLE)==14.0f);
    CHECK(theme_get_text_size(TEXT_CONTEXT)==13.0f);
    CHECK(theme_get_text_size(TEXT_DESCRIPTION)==11.0f);
    CHECK(strcmp(theme_get_font(TEXT_DESCRIPTION),"sans-serif")==0);

    const char *palette="color=[0x111111FF,0x222222FF,0x333333FF,0x444444FF]\n"
        "text=[0x000000FF]\n[item]\nbackground=[0x123456FF,0x654321FF]\n"
        "[button]\nnormal=0\n";

    /* 0.0.4 不再接受旧版主题配置。 */
    const char *old="version='0.0.2'\nname='old'\n[button]\nrrect=3\n"
        "[slider]\nwidth=11\n[progress]\nanimation_time=0\n[slices]\nold='test-slice.toml'\n";
    CHECK(load_theme(old,palette));
    CHECK(!theme_select_slice("old"));
    CHECK(theme_get_color("color.0")==0xC0C0C0FF);
    CHECK(load_theme("version='0.0.3'\nname='old'\n[slices]\nold='test-slice.toml'\n",palette));
    CHECK(!theme_select_slice("old"));
    CHECK(theme_get_color("color.0")==0xC0C0C0FF);

    /* text_size 必须是非空数组，且每项在合法范围内。 */
    CHECK(load_theme("version='0.0.4'\nname='bad'\ntext_size=[]\n[slices]\nbad='test-slice.toml'\n",palette));
    CHECK(load_theme("version='0.0.4'\nname='bad'\ntext_size=[18,14,13,0]\n[slices]\nbad='test-slice.toml'\n",palette));

    CHECK(load_theme("version='0.0.4'\nname='current'\ntext_size=[18,14,13,10]\n"
        "[item]\nbar.gap=3\n"
        "[input]\nheight=37\n"
        "[button]\nheight=26\nanimation_time=4294967297\n[slider]\nwidth=11\n"
        "[confirm]\ndefault_width=400\ndefault_height=500\nmin_width=300\nmin_height=200\n"
        "[message_box]\nwidth=300\nmax_width_offset=0.8\n"
        "[slices]\ncurrent='test-slice.toml'\n",palette));
    CHECK(theme_select_slice("current"));
    CHECK(theme_get_color("color.2")==0x333333FF);
    CHECK(theme_get_color("progress.fill")==0);
    CHECK(theme_get_size("progress.height")==0.0f);
    CHECK(theme_get_size("button.height")==26.0f);
    CHECK(theme_get_size("input.height")==37.0f);
    CHECK(theme_get_size("item.bar.gap")==3.0f);
    CHECK(theme_get_time("button.animation_time")==UINT64_C(4294967297));
    CHECK(theme_get_size("confirm.default_width")==400.0f);
    CHECK(theme_get_size("confirm.default_height")==500.0f);
    CHECK(theme_get_size("confirm.min_width")==300.0f);
    CHECK(theme_get_size("confirm.min_height")==200.0f);
    CHECK(theme_get_size("message_box.width")==300.0f);
    CHECK(theme_get_size("message_box.max_width_offset")==0.8f);
    CHECK(theme_get_text_size(TEXT_DESCRIPTION)==10.0f);
    CHECK(theme_get_color_at("item.background",0,0)==0x123456FF);
    CHECK(theme_get_color_at("item.background",1,0)==0x654321FF);
    CHECK(theme_get_color_at("item.background",2,0)==0x654321FF);
    CHECK(theme_get_color_at("item.background",0,0xFFFFFFFF)==0x123456FF);
    CHECK(theme_get_color_at("missing.background",0,0xABCDEF01)==0xABCDEF01);

    /* 失败的配置不能替换正在使用的主题。 */
    CHECK(load_theme("version='0.0.4'\nname='bad'\n[slices]\nbad='test-slice.toml'\n","color=[]\ntext=[0]\n"));
    CHECK(!theme_select_slice("bad"));
    CHECK(theme_get_color("color.0")==0x111111FF);
    CHECK(load_theme("version='0.0.4'\nname='bad'\n[slices]\nbad='test-slice.toml'\n",
        "color=['bad']\ntext=[0]\n"));
    CHECK(theme_get_color("color.0")==0x111111FF);
    CHECK(load_theme("version='9.9.9'\nname='unknown'\n[slices]\nother='test-slice.toml'\n",palette));
    CHECK(theme_select_slice("current")&&theme_get_color("color.0")==0x111111FF);
    theme_quit();
    return 0;
}

/* SPDX-License-Identifier: LGPL-3.0-or-later */
#include <SDL3/SDL.h>
#include "sdlgui.h"
#include "sdlgui_i18n.h"

enum { WIDTH=800,HEIGHT=500,TOP=56,MID=278,HALF=46,RADIUS=8,EDGE=48,GOAL=5 };

typedef struct game_t{
    SDL_Renderer *renderer;
    layout_rect_t *menu;
    widget_button_t *play,*pause;
    float player,cpu,x,y,vx,vy;
    int left,right,playing,fast,quit;
}game_t;

static void game_serve(game_t *game){
    game->player=game->cpu=MID;
    game->x=WIDTH/2;
    game->y=MID;
    game->vx=(game->left+game->right)%2?330:-330;
    game->vy=SDL_rand(2)?150:-150;
    char text[96];
    SDL_snprintf(text,sizeof(text),_("Pause    %d  :  %d"),game->left,game->right);
    widget_button_set_text(game->pause,text);
}

static void game_menu(game_t *game,int show){
    layout_base(game->menu)->enable=show;
    layout_base(game->menu)->active=show;
    layout_base(game->pause)->enable=!show;
    layout_base(game->pause)->active=!show;
    if(show){
        char text[96];
        if(game->playing){
            SDL_strlcpy(text,_("Resume"),sizeof(text));
        }else{
            SDL_snprintf(text,sizeof(text),game->left==GOAL?_("You win %d : %d   /   Replay"):_("CPU wins %d : %d   /   Replay"),game->left,game->right);
        }
        widget_button_set_text(game->play,text);
    }
}

static void game_play(int status,void *data){
    game_t *game=data;
    if(status!=BUTTON_STATUS_TRIGGER){
        return;
    }
    if(!game->playing){
        game->left=game->right=0;
        game->playing=1;
        game_serve(game);
    }
    game_menu(game,0);
}

static void game_pause(int status,void *data){
    if(status==BUTTON_STATUS_TRIGGER){
        game_menu(data,1);
    }
}

static void game_fast(int on,void *data){
    game_t *game=data;
    game->fast=on;
}

static void game_quit(int status,void *data){
    game_t *game=data;
    if(status==BUTTON_STATUS_TRIGGER){
        game->quit=1;
    }
}

static int game_ui(game_t *game){
    game->pause=widget_button_create(
        sdlgui_window_root(sdlgui_window_main()),204,ALIGN_POS(ALIGN_END,ALIGN_START,-16,12),ALIGN_SIZE_FIXED,
        _("Pause    0  :  0"),game_pause,game
    );
    game->menu=layout_rect_create(NULL,380,300,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,theme_get_color("color.1"));
    layout_rect_t *menu=game->menu;
    if(!menu||!game->pause){
        return 0;
    }
    layout_base(game->pause)->active=0;
    layout_base(game->pause)->enable=0;
    game->play=widget_button_create(
        menu,248,ALIGN_POS(ALIGN_CENTER,ALIGN_CENTER,0,30),ALIGN_SIZE_FIXED,_("Start"),game_play,game
    );
    return game->play&&layout_label_create(
        menu,350,44,ALIGN_POS(ALIGN_CENTER,ALIGN_CENTER,0,-106),ALIGN_SIZE_FIXED,
        ALIGN_POS_CENTER,theme_obtain_font("sans-serif",28),_("Orbit Rally"),theme_get_text_color(TEXT_TITLE)
    )&&layout_label_create(
        menu,360,32,ALIGN_POS(ALIGN_CENTER,ALIGN_CENTER,0,-66),ALIGN_SIZE_FIXED,
        ALIGN_POS_CENTER,theme_obtain_font("sans-serif",16),_("W / S or Up / Down     Esc: Pause     First to 5"),theme_get_text_color(TEXT_CONTEXT)
    )&&widget_checkbox_text_create(
        menu,ALIGN_POS(ALIGN_CENTER,ALIGN_CENTER,0,-20),ALIGN_SIZE_FIXED,_("Faster CPU"),game_fast,game
    )&&widget_button_create(
        menu,248,ALIGN_POS(ALIGN_CENTER,ALIGN_CENTER,0,88),ALIGN_SIZE_FIXED,_("Quit"),game_quit,game
    );
}

static void game_update(game_t *game,float dt){
    if(layout_base(game->menu)->enable){
        return;
    }
    const bool *keys=SDL_GetKeyboardState(NULL);
    int direction=(keys[SDL_SCANCODE_S]||keys[SDL_SCANCODE_DOWN])-
        (keys[SDL_SCANCODE_W]||keys[SDL_SCANCODE_UP]);
    game->player=SDL_clamp(game->player+direction*440*dt,TOP+HALF,HEIGHT-HALF);
    float step=(game->fast?330:200)*dt;
    float target=game->vx>0?game->y:MID;
    game->cpu+=SDL_clamp(target-game->cpu,-step,step);
    game->cpu=SDL_clamp(game->cpu,TOP+HALF,HEIGHT-HALF);

    float old=game->x;
    game->x+=game->vx*dt;
    game->y+=game->vy*dt;
    if(game->y<TOP+RADIUS||game->y>HEIGHT-RADIUS){
        game->y=SDL_clamp(game->y,TOP+RADIUS,HEIGHT-RADIUS);
        game->vy=-game->vy;
    }
    /* 只在穿过中线时加速，避免连续多帧叠加。 */
    if(((old<WIDTH/2&&game->x>=WIDTH/2)||(old>WIDTH/2&&game->x<=WIDTH/2))&&
        SDL_fabsf(game->y-MID)<=50){
        game->vx=SDL_clamp(game->vx*1.3f,-650,650);
    }
    int left=game->vx<0;
    float offset=game->y-(left?game->player:game->cpu);
    if((left?old>EDGE&&game->x<=EDGE:old<WIDTH-EDGE&&game->x>=WIDTH-EDGE)&&
        SDL_fabsf(offset)<=HALF+RADIUS){
        game->x=left?EDGE:WIDTH-EDGE;
        game->vx=-game->vx;
        game->vy=offset*7;
    }
    if(game->x<-RADIUS||game->x>WIDTH+RADIUS){
        if(left){
            game->right++;
        }else{
            game->left++;
        }
        if(game->left==GOAL||game->right==GOAL){
            game->playing=0;
            game_menu(game,1);
        }else{
            game_serve(game);
        }
    }
}

static void game_draw(game_t *game){
    SDL_Renderer *r=game->renderer;
    SDL_SetRenderDrawColor(r,10,18,40,255);
    SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r,80,106,158,255);
    for(int i=1;i<=100;i++){
        SDL_RenderPoint(r,i*137%WIDTH,i*i*17%HEIGHT);
    }
    SDL_RenderLine(r,0,TOP,WIDTH,TOP);
    for(int i=TOP;i<HEIGHT;i+=16){
        SDL_RenderLine(r,WIDTH/2,i,WIDTH/2,i+6);
    }
    SDL_SetRenderDrawColor(r,255,114,129,255);
    SDL_RenderFillRect(r,&(SDL_FRect){WIDTH-EDGE+RADIUS,game->cpu-HALF,12,2*HALF});
    SDL_SetRenderDrawColor(r,68,227,215,255);
    SDL_RenderFillRect(r,&(SDL_FRect){EDGE-RADIUS-12,game->player-HALF,12,2*HALF});
    SDL_SetRenderDrawColor(r,255,203,72,255);
    SDL_RenderRect(r,&(SDL_FRect){WIDTH/2-6,MID-50,12,100});
    for(int i=-RADIUS;i<=RADIUS;i++){
        float width=SDL_sqrtf(RADIUS*RADIUS-i*i);
        SDL_RenderLine(r,game->x-width,game->y+i,game->x+width,game->y+i);
    }
    /* 宿主提交唯一的一帧，界面只叠加到当前渲染目标。 */
    sdlgui_render_overlay();
    SDL_RenderPresent(r);
}

static void game_click(game_t *game,SDL_Window *window,float x,float y){
    /* 测试窗口是逻辑尺寸的两倍，按移动、按下、释放的顺序传入窗口坐标。 */
    SDL_WindowID id=SDL_GetWindowID(window);
    SDL_Event motion={.motion={.type=SDL_EVENT_MOUSE_MOTION,.windowID=id,.x=x*2,.y=y*2}};
    SDL_Event event={.button={
        .type=SDL_EVENT_MOUSE_BUTTON_DOWN,.windowID=id,.button=SDL_BUTTON_LEFT,.down=true,.x=x*2,.y=y*2
    }};
    sdlgui_handle_event(&motion);
    game_draw(game);
    sdlgui_handle_event(&event);
    game_draw(game);
    event.type=SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down=false;
    sdlgui_handle_event(&event);
    game_draw(game);
    /* 回调切换菜单后，下一帧完成新启用控件的布局。 */
    game_draw(game);
}

static int game_check(game_t *game,SDL_Window *window){
    game_draw(game);
    game_click(game,window,400,230);
    if(!game->fast){
        return SDL_SetError(_("Difficulty click failed"));
    }
    game_click(game,window,400,280);
    if(!game->playing||layout_base(game->menu)->enable){
        return SDL_SetError(_("Start click failed"));
    }
    game->x=EDGE+1;
    game->y=MID+20;
    game_click(game,window,680,28);
    game_update(game,0.02f);
    if(game->x!=EDGE+1){
        return SDL_SetError(_("Pause failed"));
    }
    game_click(game,window,400,280);
    game_update(game,0.02f);
    if(game->vx<=0||game->vy<=0){
        return SDL_SetError(_("Paddle bounce failed"));
    }
    game->x=WIDTH/2-1;
    game_update(game,0.02f);
    if(game->vx<=330){
        return SDL_SetError(_("Boost failed"));
    }
    game->x=WIDTH-EDGE-1;
    game_update(game,0.02f);
    if(game->vx>=0){
        return SDL_SetError(_("CPU bounce failed"));
    }
    game->x=-RADIUS;
    game_update(game,0.02f);
    for(int i=0;i<GOAL;i++){
        game->x=WIDTH+RADIUS;
        game->vx=330;
        game_update(game,0.02f);
    }
    game_draw(game);
    if(game->left!=GOAL||game->right!=1||game->playing||!layout_base(game->menu)->enable){
        return SDL_SetError(_("Game over failed"));
    }
    game_click(game,window,400,280);
    if(game->left||game->right||!game->playing||!game->fast){
        return SDL_SetError(_("Restart failed"));
    }
    return 1;
}

int main(int argc,char **argv){
    int check=argc>1&&SDL_strcmp(argv[1],"--check")==0;
    int scale=check?2:1;
    SDL_Window *window=NULL;
    game_t game={.player=MID,.cpu=MID,.x=140,.y=120};
    int ok=SDL_Init(SDL_INIT_VIDEO)&&SDL_CreateWindowAndRenderer(
        _("Orbit Rally"),WIDTH*scale,HEIGHT*scale,check?SDL_WINDOW_HIDDEN:SDL_WINDOW_RESIZABLE,&window,&game.renderer
    )&&SDL_SetRenderLogicalPresentation(game.renderer,WIDTH,HEIGHT,SDL_LOGICAL_PRESENTATION_LETTERBOX)&&
        sdlgui_init_embedded(window,game.renderer,NULL);
    if(ok){
        ok=game_ui(&game);
        if(ok&&check){
            ok=game_check(&game,window);
        }
        Uint64 previous=SDL_GetTicks();
        while(ok&&!check&&!game.quit){
            SDL_Event event;
            while(SDL_PollEvent(&event)){
                if(!sdlgui_handle_event(&event)){
                    game.quit=1;
                }else if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST&&game.playing){
                    game_menu(&game,1);
                }else if(event.type==SDL_EVENT_KEY_DOWN&&!event.key.repeat&&event.key.key==SDLK_ESCAPE&&game.playing){
                    game_menu(&game,!layout_base(game.menu)->enable);
                }
            }
            Uint64 now=SDL_GetTicks();
            game_update(&game,SDL_min(now-previous,50)/1000.0f);
            previous=now;
            game_draw(&game);
            SDL_Delay(16);
        }
        sdlgui_quit();
    }
    if(!ok){
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,_("Game test failed: %s"),SDL_GetError());
    }
    SDL_DestroyRenderer(game.renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return !ok;
}

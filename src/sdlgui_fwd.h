/* SPDX-License-Identifier: LGPL-3.0-or-later */
#ifndef SDLGUI_FWD_H
#define SDLGUI_FWD_H

/* 仅通过指针使用的 SDL 类型。调用 SDL 函数的源文件自行包含对应头文件。 */
#ifndef SDL_TTF_H_
typedef struct TTF_Font TTF_Font;
#endif
#ifndef SDL_render_h_
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
#endif
#ifndef SDL_events_h_
typedef union SDL_Event SDL_Event;
#endif

#endif

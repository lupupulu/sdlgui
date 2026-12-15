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

#ifndef SDLGUI_SELECTION_H
#define SDLGUI_SELECTION_H

#include <SDL3/SDL.h>

/* 只保存手势状态。字节位置由输入框或排版后的文本提供。 */
typedef struct {
    Uint64 click_time;
    float x,y;
    unsigned last_left:1;
    unsigned tracking:1;
    unsigned dragged:1;
}widget_selection_t;

typedef enum {
    SELECTION_NONE,SELECTION_BEGIN,SELECTION_EXTEND,SELECTION_WORD,SELECTION_CLICK
}selection_action_t;

selection_action_t widget_selection_mouse(widget_selection_t *state,int inside);
void widget_selection_word(const char *text,size_t pos,size_t *start,size_t *end);
int widget_selection_copy(const char *text,size_t start,size_t end);
void widget_selection_draw(const SDL_FRect *rect,unsigned color);

#endif

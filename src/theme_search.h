/* SPDX-License-Identifier: LGPL-3.0-or-later */
#ifndef SDLGUI_THEME_SEARCH_H
#define SDLGUI_THEME_SEARCH_H

#include "CDS/confc.h"

/* 索引归搜索列表所有，同一优先级保留路径顺序。 */
typedef struct theme_root_t{
    char *path;
    confc_t index;
    int low;
    struct theme_root_t *next;
}theme_root_t;

typedef enum {
    THEME_FIND,   /* 只定位文件，供错误诊断 */
    THEME_LOAD,   /* 加载主题并应用偏好 */
    THEME_EXACT,  /* 校验名称，不回退 */
    THEME_SELECT  /* 与精确校验相同，但 default 指原始目录 */
}theme_search_mode_t;

typedef struct theme_query_t{
    theme_search_mode_t mode;
    int no_decoration;
    const char *target; /* 借用输入名称或索引中的映射值 */
}theme_query_t;

theme_root_t *theme_roots_open(void);
void theme_roots_close(theme_root_t *roots);
char *theme_resolve(theme_root_t *roots,const char *name,theme_query_t *query);
int theme_try_config(const char *path,const char *file,int apply);

#endif

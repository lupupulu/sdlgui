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

#ifndef SDLGUI_APP_H
#define SDLGUI_APP_H

#include <stdint.h>
#include <stdio.h>

#ifndef SDLGUI_TEXT_DOMAIN
#define SDLGUI_TEXT_DOMAIN "pacman-gui"
#endif

/* 有 libintl 就使用真正的 gettext；macOS 默认没有 libintl，
 * 未安装 gettext 时退化为直接返回英文 msgid（界面仍然可用）。 */
#ifndef SDLGUI_HAVE_GETTEXT
#if !defined(SDLGUI_NO_GETTEXT) && defined(__has_include)
#if __has_include(<libintl.h>)
#define SDLGUI_HAVE_GETTEXT 1
#endif
#endif
#endif

#ifdef SDLGUI_HAVE_GETTEXT
#include <libintl.h>
#else
/* 没有 gettext 时直接保留字面量：这样 _("...") 仍是字符串字面量，
 * 编译器不会因为把非字面量当格式串而报 -Wformat-security。 */
#define gettext(msgid) (msgid)
#define bindtextdomain(domain,directory) ((void)(domain),(void)(directory))
#define bind_textdomain_codeset(domain,codeset) ((void)(domain),(void)(codeset))
#define textdomain(domain) ((void)(domain))
#endif

#define _(String) gettext(String)

/* 设置应用目录名和 gettext 域。DEBUG 优先沿用环境中的 SDLGUI_APP_NAME。 */
void sdlgui_app_init(const char *name);
/* 保存可写配置并释放应用资源。 */
void sdlgui_app_quit(void);

/* 路径相对应用目录，读时回退全局目录，w/a 在用户目录创建。调用方负责 fclose。 */
FILE *sdlgui_app_get_config(const char *path,const char *mode);
/* 打开应用数据文件，调用方负责 fclose。 */
FILE *sdlgui_app_get_data(const char *path,const char *mode);
/* 打开应用缓存文件，调用方负责 fclose。 */
FILE *sdlgui_app_get_cache(const char *path,const char *mode);
/* 应用目录类型，对应配置、数据和缓存。 */
typedef enum {
    SDLGUI_APP_CONFIG,
    SDLGUI_APP_DATA,
    SDLGUI_APP_CACHE
}sdlgui_app_dir_t;
/* 返回用户配置、数据或缓存目录下的绝对路径，path 为空时返回应用目录本身。
 * create 非零时创建目标目录；失败返回 NULL，调用方负责 SDL_free。 */
char *sdlgui_app_get_dir(sdlgui_app_dir_t dir,const char *path,int create);

/* 相对路径从应用配置目录查找，也可使用 / 绝对路径或 ~/ 用户路径。
 * 注册成功返回 1。w 非零时查找可写文件或创建配置。 */
int config_add(const char *path,int w);
/* 可写时先保存，再解除管理并使借用节点失效。成功返回 1，保存失败保留管理。 */
int config_sub(const char *path);
/* 应用配置节点类型，与内部解析器的类型顺序一致。 */
typedef enum {
    CONFIG_NULL,
    CONFIG_STRING,
    CONFIG_INTEGER,
    CONFIG_FLOAT,
    CONFIG_BOOLEAN,
    CONFIG_DATETIME,
    CONFIG_ARRAY,
    CONFIG_TABLE,
    CONFIG_ARRAY_OF_TABLES
}config_type_t;
/* 返回借用节点；file 为空时 key 使用 文件名:键，文件名可省略扩展名。 */
config_type_t *config_find_a(const char *file,const char *key);
/* 按 文件名:键 查询，省略扩展名时须能唯一匹配。 */
config_type_t *config_find(const char *key);
/* 字符串由配置持有，类型不匹配返回 NULL。 */
const char *config_take_string(config_type_t *node);
/* 读取整数，类型不匹配返回 0。 */
int64_t config_take_integer(config_type_t *node);
/* 读取浮点值，类型不匹配返回 0。 */
double config_take_float(config_type_t *node);
/* 读取布尔值，类型不匹配返回 -1。 */
int config_take_boolean(config_type_t *node);
/* 在可写配置中设置键，value 是 JSON 字面量。 */
int config_set(const char *file,const char *key,const char *value);

#endif

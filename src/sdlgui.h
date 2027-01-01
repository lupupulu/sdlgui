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

#ifndef SDLGUI_H
#define SDLGUI_H

#include <stddef.h>
#include <SDL3/SDL_video.h>
#include "sdlgui_common.h"
#include "theme.h"
#include "layout.h"
#include "widget.h"
#include "widget_html.h"
#include "input.h"

/* sdlgui_init() 单窗口以及需要默认样式的新窗口使用的窗口标志。 */
#define SDLGUI_DEFAULT_WINDOW_FLAG (SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY)

/* 主题搜索路径的兜底值，统一先用户目录、后全局目录。仅 DEBUG 自动加入
 * 可执行文件相对的 assets、../assets 和 themes；设置 SDLGUI_THEME_PATH 环境变量会完全覆盖。 */
#ifndef SDLGUI_THEME_PATH
#if defined(_WIN32)
#define SDLGUI_THEME_PATH "~/AppData/Local/${SDLGUI_APP_NAME}/theme;~/AppData/Local/sdlgui;C:/ProgramData/${SDLGUI_APP_NAME}/theme;C:/ProgramData/sdlgui"
#elif defined(__APPLE__)
#define SDLGUI_THEME_PATH "~/Library/Application Support/${SDLGUI_APP_NAME}/theme:~/Library/Application Support/sdlgui:/Library/Application Support/${SDLGUI_APP_NAME}/theme:/Library/Application Support/sdlgui:/opt/homebrew/share/sdlgui:/usr/local/share/sdlgui"
#else
#define SDLGUI_THEME_PATH "~/.local/share/sdlgui:~/.config/sdlgui:"\
                          "~/.config/${SDLGUI_APP_NAME}/theme:~/.local/share/${SDLGUI_APP_NAME}/theme:"\
                          "/etc/sdlgui:/usr/share/sdlgui:"\
                          "/etc/${SDLGUI_APP_NAME}/theme:/usr/share/${SDLGUI_APP_NAME}/theme"
#endif
#endif

/* gettext 搜索目录，始终用 ':' 分隔多个路径；相对路径以可执行文件所在目录为
 * 基准，并支持 ~ 和 $VAR / ${VAR} 展开。由 sdlgui_app_init() 使用，可覆盖。 */
#ifndef SDLGUI_GETTEXT_PATH
#ifdef DEBUG
#define SDLGUI_LOCAL_LOCALE_PATH "locale:../locale:../Resources/locale:"
#elif defined(_WIN32)||defined(__APPLE__)
/* Windows 安装目录和 macOS 应用包中的翻译。 */
#define SDLGUI_LOCAL_LOCALE_PATH ":locale"
#else
#define SDLGUI_LOCAL_LOCALE_PATH ""
#endif
#if defined(_WIN32)
#define SDLGUI_SYSTEM_LOCALE_PATH "~/AppData/Local/${SDLGUI_APP_NAME}/locale:~/AppData/Local/sdlgui/locale:$PROGRAMDATA/${SDLGUI_APP_NAME}/locale:$PROGRAMDATA/sdlgui/locale"
#elif defined(__APPLE__)
#define SDLGUI_SYSTEM_LOCALE_PATH "~/Library/Application Support/${SDLGUI_APP_NAME}/locale:~/Library/Application Support/sdlgui/locale:/Library/Application Support/${SDLGUI_APP_NAME}/locale:/Library/Application Support/sdlgui/locale:/opt/homebrew/share/locale:/usr/local/share/locale:/usr/share/locale"
#else
#define SDLGUI_SYSTEM_LOCALE_PATH "~/.local/share/${SDLGUI_APP_NAME}/locale:~/.local/share/locale:/usr/local/share/${SDLGUI_APP_NAME}/locale:/usr/local/share/locale:/usr/share/${SDLGUI_APP_NAME}/locale:/usr/share/locale"
#endif
#ifdef DEBUG
#define SDLGUI_GETTEXT_PATH SDLGUI_LOCAL_LOCALE_PATH SDLGUI_SYSTEM_LOCALE_PATH
#else
#define SDLGUI_GETTEXT_PATH SDLGUI_SYSTEM_LOCALE_PATH SDLGUI_LOCAL_LOCALE_PATH
#endif
#endif


/* theme: 主题名。先查 theme.toml 的 app.<应用名>，再查传入的主题名（可用
 * class.xxx 或 app.xxx）。Windows 和 Linux 支持 no_decoration 自绘标题栏。命中时用其值作为
 * 实际主题名；theme 为 NULL 时用 "default" 作为键，空串则跳过外部主题加载。
 * 然后查找 <主题名>/config.toml，找不到再回退 default/config.toml，
 * 仍然找不到则使用内置主题。iconpath 为 NULL 时跳过图标设置。
 * app_name 传给 sdlgui_app_init()，用于应用目录和 gettext 域名。 */
void sdlgui_init(const char *title,int width,int height,const char *iconpath,const char *theme,const char *app_name);
/* 嵌入现有 SDL3 应用，借用窗口和渲染器，失败返回 0。仅支持一个活动上下文。
 * 在宿主销毁窗口或渲染器之前调用 sdlgui_quit()。 */
int sdlgui_init_embedded(SDL_Window *w,SDL_Renderer *r,const char *theme);

/* 分步初始化，成功返回 1。自建窗口先初始化视频；已有窗口直接绑定。
 * 两条路径都接着初始化字体和主题。中途失败用 sdlgui_quit() 清理。 */
int sdlgui_init_video(void);
/* 初始化后可创建附加窗口。创建不切换上下文，关闭请求在帧末回收。
 * 在主线程构建布局前选中所属窗口，事件与绘制结束时自动恢复原上下文。 */
layout_window_t *sdlgui_window_create(const char *title,int width,int height,SDL_WindowFlags flags);
/* 在调用方提供的 layout_window_t 存储中创建独立窗口，供 vwindow 使用。
 * 窗口关闭后会在帧末释放其布局，但不会释放该存储；需要由窗口系统回收时
 * 将返回窗口的 owned_storage 设为 1。 */
int sdlgui_window_create_in(layout_window_t *storage,const char *title,int width,int height,SDL_WindowFlags flags);
layout_window_t *sdlgui_window_main(void);
layout_window_t *sdlgui_window_current(void);
layout_window_t *sdlgui_window_find(SDL_WindowID id);
int sdlgui_window_set_current(layout_window_t *w);
layout_t *sdlgui_window_root(layout_window_t *w);
layout_window_t *layout_get_window(const void *node);
/* 仅关闭附加窗口，主窗口退出仍由应用调用 sdlgui_quit()。 */
void sdlgui_window_close(layout_window_t *w);
int sdlgui_is_embedded(void);

int sdlgui_create_window(const char *title,int width,int height);
int sdlgui_attach_renderer(SDL_Window *w,SDL_Renderer *r);
int sdlgui_init_fonts(void);
int sdlgui_init_theme(const char *theme);
int sdlgui_set_window_icon(const char *iconpath);

/* 独立的主题加载入口：theme.toml 映射 -> 加载主题配置 -> 应用切片和配色设置。
 * sdlgui_init_theme() 已执行此步骤。仅当需要重新加载外部配置时单独调用。 */
void sdlgui_theme_init(const char *theme);
/* 按 sdlgui_theme_init() 的搜索路径和映射规则查找主题主配置，返回 malloc 路径。
 * theme 为 NULL 或空串时按 theme.toml 的 default 查找；找不到返回 NULL。
 * 只定位文件，不加载主题。 */
char *sdlgui_theme_find_config(const char *theme);
void sdlgui_quit(void);

/* 在 UI 线程调用。消息写入 stdout，并在窗口底部短暂显示。
 * 普通消息原样输出；格式化消息使用 printf 的格式串和参数。 */
void sdlgui_message(const char *text);
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf,1,2)))
#endif
void sdlgui_message_fmt(const char *format,...);

void sdlgui_set_window(SDL_Window *w);
SDL_Window *sdlgui_get_window(void);
void sdlgui_set_renderer(SDL_Renderer *r);
SDL_Renderer *sdlgui_get_renderer(void);

/* 设置窗口最小尺寸（逻辑点）。Android 上窗口由系统全屏管理，此函数不起作用。
 * 传 0 表示该方向不限制。 */
void sdlgui_set_min_window_size(int width,int height);

/* Android：按 files 清单（APK assets 里的相对路径，NULL 结尾，通常由
 * tools/gen_android_assets.py 在构建时生成）把资源解压到应用内部存储的
 * android-assets/<asset_root> 下，返回这个目录的绝对路径（调用方用 SDL_free
 * 释放）；其他平台直接返回 NULL。解压后的路径可以给 confc/IMG_Load 等只认
 * 文件系统的接口用，典型用法是解压后设置 SDLGUI_THEME_PATH。 */
char *sdlgui_prepare_assets(const char *asset_root,const char *const *files);

void sdlgui_set_mouse_pos(float x,float y);
float sdlgui_get_mouse_x(void);
float sdlgui_get_mouse_y(void);
void sdlgui_window_cursor(SDL_Cursor *cursor);

/* 滚轮/触摸板滚动增量，正方向与 SDL_MouseWheelEvent 一致；
 * 累积到下一次 layout_root_update() 时由鼠标下的可滑动列表消费。 */
void sdlgui_set_mouse_wheel(float x,float y);
float sdlgui_get_mouse_wheel_x(void);
float sdlgui_get_mouse_wheel_y(void);
#define sdlgui_get_mouse_wheel sdlgui_get_mouse_wheel_y
void sdlgui_consume_wheel(void);

/* 五个鼠标按键状态：1=按下，0=未按下（左 中 右 侧键X1 侧键X2） */
void sdlgui_set_mouse_button(int left,int mid,int right,int x1,int x2);
int sdlgui_get_mouse_left(void);
int sdlgui_get_mouse_mid(void);
int sdlgui_get_mouse_right(void);
int sdlgui_get_mouse_x1(void);
int sdlgui_get_mouse_x2(void);

/* 为当前窗口注册 SDL_EVENT_DROP_* 回调，传 NULL 取消。事件和数据仅在回调期间借用。 */
#define SDLGUI_HAS_DROP_CALLBACK 1
void sdlgui_set_drop_callback(void (*callback)(const SDL_Event *event,void *data),void *data);

/* 处理一个 SDL 事件；返回 0 表示应用应退出，1 表示继续。
 * SDL_PollEvent 仍由调用方主循环负责。 */
int sdlgui_handle_event(const SDL_Event *event);
/* 在宿主绘制场景后更新并叠加 UI，不清屏、不提交帧。 */
void sdlgui_render_overlay(void);
/* 等比居中放入逻辑区域，尺寸无效时返回空矩形。 */
SDL_FRect sdlgui_fit_rect(SDL_FRect bounds,int width,int height);
/* 将逻辑坐标映射到源像素，留白区域返回 0。 */
int sdlgui_rect_pixel(SDL_FRect rect,int width,int height,float x,float y,int *px,int *py);

/* 依次更新并呈现所有独立窗口，帧末回收已请求关闭的附加窗口。 */
void sdlgui_render_frame(void);
/* macOS 拖动窗口边缘时的 live resize 事件 watch。 */
void sdlgui_enable_live_resize(void);
void sdlgui_disable_live_resize(void);


/* 逻辑坐标（窗口点）到物理像素的比例：普通屏幕为 1.0，Retina 为 2.0。
 * 布局和绘制都用逻辑坐标，字体在内部按这个比例栅格化，保证高分屏清晰。 */
float sdlgui_get_scale(void);

/* 逻辑窗口尺寸（布局坐标）：自绘标题栏占用的高度不计入内容区。Android 等于像素尺寸
 * 除以屏幕密度。嵌入模式下使用宿主渲染器的当前视口尺寸。 */
void sdlgui_get_logical_size(int *width,int *height);
void sdlgui_sync_render_geometry(void);

/* 窗口上下文 layout_window_t 定义在 layout.h，内部运行状态不对外公开。 */
extern layout_window_t *sdlgui_current;

#endif

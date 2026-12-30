#!/bin/sh
set -eu
unset SDLGUI_APP_NAME

# 在临时目录模拟安装前缀、同名命令和应用包，不依赖宿主机安装的翻译。
root=$(mktemp -d "$(pwd -P)/build/locale-test.XXXXXX")
trap 'rm -rf "$root"' EXIT
mkdir "$root/bin"
cp build/locale-check "$root/bin/check"
cp build/locale-default-check "$root/bin/default-check"
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software
HOME="$root" SDLGUI_APP_NAME=app-override build/app-check
cd "$root"
touch bin/locale
bin/check "$root/bin/global"

# C/POSIX 语言环境禁用 gettext，选择本机已有的其他语言运行翻译测试。
lang=$(locale -a | grep -ivE '^(C|POSIX)([.@].*)?$' | head -n 1)
if [ -z "$lang" ] || ! command -v msgfmt >/dev/null; then
    echo "跳过翻译优先级测试：需要 msgfmt 和非 C 语言环境"
    exit 0
fi
export LC_ALL="$lang" LANGUAGE=zz
catalog(){
    dir="$1/zz/LC_MESSAGES"
    mkdir -p "$dir"
    printf 'msgid ""\nmsgstr "Content-Type: text/plain; charset=UTF-8\\n"\n\nmsgid "Test"\nmsgstr "%s"\n' "$2" |
        msgfmt -o "$dir/${3:-sdlgui-locale-test}.mo" -
}

catalog Resources/locale resources
bin/check "$root/bin/../Resources/locale" resources
catalog locale parent
bin/check "$root/bin/../locale" parent
rm bin/locale
catalog bin/locale local
mkdir bin/global
bin/check "$root/bin/locale" local
catalog bin/global system
bin/check "$root/bin/global" system
# 全局目录仍有默认域名翻译，显式域名应继续查找本地翻译。
catalog bin/locale explicit sdlgui-other
bin/check "$root/bin/locale" explicit sdlgui-other
mv bin/global/zz bin/global/yy
bin/check "$root/bin/locale" local
catalog bin/sdlgui-locale-test/locale application
bin/check "$root/bin/sdlgui-locale-test/locale" application

# 模拟开发构建和已安装版本同时存在，运行目录与可执行文件目录不同。
if [ "${1:-DEBUG}" = DEBUG ]; then
    export HOME="$root"
    catalog .local/share/locale installed sdlgui-debug-test
    catalog bin/locale development sdlgui-debug-test
    bin/default-check "$root/bin/locale" development sdlgui-debug-test
fi

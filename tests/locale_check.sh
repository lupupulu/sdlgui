#!/bin/sh
set -eu

# 模拟安装目录，避免改变实际构建目录中已有的翻译文件。
root=$(mktemp -d "$(pwd -P)/build/locale-test.XXXXXX")
trap 'rm -rf "$root"' EXIT
mkdir "$root/bin"
cp build/locale-check "$root/bin/check"
touch "$root/bin/locale"
"$root/bin/check"
mkdir -p "$root/Resources/locale"
"$root/bin/check" "$root/bin/../Resources/locale"
mkdir "$root/locale"
"$root/bin/check" "$root/bin/../locale"
rm "$root/bin/locale"
mkdir "$root/bin/locale"
"$root/bin/check" "$root/bin/locale"

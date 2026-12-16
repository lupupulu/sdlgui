#!/bin/sh
# 用当前源码树生成 Arch Linux 包，输出到 build/archlinux/。
set -eu

root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"

if ! command -v makepkg >/dev/null 2>&1; then
    echo "package: 未找到 makepkg，请先安装 base-devel" >&2
    exit 1
fi

work="$root/build/archlinux"
rm -rf "$work"
mkdir -p "$work"

cds_tag=${1:-v0.4.1}
cds_repo="$root/src/CDS"
if [ ! -d "$cds_repo/.git" ]; then
    echo "package: 缺少 src/CDS，请先执行 make prepare-cds" >&2
    exit 1
fi

python=${PYTHON:-python3}
version=""
if git -C "$root" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    exact=$(git -C "$root" describe --tags --exact-match 2>/dev/null) || exact=""
    if [ -n "$exact" ]; then
        version=${exact#v}
        if [ -n "$(git -C "$root" status --porcelain --untracked-files=no)" ]; then
            version="$version.dirty"
        fi
    else
        version=$(git -C "$root" describe --long --tags --abbrev=7 --dirty 2>/dev/null |
            sed 's/^v//;s/\([^-]*-g\)/r\1/;s/-/./g') || version=""
    fi
fi
if [ -z "$version" ]; then
    version=0.0.3
fi
if [ -n "${PKGVER:-}" ]; then
    version=$PKGVER
fi

# 从当前工作区生成源码包，保留已修改但尚未提交的文件内容。
mkdir -p "$work/stage/sdlgui"
if git -C "$root" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    git -C "$root" ls-files > "$work/files.txt"
    tar -C "$root" -cf - -T "$work/files.txt" | tar -C "$work/stage/sdlgui" -xf -
else
    tar -C "$root" --exclude=./.git --exclude=./build --exclude=./src/CDS \
        --exclude=./AGENTS.md -cf - . | tar -C "$work/stage/sdlgui" -xf -
fi
tar -C "$work/stage" -czf "$work/sdlgui.tar.gz" sdlgui
rm -rf "$work/stage" "$work/files.txt"

sha256=$(sha256sum "$work/sdlgui.tar.gz" | awk '{print $1}')
cds_source="cds::git+file://$cds_repo#tag=$cds_tag"

"$python" - "$root/assets/PKGBUILD" "$work/PKGBUILD" "$version" "$sha256" "$cds_source" <<'PY'
import re
import sys

source, target, version, sha256, cds_source = sys.argv[1:6]
text = open(source, encoding="utf-8").read()
text = re.sub(r"^pkgver=.*$", f"pkgver={version}", text, count=1, flags=re.M)
text = re.sub(r"\npkgver\(\)\s*\{\n.*?\n\}\n", "\n", text, count=1, flags=re.S)
text = re.sub(
    r"source=\([^)]*\)\n",
    f'source=("sdlgui.tar.gz"\n        "{cds_source}")\n',
    text,
    count=1,
    flags=re.S,
)
text = re.sub(
    r"sha256sums=\([^)]*\)\n",
    f"sha256sums=('{sha256}' 'SKIP')\n",
    text,
    count=1,
    flags=re.S,
)
with open(target, "w", encoding="utf-8") as out:
    out.write(text)
PY

cd "$work"
PKGDEST="$work" makepkg -f --noconfirm

for package in "$work"/sdlgui-*.pkg.tar.*; do
    [ -f "$package" ] || continue
    case "$package" in
        *-debug-*) continue ;;
    esac
    echo "Arch 包已生成：${package#$root/}"
done

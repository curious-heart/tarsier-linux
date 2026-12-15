#!/bin/sh
# qmake 在构建目录调用。仅部署列出的运行文件，不能递归复制源码中的运行数据。
set -eu
src=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
mkdir -p -- "$1"
cd -- "$1"
if [ "$(pwd -P)" = "$src" ]; then
    echo "请在源码目录外构建 Tarsier，避免改写默认配置。" >&2
    exit 1
fi

sdk=pzm/sdk_4.4.1
mkdir -p data "$sdk/ComApi/x64" pzm/tpl_path pzm/img_path tarsier_log/pzm_sdk_log \
         captures work_dir/PZM4343Z work_dir/PZM3543Z

# 先写同目录临时文件，避免中断时留下不完整的配置或覆盖正在加载的库。
tmp=
trap 'if [ -n "$tmp" ]; then rm -f -- "$tmp"; fi' EXIT
for file in data/base.xml data/settingCfg.ini "$sdk/PCConfig.ini"; do
    if [ ! -e "$file" ] && [ ! -L "$file" ]; then
        tmp=$(mktemp "$file.XXXXXX")
        cp -- "$src/$file" "$tmp"
        ln -T -- "$tmp" "$file"
        rm -f -- "$tmp"
        tmp=
    fi
    if [ ! -f "$file" ] || [ ! -r "$file" ]; then
        echo "运行配置不可读，请检查 $(pwd)/$file" >&2
        exit 1
    fi
done

lib="$sdk/ComApi/x64/libComApi.so.1"
if ! cmp -s -- "$src/$lib" "$lib"; then
    tmp=$(mktemp "$lib.XXXXXX")
    install -m 644 -- "$src/$lib" "$tmp"
    mv -fT -- "$tmp" "$lib"
    tmp=
fi

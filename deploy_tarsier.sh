#!/bin/bash
set -euo pipefail
shopt -s dotglob nullglob globstar

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

if [[ $# != 1 || -z $1 ]]; then
    printf '用法  %s <空的目标目录>\n' "${0##*/}" >&2
    exit 2
fi
[[ $(uname -s) == Linux && $(uname -m) == x86_64 ]] || fail '请在 Linux x86_64 上构建。'
root=$(cd -- "$(dirname -- "$0")" && pwd -P)
mkdir -p -- "$1"
destination=$(cd -- "$1" && pwd -P)
entries=("$destination"/*)
[[ ${#entries[@]} == 0 ]] || fail "目标目录必须为空。$destination"

qmake=${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}/bin/qmake
[[ -x $qmake && $("$qmake" -query QT_VERSION) == 5.15.2 ]] ||
    fail '请将 TARSIER_QT_ROOT 设为 Qt 5.15.2 GCC 64bit 的安装目录。'
qmake=$(realpath -s -- "$qmake")
qt_lib=$(realpath -e -- "$("$qmake" -query QT_INSTALL_LIBS)")
qt_plugins=$("$qmake" -query QT_INSTALL_PLUGINS)
qt_qml=$("$qmake" -query QT_INSTALL_QML)

stage="$destination/.tarsier-deploy"
mkdir -- "$stage"
trap 'rm -rf -- "$stage"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
release="$stage/tarsier_release"
sdk="$release/pzm/sdk_4.4.1/ComApi/x64/libComApi.so.1"
mkdir -- "$stage/app-build"
printf '%s\n' '正在构建 Tarsier Release。'
(
    cd -- "$stage/app-build" &&
    "$qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=release CONFIG-=debug \
        CONFIG+=no_qt_rpath DESTDIR=../tarsier_release &&
    make -j"$(nproc)"
) >"$stage/build.log" 2>&1 || {
    cat -- "$stage/build.log" >&2
    fail 'Release 构建失败。'
}
[[ -x $release/tarsier && -r $sdk ]] || fail 'Release 输出缺少程序或 PZM SDK。'

printf '%s\n' '正在收集 Qt 库、桌面插件和虚拟键盘资源。'
(
    cd -- "$qt_plugins"
    plugins=(
        platforms/libqxcb.so platforms/libqoffscreen.so
        imageformats/libqtiff.so imageformats/libqsvg.so
        platforminputcontexts/libqtvirtualkeyboardplugin.so
        xcbglintegrations/*.so virtualkeyboard/*.so audio/*.so
    )
    for plugin in "${plugins[@]}"; do
        install -D -m 755 -- "$plugin" "$release/plugins/$plugin"
    done
)

qml_modules=(
    QtQml QtQuick.2 QtQuick/Window.2 QtQuick/Layouts QtQuick/VirtualKeyboard
    QtGraphicalEffects QtMultimedia Qt/labs/folderlistmodel
)
mkdir -p -- "$release/qml" "$release/lib"
tar -ch --exclude='*.debug' --exclude=designer -C "$qt_qml" -f - "${qml_modules[@]}" |
    tar -x -C "$release/qml" -f -

dependencies() {
    local object=$1 library_path=$2 report
    report=$(LC_ALL=C LD_LIBRARY_PATH="$library_path" ldd "$object" 2>&1) ||
        fail "$(printf '无法检查依赖。%s\n%s' "$object" "$report")"
    [[ $report != *'not found'* ]] || fail "$(printf '存在未解析的依赖。%s\n%s' "$object" "$report")"
    awk -F ' => ' 'NF == 2 && $2 ~ /^\// {
        sub(/^[[:space:]]+/, "", $1)
        sub(/[[:space:]]+\(0x[0-9a-fA-F]+\)$/, "", $2)
        print $1 "\t" $2
    }' <<<"$report"
}

# ldd 同时列出间接依赖。按 SONAME 复制 Qt 安装目录中的库，包括 ICU。
objects=("$release/tarsier" "$sdk" "$release"/plugins/**/*.so "$release"/qml/**/*.so)
for object in "${objects[@]}"; do
    report=$(dependencies "$object" "$qt_lib")
    while IFS=$'\t' read -r soname path; do
        [[ -n $path ]] || continue
        library=$(realpath -e -- "$path")
        if [[ $library == "$qt_lib/"* && ! -e $release/lib/$soname ]]; then
            install -m 755 -- "$library" "$release/lib/$soname"
        fi
    done <<<"$report"
done

for object in "${objects[@]}"; do
    report=$(dependencies "$object" "$release/lib")
    while IFS=$'\t' read -r soname path; do
        [[ -n $path ]] || continue
        library=$(realpath -e -- "$path")
        if [[ $library == "$qt_lib/"* || ( $soname == libQt5* && $library != "$release/lib/"* ) ]]; then
            fail "打包后仍从包外加载 Qt 依赖。$object → $library"
        fi
    done <<<"$report"
done

cat >"$release/qt.conf" <<'EOF'
[Paths]
Prefix=.
Libraries=lib
Plugins=plugins
Qml2Imports=qml
EOF
cat >"$release/run_tarsier.sh" <<'EOF'
#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
export LD_LIBRARY_PATH="$root/lib"
export QT_PLUGIN_PATH="$root/plugins"
export QML2_IMPORT_PATH="$root/qml"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-xcb}"
exec "$root/tarsier" "$@"
EOF
chmod +x -- "$release/run_tarsier.sh"

tar -czf "$stage/tarsier_release.tar.gz" -C "$stage" tarsier_release
entries=("$destination"/*)
[[ ${#entries[@]} == 1 && ${entries[0]} == "$stage" ]] ||
    fail "打包期间目标目录新增了其他内容。$destination"
mv -nT -- "$release" "$destination/tarsier_release"
[[ ! -e $release ]] || fail '无法发布运行目录，目标已存在。'
mv -nT -- "$stage/tarsier_release.tar.gz" "$destination/tarsier_release.tar.gz"
[[ ! -e $stage/tarsier_release.tar.gz ]] || fail '无法发布压缩包，目标已存在。'
printf '运行目录  %s/tarsier_release\n压缩包    %s/tarsier_release.tar.gz\n' "$destination" "$destination"

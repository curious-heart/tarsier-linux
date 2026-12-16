#!/bin/bash
# 仅运行隔离副本。缺少 bwrap 或无法创建命名空间时直接失败。
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
qt="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}"
test "$("$qt/bin/qmake" -query QT_VERSION)" = 5.15.2
stage=${1:-stage5}
case "$stage" in stage5|stage7|stage8|demo2.[1-8]) ;; *) exit 2 ;; esac
out="$root/build/$stage/full"
mkdir -p "$out/startup"
cd "$out/startup"
"$qt/bin/qmake" "$root/tests/startup/startup.pro" -spec linux-g++ CONFIG+=debug
make -j4
tmp=$(mktemp -d "$PWD/run.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/data"
cp "$out/tarsier/tarsier" libstartupcheck.so "$tmp/"
cp "$root/tarsier/data/"{base.xml,settingCfg.ini} "$tmp/data/"
sed -i 's/^IP_Addr=.*/IP_Addr=127.0.0.1/' "$tmp/data/settingCfg.ini"

run_case() {
    local scenario=$1
    local input=()
    if [[ $scenario == restart ]]; then input=(--setenv QT_IM_MODULE compose); fi
    timeout 25 bwrap --unshare-all --die-with-parent --clearenv \
        --ro-bind /usr /usr --symlink usr/lib64 /lib64 --symlink usr/lib /lib \
        --ro-bind /etc/fonts /etc/fonts --ro-bind "$qt" "$qt" \
        --proc /proc --dev /dev --tmpfs /tmp --bind "$tmp" /tmp/demo --chdir /tmp \
        --setenv HOME /tmp --setenv LANG C.UTF-8 --setenv QT_QPA_PLATFORM offscreen \
        --setenv QT_QUICK_BACKEND software --setenv STARTUP_CASE "$scenario" \
        --setenv LD_PRELOAD /tmp/demo/libstartupcheck.so "${input[@]}" \
        /tmp/demo/tarsier
    test -f "$tmp/passed-$scenario"
    echo "PASS $scenario"
}
run_case initial
run_case restart
sed -i 's/^hvCtrlIntfName=.*/hvCtrlIntfName=COM3/' "$tmp/data/settingCfg.ini"
run_case missing
printf '<invalid>' > "$tmp/data/base.xml"
run_case broken

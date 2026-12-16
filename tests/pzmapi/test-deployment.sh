#!/bin/bash
# 在独立目录验证正式 qmake 构建。只启动加载测试，不运行 Tarsier。
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
qmake="${TARSIER_QT_ROOT:-$HOME/Qt/5.15.2/gcc_64}/bin/qmake"
test "$("$qmake" -query QT_VERSION)" = 5.15.2
mkdir -p "$root/build"
scratch=$(mktemp -d "$root/build/deployment.XXXXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
mkdir "$scratch/app" "$scratch/test"
cd "$scratch/app"
"$qmake" "$root/tarsier/tarsier.pro" -spec linux-g++ CONFIG+=debug DESTDIR=bin
make -j4
test -x bin/tarsier
sdk=pzm/sdk_4.4.1
lib=$sdk/ComApi/x64/libComApi.so.1
configs=(data/base.xml data/settingCfg.ini "$sdk/PCConfig.ini")
for file in "${configs[@]}" "$lib"; do
    cmp "$root/tarsier/$file" "bin/$file"
done
for dir in data captures pzm/img_path pzm/tpl_path tarsier_log/pzm_sdk_log work_dir/PZM{3543,4343}Z; do
    test -d "bin/$dir" && test -w "bin/$dir" || exit 1
done

# 仅改动临时副本。保存配置和恢复记录，模拟采集文件和校正模板。
(
    cd bin
    for file in "${configs[@]}" data/.exposure-pending captures/example.aof pzm/tpl_path/gain.tpl; do
        echo "test-$file" >>"$file"
        sha256sum "$file" >>../before
    done
    printf 'outdated' >"$lib"
)
stamp=$(stat -c %y bin/tarsier)
make -j4
test "$stamp" = "$(stat -c %y bin/tarsier)"
cmp "$root/tarsier/$lib" "bin/$lib"
(cd bin && sha256sum -c ../before)
mv bin/data/base.xml "$scratch/custom.xml"
make deploy-runtime
cmp "$root/tarsier/data/base.xml" bin/data/base.xml
mv "$scratch/custom.xml" bin/data/base.xml
make clean
make -j4
(cd bin && sha256sum -c ../before)
cmp "$root/tarsier/$lib" "bin/$lib"

cd "$scratch/test"
"$qmake" "$root/tests/pzmapi/pzmapi.pro" -spec linux-g++ CONFIG+=debug
make -j4
cp tst_pzmapi ../app/bin/
TARSIER_TEST_DEPLOYED=1 ../app/bin/tst_pzmapi

#!/usr/bin/env bash
set -euo pipefail

sdk=$1
stage=$2
output=$3
content_id=$4
sample="$sdk/samples/font"
mkdir -p "$stage"/{sce_sys/about,sce_module,assets/fonts}
cp assets/icon0.png "$stage/sce_sys/icon0.png"
cp "$sample/sce_sys/about/right.sprx" "$stage/sce_sys/about/"
cp "$sample"/sce_module/{libc,libSceFios2}.prx "$stage/sce_module/"
cp "$sample"/assets/fonts/{Gontserrat-Regular.ttf,OFL.txt} "$stage/assets/fonts/"

export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
export DOTNET_BUNDLE_EXTRACT_BASE_DIR="$output/ps4/dotnet"
tool="$sdk/bin/linux/PkgTool.Core"
cd "$stage"
sfo=sce_sys/param.sfo
"$tool" sfo_new "$sfo"

entry() {
    "$tool" sfo_setentry "$sfo" "$1" --type "$2" --maxsize "$3" --value "$4"
}
entry APP_TYPE Integer 4 1
entry APP_VER Utf8 8 '01.09'
entry ATTRIBUTE Integer 4 0
# gde = mini app: runs alongside an open game. gd (game) makes the PS4 close it first.
entry CATEGORY Utf8 4 gde
entry CONTENT_ID Utf8 48 "$content_id"
entry DOWNLOAD_DATA_SIZE Integer 4 0
entry SYSTEM_VER Integer 4 0
entry TITLE Utf8 128 'PS4 Gallery'
entry TITLE_ID Utf8 12 BREW04504
entry VERSION Utf8 8 '01.09'

"$sdk/bin/linux/create-gp4" -out pkg.gp4 --content-id="$content_id" \
    --files "eboot.bin sce_sys/param.sfo sce_sys/icon0.png sce_sys/about/right.sprx sce_module/libc.prx sce_module/libSceFios2.prx assets/fonts/Gontserrat-Regular.ttf assets/fonts/OFL.txt"
"$tool" pkg_build pkg.gp4 "$output"

#!/bin/sh
# 진짜 뇌에 필요한 자료를 받아서 data/ 아래에 준비한다. 한 번만 돌리면 된다(약 126MB를 받는다). 파이썬은 쓰지 않는다.
#   sh tools/brain_data.sh              (make brain-data)
#   sh tools/brain_data.sh --from-raw   (make brain-data-raw) 배선도 원본(parquet, 100MB 더)에서 파이썬으로 다시 만든다. 재현용
#   sh tools/brain_data.sh --venv       재현과 문서용 파이썬 도구(brain_convert.py, brain_shuffle.py, brain_fig.py)가 쓰는
#                                       환경 data/venv(numpy, pyarrow)만 만든다. 게임에는 필요 없다
# 하는 일
#   1. 뉴런 집단과 위치를 만드는 C 도구(tools/brain_groups.c)를 빌드한다
#   2. 원본 표 두 개를 원래 주소에서 data/raw/ 에 받는다: 뉴런 목록(Completeness_783.csv, 3MB), 세포 유형 표(annotations.tsv, 32MB)
#   3. C 도구가 그 둘로 data/brain_groups.txt(뉴런 집단)와 data/brain_map.bin(뉴런 위치)을 만든다
#   4. data/brain.bin(배선, 91MB)을 이 저장소의 Release에서 받고 sha256을 맞춰 본다. 맞지 않으면 지우고 실패한다.
#      이미 맞는 파일이 있으면 다시 받지 않는다. 이 파일은 tools/brain_convert.py로 원본(parquet)에서 바꾼 것이다
# 환경 변수
#   BRAIN_BIN_URL   brain.bin을 받을 주소(기본은 Release). file:// 주소도 된다
#   SSP_BUILD       C 도구를 빌드할 폴더(기본 build/release)
# 배선 파일을 맨 나중에 넣으므로 data/brain.bin이 있으면 나머지도 다 있다. data/ 는 저장소에 올리지 않는다.
set -e
cd "$(dirname "$0")/.."

BIN_URL=${BRAIN_BIN_URL:-https://github.com/2026SuperSyp/2026_sysprog/releases/download/brain-v783/brain.bin}
BIN_SHA256=02cefff9d788c653bbf6a135722238ee1e606a175134a845534788b294e74324
B=${SSP_BUILD:-build/release}
TOOL=$B/brain_groups
RAW=data/raw

sha() { sha256sum "$1" | cut -d ' ' -f 1; }

fetch() {   # fetch <파일 이름> <주소>
    if [ ! -s "$RAW/$1" ]; then
        echo "받는 중: $1"
        curl -fsSL -o "$RAW/$1.part" "$2" || { rm -f "$RAW/$1.part"; echo "받지 못했습니다: $2" >&2; exit 1; }
        mv "$RAW/$1.part" "$RAW/$1"
    fi
}

# 재현과 문서용 파이썬 도구에만 쓰는 환경. 시스템에는 아무것도 깔지 않는다
venv() {
    PY=data/venv/bin/python
    if [ ! -x "$PY" ]; then
        mkdir -p data
        python3 -m venv --without-pip data/venv
        curl -fsSL -o data/get-pip.py https://bootstrap.pypa.io/get-pip.py
        "$PY" data/get-pip.py -q
    fi
    "$PY" -c "import pyarrow, numpy" 2>/dev/null || "$PY" -m pip install -q pyarrow numpy
}
if [ "$1" = --venv ]; then venv; exit 0; fi

# 1. C 도구
make -s --no-print-directory MODE="$(basename "$B")" "$TOOL"

# 2. 원본 표
mkdir -p "$RAW"
SHIU=https://raw.githubusercontent.com/philshiu/Drosophila_brain_model/main
fetch Completeness_783.csv "$SHIU/Completeness_783.csv"
fetch annotations.tsv "https://raw.githubusercontent.com/flyconnectome/flywire_annotations/main/supplemental_files/Supplemental_file1_neuron_annotations.tsv"

if [ "$1" = --from-raw ]; then
    # 재현용: 배선도 원본에서 만든다. brain_convert.py가 brain.bin을 쓰고, 집단과 위치는 같은 C 도구를 불러 만든다
    fetch Connectivity_783.parquet "$SHIU/Connectivity_783.parquet"
    venv
    SSP_BUILD=$B "$PY" tools/brain_convert.py "$RAW" data
    if [ "$(sha data/brain.bin)" = "$BIN_SHA256" ]; then
        echo "data/brain.bin 이 Release의 파일과 같습니다(sha256 $BIN_SHA256)"
    else
        echo "주의: data/brain.bin 이 Release의 파일과 다릅니다(sha256 $(sha data/brain.bin))"
    fi
else
    # 3. 뉴런 집단과 위치
    "$TOOL" "$RAW" data
    # 4. 배선
    if [ -f data/brain.bin ] && [ "$(sha data/brain.bin)" = "$BIN_SHA256" ]; then
        echo "data/brain.bin 은 이미 받아 두었습니다(sha256 맞음)"
    else
        [ -f data/brain.bin ] && echo "data/brain.bin 이 받을 파일과 다릅니다(옛 파일이거나 덜 받은 파일). 새로 받습니다"
        echo "받는 중: brain.bin (91MB)"
        curl -fsSL -o data/brain.bin.part "$BIN_URL" || { rm -f data/brain.bin.part; echo "받지 못했습니다: $BIN_URL" >&2; exit 1; }
        got=$(sha data/brain.bin.part)
        if [ "$got" != "$BIN_SHA256" ]; then
            rm -f data/brain.bin.part
            echo "받은 brain.bin 의 sha256 이 맞지 않아 지웠습니다(받은 값 $got, 맞는 값 $BIN_SHA256). 주소: $BIN_URL" >&2
            exit 1
        fi
        mv data/brain.bin.part data/brain.bin
    fi
fi
ls -l data/brain.bin data/brain_groups.txt data/brain_map.bin

#!/usr/bin/env bash
# clang-tidy 로 모든 번역 단위를 동시에 검사한다: scripts/tidy.sh <compile_commands.json 이 있는 빌드 폴더>
set -u
cd "$(dirname "$0")/.."
tidy=${CLANG_TIDY:-clang-tidy}
fail=0
find src tools -name '*.cpp' -print0 | xargs -0 -P "${JOBS:-12}" -I{} "$tidy" -p "$1" --quiet {} 2>/dev/null || fail=1
[ $fail = 0 ] && echo "clang-tidy: clean"
exit $fail

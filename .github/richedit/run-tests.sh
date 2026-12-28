#!/bin/bash
# Usage: run-tests.sh <build dir> <work dir>
# Runs the riched20 tests against the freshly built DLL inside an installed Wine, both architectures in parallel.
set -u
build=$(realpath "$1"); mkdir -p "$2"; work=$(realpath "$2"); here=$(dirname "$(realpath "$0")")
export WINEDLLOVERRIDES="mscoree,mshtml=;riched20=n" LC_ALL=C.UTF-8

run_arch()
{
    local arch=$1 dir=$2 t log rc=0 attempt
    export WINEPREFIX=$work/prefix-$arch
    WINEDEBUG=-all timeout 180 xvfb-run -a wineboot -i >/dev/null 2>&1
    [ -d "$WINEPREFIX/drive_c/windows/$dir" ] || { echo "$arch: no prefix"; return 1; }
    python3 "$here/export-dll.py" "$build/dlls/riched20/$arch-windows/riched20.dll" "$WINEPREFIX/drive_c/windows/$dir/riched20.dll" || return 1
    cd "$WINEPREFIX"
    for t in editor richole txtsrv; do
        for attempt in 1 2; do # these tests use real windows, so allow one retry
            log=$work/$arch-$t-$attempt.log
            WINEDEBUG=+loaddll timeout 240 xvfb-run -a wine "$build/dlls/riched20/tests/$arch-windows/riched20_test.exe" $t >"$log" 2>&1
            if [ $? -eq 0 ] && grep -aq 'tests executed' "$log" && grep -aqi 'riched20\.dll.*: native' "$log"; then
                echo "PASS $arch $t (attempt $attempt): $(grep -a 'tests executed' "$log")"; continue 2
            fi
            echo "FAIL $arch $t (attempt $attempt)"; grep -a 'Test failed\|succeeded inside todo\|Unhandled\|riched20\.dll' "$log" | head -40
        done
        rc=1
    done
    WINEDEBUG=-all timeout 20 wineserver -k
    return $rc
}

run_arch i386 syswow64 & a=$!
run_arch x86_64 system32 & b=$!
ret=0; wait $a || ret=1; wait $b || ret=1
exit $ret

#!/bin/bash
# Usage: run-tests.sh <build dir> <work dir>
# Runs the riched20 tests against the freshly built DLL inside an installed Wine, both architectures in parallel.
#
# Each architecture uses a single X display from creating the prefix to the last test, and Wine is shut down between
# the steps. Otherwise a test can join a session whose explorer.exe is stuck on a display that no longer exists, and
# hangs when it creates its first window.
set -u

stop_wine()
{
    WINEDEBUG=-all timeout 20 wineserver -k
    WINEDEBUG=-all timeout 20 wineserver -w
}

run_arch()
{
    local arch=$1 dir=$2 t log rc=0 attempt status
    export WINEPREFIX=$work/prefix-$arch
    WINEDEBUG=-all timeout 120 wineboot -i >/dev/null 2>&1
    stop_wine
    [ -d "$WINEPREFIX/drive_c/windows/$dir" ] || { echo "$arch: no prefix"; return 1; }
    python3 "$here/export-dll.py" "$build/dlls/riched20/$arch-windows/riched20.dll" "$WINEPREFIX/drive_c/windows/$dir/riched20.dll" || return 1
    cd "$WINEPREFIX" || return 1
    for t in editor richole txtsrv; do
        for attempt in 1 2; do # these tests use real windows, so allow one retry
            log=$work/$arch-$t-$attempt.log
            WINEDEBUG=+loaddll timeout 90 wine "$build/dlls/riched20/tests/$arch-windows/riched20_test.exe" $t >"$log" 2>&1
            status=$?
            stop_wine
            if [ $status -eq 0 ] && grep -aq 'tests executed' "$log" && grep -aqi 'riched20\.dll.*: native' "$log"; then
                echo "PASS $arch $t (attempt $attempt): $(grep -a 'tests executed' "$log")"; continue 2
            fi
            echo "FAIL $arch $t (attempt $attempt): exit status $status (124 is a timeout)"
            grep -a 'Test failed\|succeeded inside todo\|Unhandled' "$log" | head -40
            echo "last lines of the log:"; tail -5 "$log"
        done
        rc=1
    done
    return $rc
}

build=$(realpath "$1"); mkdir -p "$2"; work=$(realpath "$2"); here=$(dirname "$(realpath "$0")")
export WINEDLLOVERRIDES="mscoree,mshtml=;riched20=n" LC_ALL=C.UTF-8

if [ $# -eq 4 ]; then run_arch "$3" "$4"; exit; fi # called by xvfb-run below

xvfb-run -a "$0" "$build" "$work" i386 syswow64 & a=$!
xvfb-run -a "$0" "$build" "$work" x86_64 system32 & b=$!
ret=0; wait $a || ret=1; wait $b || ret=1
exit $ret

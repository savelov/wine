#!/bin/bash
# Usage: run-tests.sh <build dir> <work dir> [arch...]
# Runs the riched20 tests against the freshly built DLL inside an installed Wine, all architectures in parallel.
# The default is i386 and x86_64.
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
    local arch=$1 dir=system32 t log rc=0 attempt status
    [ $arch = i386 ] && dir=syswow64
    export WINEPREFIX=$work/prefix-$arch
    WINEDEBUG=-all timeout 120 wineboot -i >/dev/null 2>&1
    stop_wine
    [ -d "$WINEPREFIX/drive_c/windows/$dir" ] || { echo "$arch: no prefix"; return 1; }
    python3 "$here/export-dll.py" "$build/dlls/riched20/$arch-windows/riched20.dll" "$WINEPREFIX/drive_c/windows/$dir/riched20.dll" || return 1
    cd "$WINEPREFIX" || return 1
    for t in editor richole txtsrv wordpad; do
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

build=$(realpath "$1"); mkdir -p "$2"; work=$(realpath "$2"); here=$(dirname "$(realpath "$0")"); shift 2
export WINEDLLOVERRIDES="mscoree,mshtml=;riched20=n" LC_ALL=C.UTF-8

if [ -n "${RICHEDIT_ARCH-}" ]; then run_arch "$RICHEDIT_ARCH"; exit; fi # called by xvfb-run below

[ $# -gt 0 ] || set -- i386 x86_64
pids=()
for arch in "$@"; do
    RICHEDIT_ARCH=$arch xvfb-run -a "$here/run-tests.sh" "$build" "$work" & pids+=($!)
done
ret=0; for pid in "${pids[@]}"; do wait $pid || ret=1; done
exit $ret

#!/bin/bash
# Usage: run-tests.sh <build dir> <work dir> [arch...]
# Runs the riched20 tests against the freshly built DLL inside an installed Wine, all architectures in parallel.
# The default is i386 and x86_64. RICHEDIT_DRIVERS selects the graphics drivers, the default is "x11 wayland".
#
# RICHEDIT_DLL=builtin tests the DLL that is part of the installed Wine instead of the freshly built one.
#
# mac runs on the Mac desktop. x11 runs on Xvfb. wayland runs on Weston without a screen, with neither an X server nor Xwayland.
# Each run uses a single display from creating the prefix to the last test, and Wine is shut down between
# the steps. Otherwise a test can join a session whose explorer.exe is stuck on a display that no longer exists, and
# hangs when it creates its first window.
set -u

# macOS has no timeout command; with this one the exit status is 142
type timeout >/dev/null 2>&1 || timeout() { perl -e 'alarm shift; exec @ARGV' "$@"; }

stop_wine()
{
    WINEDEBUG=-all timeout 20 wineserver -k
    WINEDEBUG=-all timeout 20 wineserver -w
}

# Wine can't read the screen on Wayland and macOS, so wordpad.c deletes this file to get a new screenshot
take_screenshots()
{
    export RICHEDIT_SCREENSHOT='C:\richedit-screenshot.png'
    local file=$WINEPREFIX/drive_c/richedit-screenshot.png dir=$WINEPREFIX/screenshots
    mkdir -p "$dir"
    (
        cd "$dir" || exit
        export XDG_PICTURES_DIR=$dir
        while sleep 0.05; do
            [ -e "$file" ] && continue
            if [ $driver = mac ]; then screencapture -x screen.png; else weston-screenshooter; fi && mv -f ./*.png "$file"
        done
    ) >"$work/screenshots-$name.log" 2>&1 &
    screenshots=$!
}

start_weston()
{
    unset DISPLAY
    export XDG_RUNTIME_DIR WAYLAND_DISPLAY=wayland-richedit
    XDG_RUNTIME_DIR=$(mktemp -d) # short, because the path of a socket is limited to 107 characters
    printf '[shell]\nbackground-color=0xff000000\npanel-position=none\n' > "$XDG_RUNTIME_DIR/weston.ini"
    # --debug allows screenshots
    weston --backend=headless --renderer=pixman --width=1280 --height=1024 --idle-time=0 --debug \
        --config="$XDG_RUNTIME_DIR/weston.ini" --socket=$WAYLAND_DISPLAY >"$work/weston-$1.log" 2>&1 &
    weston=$!
    for _ in {1..50}; do [ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] && return 0; sleep 0.2; done
    echo "Weston didn't start"; cat "$work/weston-$1.log"
    return 1
}

run_arch()
{
    local arch=$1 driver=$2 name=$1-$2 dir=system32 t log rc=0 attempt status slow=1
    [ $driver = mac ] && slow=3 # the Macs are slower
    screenshots= weston=
    unset WAYLAND_DISPLAY
    export RICHEDIT_DRIVER=$driver
    trap 'kill $screenshots $weston 2>/dev/null; wait 2>/dev/null; rm -rf "${weston:+$XDG_RUNTIME_DIR}"' EXIT
    [ $arch = i386 ] && dir=syswow64
    [ $driver = wayland ] && { start_weston $name || return 1; }
    export WINEPREFIX=$work/prefix-$name
    WINEDEBUG=-all timeout $((120 * slow)) wineboot -i >/dev/null 2>&1
    stop_wine
    [ -d "$WINEPREFIX/drive_c/windows/$dir" ] || { echo "$name: no prefix"; return 1; }
    [ $dll = builtin ] || python3 "$here/export-dll.py" "$build/dlls/riched20/$arch-windows/riched20.dll" "$WINEPREFIX/drive_c/windows/$dir/riched20.dll" || return 1
    cd "$WINEPREFIX" || return 1
    [ $driver = x11 ] || take_screenshots
    for t in ${RICHEDIT_TESTS-editor richole txtsrv wordpad}; do
        for attempt in 1 2; do # these tests use real windows, so allow one retry
            log=$work/$name-$t-$attempt.log
            WINEDEBUG=+loaddll timeout $((90 * slow)) wine "$build/dlls/riched20/tests/$arch-windows/riched20_test.exe" $t >"$log" 2>&1
            status=$?
            stop_wine
            if [ $status -eq 0 ] && grep -aq 'tests executed' "$log" && grep -aqi 'riched20\.dll.*: '$dll "$log" &&
               grep -aqi "wine$driver\.drv" "$log" && ! grep -aq nodrv_ "$log"; then
                echo "PASS $name $t (attempt $attempt): $(grep -a 'tests executed' "$log")"; continue 2
            fi
            echo "FAIL $name $t (attempt $attempt): exit status $status (124 or 142 is a timeout)"
            grep -a 'Test failed\|succeeded inside todo\|Unhandled' "$log" | head -40
            echo "last lines of the log:"; tail -5 "$log"
            [ -z "$weston" ] || tail -5 "$work/weston-$name.log"
            [ -z "$screenshots" ] || tail -5 "$work/screenshots-$name.log"
        done
        rc=1
    done
    return $rc
}

build=$(realpath "$1"); mkdir -p "$2"; work=$(realpath "$2"); here=$(dirname "$(realpath "$0")"); shift 2
dll=${RICHEDIT_DLL-native}
export WINEDLLOVERRIDES="mscoree,mshtml=;riched20=$dll" LC_ALL=C.UTF-8

if [ -n "${RICHEDIT_RUN-}" ]; then run_arch $RICHEDIT_RUN; exit; fi # called below

[ $# -gt 0 ] || set -- i386 x86_64
pids=()
for arch in "$@"; do
    for driver in ${RICHEDIT_DRIVERS-x11 wayland}; do
        display=; [ $driver = x11 ] && display='xvfb-run -a'
        RICHEDIT_RUN="$arch $driver" $display "$here/run-tests.sh" "$build" "$work" & pids+=($!)
    done
done
ret=0; for pid in "${pids[@]}"; do wait $pid || ret=1; done
exit $ret

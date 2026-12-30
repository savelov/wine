Wine with working print preview for rich text, for macOS (trial build)
======================================================================

Unofficial, not from WineHQ. Do not report problems with it to WineHQ.
Details and source code: https://github.com/savelov/wine

It is an Intel (x86-64) build and needs macOS 26 or 27. On Apple Silicon it
needs Rosetta. macOS 27 is the last version with full Rosetta support.

In Terminal, in the folder that contains this file:

    softwareupdate --install-rosetta          (Apple Silicon, once)
    xattr -dr com.apple.quarantine .          (once, if a browser downloaded it)
    export WINEPREFIX=~/wine-trial            (keeps this apart from other Wines)
    ./bin/wine wordpad                        (starts Wine's WordPad)
    ./bin/wine /path/to/program.exe           (starts another program)

The first start takes a while. To remove everything, delete this folder and
~/wine-trial.

Wine is licensed under the LGPL 2.1 or later. This package also contains
FreeType and GnuTLS, the latter with Nettle, GMP and Libtasn1 linked in. Their
licenses are in the folder "licenses". They were built from the unmodified sources
listed in licenses/SOURCES.

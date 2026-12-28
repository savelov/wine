# Wine with EM_FORMATRANGE in riched20

An **unofficial** fork of [Wine](https://www.winehq.org) that implements the rich edit messages `EM_FORMATRANGE` and
`EM_DISPLAYBAND` ([Wine bug 6254](https://bugs.winehq.org/show_bug.cgi?id=6254)). Programs use them to print and preview
rich text, for example through FastReport. In stock Wine they are stubs, so such programs draw nothing or loop forever.

> **The patch was written with an LLM (Claude).** Do not submit it, or code derived from it, to WineHQ, and do not
> report problems with this fork to WineHQ.

## Branches

- `formatrange`: Wine plus the patch, mostly in `dlls/riched20/format.c`
- `master`: unmodified copy of upstream

Once a day CI merges upstream, builds `riched20`, and runs Wine's own riched20 tests on it (32- and 64-bit). The merge is
pushed and new DLLs are published only if all of that succeeds.

## Using the DLL for one program

Download `riched20-i386.dll` (32-bit programs) or `riched20-x86_64.dll` (64-bit programs) from the
[latest release](../../releases/tag/riched20-latest), save it as `riched20.dll` next to the program's `.exe`, and tell
Wine to prefer it for that program:

    wine reg add 'HKCU\Software\Wine\AppDefaults\program.exe\DllOverrides' /v riched20 /d native,builtin /f

To undo it, delete the DLL and the registry value. The DLLs are built from current Wine sources, so use a recent Wine.

## Known limitations

- A range that starts or ends in the middle of a line draws the whole line.
- Tables and some RTF lists look different from Windows.

Wine is licensed under the LGPL 2.1 or later, and so is this patch. See `LICENSE` and `COPYING.LIB`.

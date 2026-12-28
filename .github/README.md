# Wine with EM_FORMATRANGE in riched20

An **unofficial** fork of [Wine](https://www.winehq.org) that implements the rich edit messages `EM_FORMATRANGE` and
`EM_DISPLAYBAND` ([Wine bug 6254](https://bugs.winehq.org/show_bug.cgi?id=6254)). Programs use them to print and preview
rich text, for example through FastReport. In stock Wine they are stubs, so such programs draw nothing or loop forever.

> **The patch was written with an LLM (Claude).** Do not submit it, or code derived from it, to WineHQ, and do not
> report problems with this fork to WineHQ.

## Branches

- `formatrange`: Wine plus the patch, mostly in `dlls/riched20/format.c`
- `master`: unmodified copy of upstream
- `ci-candidate`: the merge that CI is testing or tested last

Once a day CI merges upstream, builds `riched20` for 32-bit x86, 64-bit x86 and ARM64, and runs Wine's own riched20 tests
on each of them, ARM64 on a real ARM64 machine. The merge is pushed and new DLLs are published only if all of that
succeeds.

## Using the DLL for one program

Download the DLL for the program from the [latest release](../../releases/tag/riched20-latest). What counts is the type of
the program, not of the computer (`file program.exe` shows it):

| Program | DLL |
|---|---|
| 32-bit x86 (`PE32`, Intel i386) | `riched20-i386.dll` |
| 64-bit x86 (`PE32+`, x86-64) | `riched20-x86_64.dll` |
| ARM64 (`PE32+`, Aarch64) | `riched20-arm64.dll` |

x86 programs that run on an ARM64 computer through an emulator should need the x86 DLLs too, but that is untested.

Save the DLL as `riched20.dll` next to the program's `.exe`, and tell Wine to prefer it for that program:

    wine reg add 'HKCU\Software\Wine\AppDefaults\program.exe\DllOverrides' /v riched20 /d native,builtin /f

To undo it, delete the DLL and the registry value. The DLLs are built from current Wine sources, so use a recent Wine.

## Known limitations

- A range that starts or ends in the middle of a line draws the whole line.
- Tables and some RTF lists look different from Windows.

Wine is licensed under the LGPL 2.1 or later, and so is this patch. See `LICENSE` and `COPYING.LIB`.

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

Once a day CI merges upstream, builds `riched20` for 32-bit x86, 64-bit x86 and ARM64, and tests each of them, ARM64 on a
real ARM64 machine. It runs Wine's own riched20 tests, and opens a print preview in Wine's WordPad to check that all lines
are drawn once and inside the margins. Everything runs twice: with Wine's X11 driver, and with its Wayland driver on a
Wayland compositor (Weston) without any X server or Xwayland. The merge is pushed and new DLLs are published only if all
of that succeeds.

CI also runs the tests on an Intel Mac, with the x86 DLLs and Wine's Mac display driver, in a Wine built from the same
sources. Publishing doesn't wait for that. Apple Silicon isn't tested, neither with that Wine through Rosetta, because
GitHub rarely has such a Mac free, nor with the native ARM64 Wine for macOS 27, which needs an Apple developer certificate
to start.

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

## Tested programs

Tested by hand on an x86-64 PC with Wine 12.0-rc3. Only the feature that is broken in stock Wine was checked, and the
results weren't compared with Windows. Of these programs, CI only tests Wine's WordPad.

| Program | Type | Stock Wine | With this DLL |
|---|---|---|---|
| SAMO-Soft TourAgent SQLNet 5.3.1 (FastReport 2.x) | 32-bit | Reports with rich text loop forever | Contracts are previewed and printed |
| FastReport sample from [bug 51043](https://bugs.winehq.org/show_bug.cgi?id=51043) | 64-bit | Freezes | The report opens |
| [RWordPad](https://github.com/katahiromz/RWordPad) 2024-05-16 | 64-bit | Print preview is blank | Print preview shows the text |
| Wine's own WordPad | 64-bit; in CI also 32-bit and ARM64, and on an Intel Mac | Print preview is blank | Print preview shows the text |
| [Graph](https://www.padowan.dk/download/) 4.4.2 ([bug 18023](https://bugs.winehq.org/show_bug.cgi?id=18023)) | 32-bit | Labels are invisible | Labels are visible |
| Kremlin 2.21 installer ([bug 6254](https://bugs.winehq.org/show_bug.cgi?id=6254)) | 32-bit | Loops forever at the start | The welcome page opens |

## Other fixes in this fork

These are bugs in stock Wine that made printed or previewed text wrong:

- Letters kept their old spacing after zooming, and switching the zoom off didn't update the layout.
- Lines with a negative right indent, common in documents from Word, ran past the edge of the page.
- Saving as RTF swapped the left and first line indents.
- Saving as RTF lost the font family and pitch, so a font that isn't installed could get a different substitute after
  loading. Report engines that copy the text of a page could then lose its last lines.
- Saved RTF could turn bold when it was loaded into a control with a bold default font.

## Known limitations

- A range that starts or ends in the middle of a line draws the whole line.
- Tables and some RTF lists look different from Windows.
- Text can be missing when a program draws into an old-style Windows metafile (WMF). Enhanced metafiles (EMF), bitmaps
  and printers work.
- Line and page breaks can differ from Windows, for example if a font isn't installed or has a size like 9.5 pt. **Compare
  important printouts with the original document.**
- Only the programs listed above were tested, and only TourAgent in real use. On ARM64 the only program tested is Wine's
  WordPad, in CI.

Wine is licensed under the LGPL 2.1 or later, and so is this patch. See `LICENSE` and `COPYING.LIB`.

/*
 * Local test: print preview in Wine's WordPad, which draws the pages with EM_FORMATRANGE
 *
 * Copyright 2026 the savelov/wine fork (written with an LLM, not for submission to WineHQ)
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include "wine/test.h"

/* from programs/wordpad/wordpad.h */
#define ID_PREVIEW           1011
#define ID_PREVIEW_NEXTPAGE  1017
#define IDC_REBAR            2004
#define IDC_PREVIEW          2016

#define TIMEOUT 15000
#define LINES   60

struct page
{
    RECT paper;    /* white area */
    RECT text;     /* red or blue text */
    int red, blue; /* number of pixels */
    int lines;     /* rows of red text that are separated by empty rows */
};

static void add_point( RECT *rect, int x, int y )
{
    if (IsRectEmpty( rect )) SetRect( rect, x, y, x + 1, y + 1 );
    else SetRect( rect, min( rect->left, x ), min( rect->top, y ), max( rect->right, x + 1 ), max( rect->bottom, y + 1 ) );
}

static BOOL is_wayland(void)
{
    const char *driver = getenv( "RICHEDIT_DRIVER" ); /* set by run-tests.sh, Wine hides WAYLAND_DISPLAY */
    return driver && !strcmp( driver, "wayland" );
}

/* Wine's Wayland and Mac drivers can't read the windows of other processes. There run-tests.sh sets RICHEDIT_SCREENSHOT, and whenever that
 * file doesn't exist, it stores a new screenshot from the compositor in it. */
static HBITMAP load_screenshot( const char *path )
{
    DWORD start = GetTickCount();
    HBITMAP bitmap = 0;
    WCHAR pathW[MAX_PATH];
    GpBitmap *image;

    DeleteFileA( path );
    while (GetFileAttributesA( path ) == INVALID_FILE_ATTRIBUTES)
    {
        if (GetTickCount() - start > TIMEOUT) return 0;
        Sleep( 20 );
    }
    MultiByteToWideChar( CP_ACP, 0, path, -1, pathW, MAX_PATH );
    if (GdipCreateBitmapFromFile( pathW, &image )) return 0;
    GdipCreateHBITMAPFromBitmap( image, &bitmap, 0xff000000 );
    GdipDisposeImage( (GpImage *)image );
    return bitmap;
}

static DWORD *get_pixels( HDC hdc, int x, int y, int width, int height )
{
    BITMAPINFO info = {{ sizeof(info.bmiHeader), width, -height, 1, 32 }};
    DWORD *bits, *ret = malloc( width * height * sizeof(*ret) );
    HDC mem = CreateCompatibleDC( hdc );
    HBITMAP bitmap = CreateDIBSection( mem, &info, DIB_RGB_COLORS, (void **)&bits, NULL, 0 );

    SelectObject( mem, bitmap );
    BitBlt( mem, 0, 0, width, height, hdc, x, y, SRCCOPY );
    GdiFlush();
    memcpy( ret, bits, width * height * sizeof(*ret) );
    DeleteDC( mem );
    DeleteObject( bitmap );
    return ret;
}

/* get the pixels of a window from a screenshot of the whole screen */
static DWORD *get_screenshot_pixels( const char *path, HWND hwnd, int width, int height )
{
    HBITMAP bitmap = load_screenshot( path );
    RECT found = {0}, rect;
    DWORD *bits, *ret = NULL;
    POINT pos = {0};
    BITMAP bm;
    HDC mem;
    int x, y;

    if (!bitmap) return NULL;
    GetObjectW( bitmap, sizeof(bm), &bm );
    mem = CreateCompatibleDC( 0 );
    SelectObject( mem, bitmap );

    /* a Wayland client doesn't know where its window is, but it's the only one on a black background */
    bits = get_pixels( mem, 0, 0, bm.bmWidth, bm.bmHeight );
    GetWindowRect( GetAncestor( hwnd, GA_ROOT ), &rect );
    if (!is_wayland())
    {
        found = rect;
        if (bm.bmWidth != GetSystemMetrics( SM_CXSCREEN ) || bm.bmHeight != GetSystemMetrics( SM_CYSCREEN ))
        {
            trace( "the screenshot is %dx%d, the screen is %dx%d\n", bm.bmWidth, bm.bmHeight,
                   GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ));
            SetRectEmpty( &found );
        }
    }
    else
    for (y = 0; y < bm.bmHeight; y++)
        for (x = 0; x < bm.bmWidth; x++)
            if (bits[y * bm.bmWidth + x] & 0xffffff) add_point( &found, x, y );
    free( bits );

    ClientToScreen( hwnd, &pos );
    if (found.right - found.left == rect.right - rect.left && found.bottom - found.top == rect.bottom - rect.top)
        ret = get_pixels( mem, found.left + pos.x - rect.left, found.top + pos.y - rect.top, width, height );
    else
        trace( "window %s, but found %s in the screenshot\n", wine_dbgstr_rect( &rect ), wine_dbgstr_rect( &found ));
    DeleteDC( mem );
    DeleteObject( bitmap );
    return ret;
}

static BOOL capture_page( HWND preview, struct page *page )
{
    const char *path = getenv( "RICHEDIT_SCREENSHOT" );
    BOOL in_line = FALSE;
    DWORD *bits;
    RECT rect;
    int x, y;

    memset( page, 0, sizeof(*page) );
    if (!GetClientRect( preview, &rect ) || IsRectEmpty( &rect )) return FALSE;

    if (path) bits = get_screenshot_pixels( path, preview, rect.right, rect.bottom );
    else
    {
        HDC hdc = GetDC( preview );
        bits = get_pixels( hdc, 0, 0, rect.right, rect.bottom );
        ReleaseDC( preview, hdc );
    }
    if (!bits) return FALSE;

    for (y = 0; y < rect.bottom; y++)
    {
        BOOL found = FALSE;
        for (x = 0; x < rect.right; x++)
        {
            DWORD color = bits[y * rect.right + x];
            int r = GetBValue( color ), g = GetGValue( color ), b = GetRValue( color );

            if (r == 255 && g == 255 && b == 255) add_point( &page->paper, x, y );
            else if (r > 180 && g < 120 && b < 120) { page->red++; found = TRUE; add_point( &page->text, x, y ); }
            else if (b > 180 && r < 120 && g < 120) { page->blue++; add_point( &page->text, x, y ); }
        }
        if (found && !in_line) page->lines++;
        in_line = found;
    }

    free( bits );
    return !IsRectEmpty( &page->paper );
}

/* wait until the preview shows a page and doesn't change any more */
static BOOL wait_page( HWND preview, struct page *page )
{
    DWORD start = GetTickCount();
    struct page prev = {{0}};
    int same = 0;

    while (GetTickCount() - start < TIMEOUT)
    {
        Sleep( 250 );
        if (!capture_page( preview, page )) same = 0;
        else if (memcmp( page, &prev, sizeof(prev) )) same = 0;
        else if (++same == 3) return TRUE;
        prev = *page;
    }
    return FALSE;
}

static BOOL CALLBACK find_wordpad( HWND hwnd, LPARAM lparam )
{
    struct { DWORD pid; HWND hwnd; } *param = (void *)lparam;
    char name[32];
    DWORD pid;

    GetWindowThreadProcessId( hwnd, &pid );
    if (pid != param->pid || !IsWindowVisible( hwnd )) return TRUE;
    if (!GetClassNameA( hwnd, name, sizeof(name) ) || strcmp( name, "WORDPADTOP" )) return TRUE;
    param->hwnd = hwnd;
    return FALSE;
}

static BOOL write_document( const char *path )
{
    FILE *file = fopen( path, "wb" );
    int i;

    if (!file) return FALSE;
    fprintf( file, "{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}{\\colortbl;\\red255\\green0\\blue0;\\red0\\green0\\blue255;}\\f0\\fs48\\cf1 " );
    for (i = 1; i <= LINES; i++) fprintf( file, "Paragraph %d with \\b bold\\b0  text\\par ", i );
    fprintf( file, "\\cf2 The end}" );
    return !fclose( file );
}

static void check_preview( HWND main )
{
    HWND preview = 0, next = 0;
    DWORD start = GetTickCount();
    struct page page;
    int i, width, lines = 0;
    BOOL last = FALSE;

    /* a Wayland compositor places windows itself, possibly partly off the screen, unless they are maximized */
    if (is_wayland()) ShowWindow( main, SW_MAXIMIZE );
    else
    {
        RECT work;
        SystemParametersInfoW( SPI_GETWORKAREA, 0, &work, 0 );
        SetWindowPos( main, HWND_TOPMOST, work.left, work.top, min( 900, work.right - work.left ),
                      min( 900, work.bottom - work.top ), SWP_SHOWWINDOW );
    }
    PostMessageA( main, WM_COMMAND, ID_PREVIEW, 0 );
    while (!preview && GetTickCount() - start < TIMEOUT)
    {
        Sleep( 100 );
        preview = GetDlgItem( main, IDC_PREVIEW );
        next = GetDlgItem( GetDlgItem( main, IDC_REBAR ), ID_PREVIEW_NEXTPAGE );
    }
    ok( preview && next, "print preview didn't open\n" );
    if (!preview || !next) return;

    for (i = 1; i <= 10 && !last; i++)
    {
        winetest_push_context( "page %d", i );
        ok( wait_page( preview, &page ), "no stable page\n" );
        last = !IsWindowEnabled( next );
        lines += page.lines;
        trace( "paper %s text %s red %d blue %d lines %d last %d\n", wine_dbgstr_rect( &page.paper ),
               wine_dbgstr_rect( &page.text ), page.red, page.blue, page.lines, last );

        if (!last) ok( page.lines >= 10, "got %d lines\n", page.lines );
        ok( page.red || page.blue, "the page is empty\n" );
        ok( !page.blue == !last, "last page %d, but %d pixels of the last line\n", last, page.blue );

        /* the default margins are more than 10% of the width */
        width = page.paper.right - page.paper.left;
        ok( page.text.left > page.paper.left + width / 20, "text starts in the left margin\n" );
        ok( page.text.right < page.paper.right - width / 20, "text ends in the right margin\n" );
        ok( page.text.right > page.text.left + width / 4, "text is too narrow\n" );
        winetest_pop_context();

        if (!last) SendMessageTimeoutA( main, WM_COMMAND, ID_PREVIEW_NEXTPAGE, 0, SMTO_ABORTIFHUNG, TIMEOUT, NULL );
    }
    ok( last, "too many pages\n" );
    ok( i > 3, "expected several pages\n" );
    ok( lines == LINES, "got %d lines on all pages\n", lines ); /* none lost or repeated */
}

START_TEST(wordpad)
{
    char dir[MAX_PATH], path[MAX_PATH], cmdline[3 * MAX_PATH];
    struct { DWORD pid; HWND hwnd; } param = {0};
    struct GdiplusStartupInput gdiplus = { 1 };
    ULONG_PTR token;
    STARTUPINFOA startup = { sizeof(startup) };
    PROCESS_INFORMATION process;
    DWORD start;

    if (!winetest_platform_is_wine)
    {
        skip( "this test is for Wine's WordPad\n" );
        return;
    }

    GdiplusStartup( &token, &gdiplus, NULL );
    GetTempPathA( sizeof(dir), dir );
    GetTempFileNameA( dir, "wpd", 0, path );
    ok( write_document( path ), "can't write %s\n", path );

    ExpandEnvironmentStringsA( "%ProgramFiles%\\Windows NT\\Accessories\\wordpad.exe", dir, sizeof(dir) );
    snprintf( cmdline, sizeof(cmdline), "\"%s\" \"%s\"", dir, path );
    if (CreateProcessA( dir, cmdline, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process ))
    {
        param.pid = process.dwProcessId;
        start = GetTickCount();
        while (!param.hwnd && GetTickCount() - start < TIMEOUT)
        {
            Sleep( 100 );
            EnumWindows( find_wordpad, (LPARAM)&param );
        }
        ok( !!param.hwnd, "WordPad didn't open a window\n" );
        WaitForInputIdle( process.hProcess, TIMEOUT );
        if (param.hwnd) check_preview( param.hwnd );

        TerminateProcess( process.hProcess, 0 );
        WaitForSingleObject( process.hProcess, TIMEOUT );
        CloseHandle( process.hThread );
        CloseHandle( process.hProcess );
    }
    else ok( 0, "can't start %s, error %lu\n", dir, GetLastError() );

    DeleteFileA( path );
    GdiplusShutdown( token );
}

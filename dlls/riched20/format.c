/*
 * RichEdit - formatting for a target device (EM_FORMATRANGE, EM_DISPLAYBAND)
 *
 * LOCAL PATCH, written with an LLM (Claude). Not for submission to WineHQ.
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

#include "editor.h"

WINE_DEFAULT_DEBUG_CHANNEL(richedit);

/* The layout is stored in the document itself, so formatting for another
 * device means replacing the screen layout and putting it back afterwards.
 * Only the paragraphs that are needed for the requested page are touched. */

struct target_layout
{
    ME_Context context;
    ME_Paragraph *first, *last; /* paragraphs that lost their screen layout */

    /* editor state to restore */
    int zoom_num;
    int total_width;
    BOOL word_wrap;
    BOOL hide_selection;
    TXTBACKSTYLE back_style;
};

/* A vertical slice of the formatted document */
struct slice
{
    int top, bottom; /* in target device pixels */
    int end;         /* offset of the first character after the slice */
};

static void free_script_caches( ME_TextEditor *editor )
{
    ME_Style *style;

    /* Devices can have different glyph widths even if the font height is the same */
    LIST_FOR_EACH_ENTRY( style, &editor->style_list, ME_Style, entry )
        ScriptFreeCache( &style->script_cache );
    ScriptFreeCache( &editor->pBuffer->pDefaultStyle->script_cache ); /* not in the list */
}

/* Applications select an empty clip region to find the page breaks without
 * drawing anything. Only that region is checked, and not the visible area,
 * because a metafile can be larger than its reference device. */
static BOOL is_clip_empty( HDC hdc )
{
    HRGN region = CreateRectRgn( 0, 0, 0, 0 );
    RECT box;
    BOOL ret;

    ret = GetClipRgn( hdc, region ) == 1 && GetRgnBox( region, &box ) == NULLREGION;
    DeleteObject( region );
    return ret;
}

static void mark_paras( ME_TextEditor *editor, ME_Paragraph *first, ME_Paragraph *last )
{
    ME_Paragraph *para;

    for (para = first; ; para = para_next( para ))
    {
        para_num_clear( &para->para_num ); /* contains the width of the label */
        para_mark_rewrap( editor, para );
        if (para == last) break;
    }
}

static void begin_target_layout( ME_TextEditor *editor, HDC target, int width, int height,
                                 struct target_layout *layout )
{
    /* Flush pending changes so that they are properly invalidated */
    ME_WrapMarkedParagraphs( editor );

    layout->first = layout->last = NULL;
    layout->zoom_num = editor->nZoomNumerator;
    layout->total_width = editor->nTotalWidth;
    layout->word_wrap = editor->bWordWrap;
    layout->hide_selection = editor->bHideSelection;
    layout->back_style = editor->back_style;

    editor->nZoomNumerator = 0;
    editor->nTotalWidth = 0;
    editor->bWordWrap = TRUE;
    editor->bHideSelection = TRUE;
    editor->back_style = TXTBACK_TRANSPARENT;
    free_script_caches( editor );

    ME_InitContext( &layout->context, editor, target );
    SetRect( &layout->context.rcView, 0, 0, width, height );
    layout->context.nAvailWidth = width;
}

static void add_target_paras( ME_TextEditor *editor, struct target_layout *layout,
                              ME_Paragraph *first, ME_Paragraph *last )
{
    mark_paras( editor, first, last );
    wrap_marked_paras_context( editor, &layout->context, FALSE );
    if (!layout->first) layout->first = first;
    layout->last = last;
}

static void end_target_layout( ME_TextEditor *editor, struct target_layout *layout )
{
    HDC hdc;

    editor->nZoomNumerator = layout->zoom_num;
    editor->nTotalWidth = layout->total_width;
    editor->bWordWrap = layout->word_wrap;
    editor->bHideSelection = layout->hide_selection;
    editor->back_style = layout->back_style;
    free_script_caches( editor );

    if (!layout->first) return;

    mark_paras( editor, layout->first, layout->last );
    hdc = ITextHost_TxGetDC( editor->texthost );
    wrap_marked_paras_dc( editor, hdc, FALSE );
    ITextHost_TxReleaseDC( editor->texthost, hdc );
}

/* Try to append a row to the slice, returns FALSE once the slice is complete. */
static BOOL slice_add_row( struct slice *slice, int top, int bottom, int start, int end,
                           int height, const CHARRANGE *range )
{
    if (end <= range->cpMin) return TRUE; /* not there yet */
    if (start >= range->cpMax) return FALSE;

    if (slice->end == -1) slice->top = top; /* always take one row, or callers would never advance */
    else if (bottom - slice->top > height) return FALSE;

    slice->bottom = bottom;
    slice->end = min( end, range->cpMax );
    return TRUE;
}

static BOOL slice_add_para( struct slice *slice, ME_Paragraph *para, int height, const CHARRANGE *range )
{
    ME_Cursor cursor;
    ME_Row *row;
    int start, end, top, bottom;

    for (row = para_first_row( para ); row; row = row_next( row ))
    {
        row_first_cursor( row, &cursor );
        start = ME_GetCursorOfs( &cursor );
        row_end_cursor( row, &cursor, TRUE );
        end = ME_GetCursorOfs( &cursor );
        /* The space around a paragraph belongs to its first and last row */
        top = para->pt.y + (row == para_first_row( para ) ? 0 : row->pt.y);
        bottom = para->pt.y + (row_next( row ) ? row->pt.y + row->nHeight : para->nHeight);

        if (!slice_add_row( slice, top, bottom, start, end, height, range )) return FALSE;
    }
    return TRUE;
}

static BOOL layout_slice( ME_TextEditor *editor, struct target_layout *layout, const CHARRANGE *range,
                          int height, struct slice *slice )
{
    ME_Paragraph *para, *last;

    slice->top = slice->bottom = 0;
    slice->end = -1;

    for (para = editor_first_para( editor ); para_next( para ); para = para_next( last ))
    {
        /* The cells are side by side, so a table row can't be split */
        last = (para->nFlags & MEPF_ROWSTART) ? table_row_end( para ) : para;
        if (para_next( last )->nCharOfs <= range->cpMin) continue;
        if (para->nCharOfs >= range->cpMax) break;

        add_target_paras( editor, layout, para, last );

        if (last != para)
        {
            if (!slice_add_row( slice, para->pt.y, para->pt.y + para->nHeight, para->nCharOfs,
                                para_next( last )->nCharOfs, height, range )) break;
        }
        else if (!slice_add_para( slice, para, height, range )) break;
    }
    return slice->end != -1;
}

static void draw_slice( ME_TextEditor *editor, struct target_layout *layout, HDC hdc, const RECT *rect,
                        const struct slice *slice, const RECT *band )
{
    SIZE dpi = layout->context.dpi, hdc_dpi, wnd, view;
    ME_Paragraph *para;
    ME_Context c;
    int saved_dc;

    if (!(saved_dc = SaveDC( hdc ))) return;

    hdc_dpi.cx = GetDeviceCaps( hdc, LOGPIXELSX );
    hdc_dpi.cy = GetDeviceCaps( hdc, LOGPIXELSY );
    if (hdc_dpi.cx != dpi.cx || hdc_dpi.cy != dpi.cy)
    {
        /* The layout is in target device units, scale it to the output device */
        SetMapMode( hdc, MM_ANISOTROPIC );
        GetWindowExtEx( hdc, &wnd );
        GetViewportExtEx( hdc, &view );
        SetWindowExtEx( hdc, wnd.cx * dpi.cx, wnd.cy * dpi.cy, NULL );
        SetViewportExtEx( hdc, view.cx * hdc_dpi.cx, view.cy * hdc_dpi.cy, NULL );
    }

    IntersectClipRect( hdc, rect->left, rect->top, rect->right, rect->top + slice->bottom - slice->top );
    if (band) IntersectClipRect( hdc, band->left, band->top, band->right, band->bottom );
    SetBkMode( hdc, TRANSPARENT );

    ME_InitContext( &c, editor, hdc );
    c.dpi = dpi;
    c.rcView = *rect;
    c.nAvailWidth = rect->right - rect->left;
    c.pt.x = rect->left;
    c.pt.y = rect->top - slice->top;

    for (para = layout->first; ; para = para_next( para ))
    {
        if (para->pt.y < slice->bottom && para->pt.y + para->nHeight > slice->top)
            draw_paragraph( &c, para );
        if (para == layout->last) break;
    }

    ME_DestroyContext( &c );
    RestoreDC( hdc, saved_dc );
}

static void twips_to_device( RECT *dst, const RECT *src, const SIZE *dpi )
{
    dst->left   = MulDiv( src->left,   dpi->cx, 1440 );
    dst->right  = MulDiv( src->right,  dpi->cx, 1440 );
    dst->top    = MulDiv( src->top,    dpi->cy, 1440 );
    dst->bottom = MulDiv( src->bottom, dpi->cy, 1440 );
}

static LRESULT format_range( ME_TextEditor *editor, FORMATRANGE *fr, BOOL draw, const RECT *band )
{
    HDC target = fr->hdcTarget ? fr->hdcTarget : fr->hdc;
    CHARRANGE range = fr->chrg;
    struct target_layout layout;
    struct slice slice;
    RECT rect, band_rect;
    SIZE dpi;
    BOOL found;
    int len;

    dpi.cx = GetDeviceCaps( target, LOGPIXELSX );
    dpi.cy = GetDeviceCaps( target, LOGPIXELSY );
    if (dpi.cx <= 0 || dpi.cy <= 0)
    {
        WARN( "invalid target dc %p\n", target );
        return ME_GetTextLength( editor );
    }

    twips_to_device( &rect, &fr->rc, &dpi );
    if (band) twips_to_device( &band_rect, band, &dpi );

    len = ME_GetTextLength( editor );
    if (range.cpMin < 0) range.cpMin = 0;
    if (range.cpMin >= len) return len; /* nothing left, native doesn't touch the rectangle */
    /* The final paragraph mark counts as a character here */
    if (range.cpMax < 0 || range.cpMax > len + 1) range.cpMax = len + 1;
    if (range.cpMax <= range.cpMin)
    {
        if (!band) fr->rc.bottom = fr->rc.top;
        return range.cpMin;
    }

    begin_target_layout( editor, target, max( rect.right - rect.left, 0 ), max( rect.bottom - rect.top, 0 ), &layout );
    found = layout_slice( editor, &layout, &range, rect.bottom - rect.top, &slice );
    ME_DestroyContext( &layout.context );
    if (found && draw && fr->hdc && !is_clip_empty( fr->hdc ))
        draw_slice( editor, &layout, fr->hdc, &rect, &slice, band ? &band_rect : NULL );
    end_target_layout( editor, &layout );

    TRACE( "%ld-%ld in %s: next %d, height %d\n", fr->chrg.cpMin, fr->chrg.cpMax,
           wine_dbgstr_rect( &rect ), slice.end, slice.bottom - slice.top );

    if (!band) fr->rc.bottom = fr->rc.top + MulDiv( slice.bottom - slice.top, 1440, dpi.cy );
    return found ? slice.end : len;
}

LRESULT editor_format_range( ME_TextEditor *editor, FORMATRANGE *fr, BOOL draw )
{
    if (!fr)
    {
        editor->have_last_format = 0;
        return ME_GetTextLength( editor );
    }
    editor->last_format = *fr;
    editor->have_last_format = 1;
    return format_range( editor, fr, draw, NULL );
}

BOOL editor_display_band( ME_TextEditor *editor, const RECT *band )
{
    FORMATRANGE fr;

    if (!band || !editor->have_last_format) return FALSE;
    fr = editor->last_format;
    format_range( editor, &fr, TRUE, band );
    return TRUE;
}

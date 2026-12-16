/*
 * XDG Desktop Portal file chooser, helpers shared by the file dialogs
 *
 * Based on Wine merge request !10060 by Alexander Wilms.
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

#include <stdarg.h>
#include <stdlib.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "winnls.h"
#include "wingdi.h"
#include "winreg.h"
#include "winuser.h"
#include "commdlg.h"
#include "cdlg.h"
#include "portal.h"
#include "shlwapi.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(commdlg);

static BOOL get_policy_value( const WCHAR *path, WCHAR *buffer, DWORD size )
{
    return !RegGetValueW( HKEY_CURRENT_USER, path, L"FileDialogPortal", RRF_RT_REG_SZ, NULL, buffer, &size );
}

/* WINE_FORCE_PORTAL=1 takes precedence, then FileDialogPortal from the registry:
 * HKCU\Software\Wine\AppDefaults\app.exe\X11 Driver, HKCU\Software\Wine\X11 Driver */
enum portal_policy portal_get_policy(void)
{
    WCHAR value[16], app[MAX_PATH], path[MAX_PATH + 64], *name;
    DWORD len;
    BOOL found = FALSE;

    if (GetEnvironmentVariableW( L"WINE_FORCE_PORTAL", value, ARRAY_SIZE(value) ) == 1 && value[0] == '1')
        return PORTAL_POLICY_ALWAYS;

    len = GetModuleFileNameW( NULL, app, ARRAY_SIZE(app) );
    if (len && len < ARRAY_SIZE(app))
    {
        name = wcsrchr( app, '\\' );
        name = name ? name + 1 : app;
        swprintf( path, ARRAY_SIZE(path), L"Software\\Wine\\AppDefaults\\%s\\X11 Driver", name );
        found = get_policy_value( path, value, sizeof(value) );
    }
    if (!found) found = get_policy_value( L"Software\\Wine\\X11 Driver", value, sizeof(value) );

    if (found && !wcsicmp( value, L"always" )) return PORTAL_POLICY_ALWAYS;
    if (found && !wcsicmp( value, L"never" )) return PORTAL_POLICY_NEVER;
    return PORTAL_POLICY_AUTO;
}

/* Strings that don't fit are dropped, libdbus aborts on truncated UTF-8 sequences. */
BOOL portal_set_string( char *dst, int size, const WCHAR *str )
{
    if (str && WideCharToMultiByte( CP_UTF8, 0, str, -1, dst, size, NULL, NULL )) return TRUE;
    dst[0] = 0;
    return FALSE;
}

void portal_set_folder( struct portal_file_chooser_params *params, const WCHAR *path )
{
    char *unix_path;

    params->folder[0] = 0;
    if (!path || !*path || !(unix_path = wine_get_unix_file_name( path ))) return;
    if (strlen( unix_path ) < sizeof(params->folder)) strcpy( params->folder, unix_path );
    HeapFree( GetProcessHeap(), 0, unix_path );
}

/* Filters have to be added in order, so that the indices match. */
BOOL portal_add_filter( struct portal_file_chooser_params *params, UINT *pos, const WCHAR *name, const WCHAR *spec )
{
    UINT start = *pos, size = sizeof(params->filters) - 1;  /* final terminator */

    if (!spec || !spec[wcsspn( spec, L"; " )]) spec = L"*";  /* the portal rejects empty filters */
    if (!name || !*name) name = spec;

    if (portal_set_string( params->filters + start, size - start, name ))
    {
        start += strlen( params->filters + start ) + 1;
        if (start < size && portal_set_string( params->filters + start, size - start, spec ))
        {
            *pos = start + strlen( params->filters + start ) + 1;
            params->filters[*pos] = 0;
            return TRUE;
        }
    }
    WARN( "too many filters\n" );
    params->filters[*pos] = 0;
    return FALSE;
}

/* Get the extension (including the dot) of the first pattern in a list, fails if it has wildcards. */
BOOL portal_get_spec_extension( const WCHAR *spec, WCHAR *ext, UINT size )
{
    const WCHAR *end, *dot;

    spec += wcsspn( spec, L" " );
    end = spec + wcscspn( spec, L"; " );
    for (dot = end; dot > spec && *dot != '.'; dot--) ;
    if (*dot != '.' || end - dot < 2 || end - dot >= size) return FALSE;
    memcpy( ext, dot, (end - dot) * sizeof(WCHAR) );
    ext[end - dot] = 0;
    return !wcspbrk( ext, L"*?" );
}

/* Get the next result as a DOS path, to be freed with HeapFree. */
WCHAR *portal_get_next_path( const char **ptr )
{
    WCHAR *path = wine_get_dos_file_name( *ptr );

    TRACE( "%s -> %s\n", debugstr_a(*ptr), debugstr_w(path) );
    *ptr += strlen( *ptr ) + 1;
    return path;
}

struct portal_thread_args
{
    struct portal_file_chooser_params *params;
    NTSTATUS status;
};

static DWORD WINAPI portal_thread( void *arg )
{
    struct portal_thread_args *args = arg;

    args->status = WINE_UNIX_CALL( unix_portal_file_chooser, args->params );
    return 0;
}

/* Show the dialog. The request blocks until the user closes it, so that has to happen on another
 * thread while this one keeps processing messages, with the owner disabled like for a modal dialog. */
NTSTATUS portal_run( HWND owner, struct portal_file_chooser_params *params )
{
    struct portal_thread_args args = { params, STATUS_UNSUCCESSFUL };
    BOOL enable = FALSE, quit = FALSE;
    int exit_code = 0;
    HANDLE thread;
    MSG msg;

    if (!__wine_unixlib_handle) return STATUS_NOT_SUPPORTED;

    owner = owner ? GetAncestor( owner, GA_ROOT ) : GetActiveWindow();
    if (owner && IsWindowVisible( owner ))
        params->parent_xid = HandleToULong( GetPropW( owner, L"__wine_x11_whole_window" ));

    /* a pointer grab would prevent the dialog from getting any input */
    ReleaseCapture();
    ClipCursor( NULL );

    if (!(thread = CreateThread( NULL, 0, portal_thread, &args, 0, NULL ))) return STATUS_NO_MEMORY;
    if (owner) enable = !EnableWindow( owner, FALSE );

    while (!quit && MsgWaitForMultipleObjects( 1, &thread, FALSE, INFINITE, QS_ALLINPUT ) == WAIT_OBJECT_0 + 1)
    {
        while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ))
        {
            if (msg.message == WM_QUIT)
            {
                quit = TRUE;
                exit_code = msg.wParam;
                break;
            }
            TranslateMessage( &msg );
            DispatchMessageW( &msg );
        }
    }
    /* the thread is using our buffers, never return before it's done */
    WaitForSingleObject( thread, INFINITE );
    CloseHandle( thread );

    if (enable) EnableWindow( owner, TRUE );
    if (owner) SetForegroundWindow( owner );
    if (quit) PostQuitMessage( exit_code );

    TRACE( "status %#lx\n", args.status );
    return args.status;
}

void portal_create_choice_controls( HWND dlg )
{
    HFONT font = (HFONT)SendMessageW( dlg, WM_GETFONT, 0, 0 );
    WCHAR text[64];
    HWND hwnd;

    hwnd = CreateWindowExW( 0, L"Static", NULL, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_PATHELLIPSIS,
                            0, 0, 0, 0, dlg, (HMENU)IDC_PORTAL_CHOICE, COMDLG32_hInstance, NULL );
    SendMessageW( hwnd, WM_SETFONT, (WPARAM)font, FALSE );
    LoadStringW( COMDLG32_hInstance, IDS_PORTAL_CHOOSE_AGAIN, text, ARRAY_SIZE(text) );
    hwnd = CreateWindowExW( 0, L"Button", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                            0, 0, 0, 0, dlg, (HMENU)IDC_PORTAL_AGAIN, COMDLG32_hInstance, NULL );
    SendMessageW( hwnd, WM_SETFONT, (WPARAM)font, FALSE );
}

void portal_set_choice_text( HWND dlg, const WCHAR *text )
{
    WCHAR prefix[64], *str;
    UINT len;

    LoadStringW( COMDLG32_hInstance, IDS_PORTAL_SELECTED, prefix, ARRAY_SIZE(prefix) );
    len = lstrlenW( prefix ) + (text ? lstrlenW( text ) : 0) + 2;
    if (!(str = malloc( len * sizeof(WCHAR) ))) return;
    lstrcpyW( str, prefix );
    if (text && *text)
    {
        lstrcatW( str, L" " );
        lstrcatW( str, text );
    }
    SetDlgItemTextW( dlg, IDC_PORTAL_CHOICE, str );
    free( str );
}

/* Places the choice and the button at the top of 'area', returns the height used. */
UINT portal_layout_choice_controls( HWND dlg, const RECT *area )
{
    HWND label = GetDlgItem( dlg, IDC_PORTAL_CHOICE ), button = GetDlgItem( dlg, IDC_PORTAL_AGAIN );
    HWND ok = GetDlgItem( dlg, IDOK );
    int width = 100, height = 24, text_height = 16;
    WCHAR text[64];
    HFONT font;
    SIZE size;
    RECT rc;
    HDC hdc;

    if (!label || !button) return 0;
    if (ok && GetWindowRect( ok, &rc ))
    {
        width = rc.right - rc.left;
        height = rc.bottom - rc.top;
    }
    if ((hdc = GetDC( button )))
    {
        font = SelectObject( hdc, (HFONT)SendMessageW( button, WM_GETFONT, 0, 0 ) );
        GetWindowTextW( button, text, ARRAY_SIZE(text) );
        if (GetTextExtentPoint32W( hdc, text, lstrlenW( text ), &size ))
        {
            width = max( width, size.cx + 16 );
            text_height = size.cy;
        }
        SelectObject( hdc, font );
        ReleaseDC( button, hdc );
    }

    SetWindowPos( button, NULL, area->right - width, area->top, width, height, SWP_NOZORDER | SWP_NOACTIVATE );
    SetWindowPos( label, NULL, area->left, area->top + (height - text_height) / 2,
                  max( 0, area->right - width - 8 - area->left ), text_height, SWP_NOZORDER | SWP_NOACTIVATE );
    return height;
}

/* "path" for one file, otherwise "folder  "name1" "name2" ..." with names in the same format. */
WCHAR *portal_format_choice( const WCHAR *path, UINT count, const WCHAR *names )
{
    UINT len = lstrlenW( path ) + (names ? lstrlenW( names ) : 0) + 4;
    WCHAR *str;

    if (!(str = malloc( len * sizeof(WCHAR) ))) return NULL;
    lstrcpyW( str, path );
    if (count > 1 && names)
    {
        WCHAR *name = str + (PathFindFileNameW( str ) - str);
        *name = 0;
        lstrcatW( str, L"  " );
        lstrcatW( str, names );
    }
    return str;
}

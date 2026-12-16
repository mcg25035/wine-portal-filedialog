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

#ifndef __WINE_COMDLG32_PORTAL_H
#define __WINE_COMDLG32_PORTAL_H

#include "unixlib.h"

enum portal_policy
{
    PORTAL_POLICY_AUTO,     /* only use the portal if it supports everything the application asks for */
    PORTAL_POLICY_ALWAYS,
    PORTAL_POLICY_NEVER,
};

extern enum portal_policy portal_get_policy(void);
extern BOOL portal_set_string( char *dst, int size, const WCHAR *str );
extern void portal_set_folder( struct portal_file_chooser_params *params, const WCHAR *path );
extern BOOL portal_add_filter( struct portal_file_chooser_params *params, UINT *pos,
                               const WCHAR *name, const WCHAR *spec );
extern BOOL portal_get_spec_extension( const WCHAR *spec, WCHAR *ext, UINT size );
extern WCHAR *portal_get_next_path( const char **ptr );
extern NTSTATUS portal_run( HWND owner, struct portal_file_chooser_params *params );

/* The custom dialog shown after the portal when the application has its own controls:
 * the choice, a button to go back to the portal, and the application's controls. */
#define IDC_PORTAL_CHOICE 0x5f0
#define IDC_PORTAL_AGAIN  0x5f1

extern void portal_create_choice_controls( HWND dlg );
extern void portal_set_choice_text( HWND dlg, const WCHAR *text );
extern UINT portal_layout_choice_controls( HWND dlg, const RECT *area );
extern WCHAR *portal_format_choice( const WCHAR *path, UINT count, const WCHAR *names );

#endif /* __WINE_COMDLG32_PORTAL_H */

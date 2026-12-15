/*
 * XDG Desktop Portal file chooser, PE/Unix interface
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

#ifndef __WINE_COMDLG32_UNIXLIB_H
#define __WINE_COMDLG32_UNIXLIB_H

#include "windef.h"
#include "winternl.h"
#include "wine/unixlib.h"

#define PORTAL_FLAG_SAVE       0x0001
#define PORTAL_FLAG_MULTIPLE   0x0002
#define PORTAL_FLAG_DIRECTORY  0x0004

/* All strings are UTF-8, except for paths which are raw Unix file names. */
struct portal_file_chooser_params
{
    UINT flags;
    UINT parent_xid;            /* X11 window of the owner, 0 if unknown */
    UINT filter_index;          /* in/out: 1-based index of the selected filter, 0 if unknown */
    UINT result_count;          /* out */
    char title[1024];
    char folder[4096];
    char name[1024];            /* suggested file name, save only */
    char filters[32768];        /* name\0patterns\0 pairs, terminated by an empty name */
    char results[131072];       /* out: NUL separated list of absolute paths */
};

enum comdlg32_funcs
{
    unix_portal_file_chooser,
};

#endif /* __WINE_COMDLG32_UNIXLIB_H */

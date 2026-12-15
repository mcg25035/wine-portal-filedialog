/*
 * XDG Desktop Portal file chooser, D-Bus client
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

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pthread.h>
#ifdef SONAME_LIBDBUS_1
#include <dbus/dbus.h>
#endif

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winternl.h"
#include "wine/debug.h"

#include "unixlib.h"

WINE_DEFAULT_DEBUG_CHANNEL(commdlg);

#ifdef SONAME_LIBDBUS_1

#define PORTAL_SERVICE "org.freedesktop.portal.Desktop"

#define DBUS_FUNCS \
    DO_FUNC(dbus_bus_add_match); \
    DO_FUNC(dbus_bus_get_private); \
    DO_FUNC(dbus_connection_close); \
    DO_FUNC(dbus_connection_pop_message); \
    DO_FUNC(dbus_connection_read_write); \
    DO_FUNC(dbus_connection_send_with_reply_and_block); \
    DO_FUNC(dbus_connection_set_exit_on_disconnect); \
    DO_FUNC(dbus_connection_unref); \
    DO_FUNC(dbus_error_free); \
    DO_FUNC(dbus_error_init); \
    DO_FUNC(dbus_error_is_set); \
    DO_FUNC(dbus_message_get_args); \
    DO_FUNC(dbus_message_has_path); \
    DO_FUNC(dbus_message_is_signal); \
    DO_FUNC(dbus_message_iter_append_basic); \
    DO_FUNC(dbus_message_iter_append_fixed_array); \
    DO_FUNC(dbus_message_iter_close_container); \
    DO_FUNC(dbus_message_iter_get_arg_type); \
    DO_FUNC(dbus_message_iter_get_basic); \
    DO_FUNC(dbus_message_iter_init); \
    DO_FUNC(dbus_message_iter_init_append); \
    DO_FUNC(dbus_message_iter_next); \
    DO_FUNC(dbus_message_iter_open_container); \
    DO_FUNC(dbus_message_iter_recurse); \
    DO_FUNC(dbus_message_new_method_call); \
    DO_FUNC(dbus_message_unref); \
    DO_FUNC(dbus_threads_init_default)

#define DO_FUNC(f) static typeof(f) * p_##f
DBUS_FUNCS;
#undef DO_FUNC

static BOOL dbus_loaded;

static void load_dbus(void)
{
    void *handle;

    if (!(handle = dlopen( SONAME_LIBDBUS_1, RTLD_NOW )))
    {
        WARN( "failed to load %s: %s\n", SONAME_LIBDBUS_1, dlerror() );
        return;
    }
#define DO_FUNC(f) if (!(p_##f = dlsym( handle, #f ))) { WARN( "%s not found\n", #f ); return; }
    DBUS_FUNCS;
#undef DO_FUNC
    dbus_loaded = p_dbus_threads_init_default();
}

/* Open a {sv} entry; *variant receives the iterator for the value. */
static void open_option( DBusMessageIter *dict, const char *key, const char *sig,
                         DBusMessageIter *entry, DBusMessageIter *variant )
{
    p_dbus_message_iter_open_container( dict, DBUS_TYPE_DICT_ENTRY, NULL, entry );
    p_dbus_message_iter_append_basic( entry, DBUS_TYPE_STRING, &key );
    p_dbus_message_iter_open_container( entry, DBUS_TYPE_VARIANT, sig, variant );
}

static void close_option( DBusMessageIter *dict, DBusMessageIter *entry, DBusMessageIter *variant )
{
    p_dbus_message_iter_close_container( entry, variant );
    p_dbus_message_iter_close_container( dict, entry );
}

static void append_string_option( DBusMessageIter *dict, const char *key, const char *value )
{
    DBusMessageIter entry, variant;

    open_option( dict, key, "s", &entry, &variant );
    p_dbus_message_iter_append_basic( &variant, DBUS_TYPE_STRING, &value );
    close_option( dict, &entry, &variant );
}

static void append_bool_option( DBusMessageIter *dict, const char *key )
{
    DBusMessageIter entry, variant;
    dbus_bool_t value = TRUE;

    open_option( dict, key, "b", &entry, &variant );
    p_dbus_message_iter_append_basic( &variant, DBUS_TYPE_BOOLEAN, &value );
    close_option( dict, &entry, &variant );
}

/* Paths are passed as NUL-terminated byte arrays, they don't have to be valid UTF-8. */
static void append_path_option( DBusMessageIter *dict, const char *key, const char *path )
{
    DBusMessageIter entry, variant, array;

    open_option( dict, key, "ay", &entry, &variant );
    p_dbus_message_iter_open_container( &variant, DBUS_TYPE_ARRAY, "y", &array );
    p_dbus_message_iter_append_fixed_array( &array, DBUS_TYPE_BYTE, &path, strlen(path) + 1 );
    p_dbus_message_iter_close_container( &variant, &array );
    close_option( dict, &entry, &variant );
}

/* Copy the next pattern of a semicolon separated list. */
static BOOL next_pattern( const char **list, char *buffer, size_t size )
{
    const char *start = *list, *end;
    size_t len;

    while (*start == ' ' || *start == ';') start++;
    if (!*start) return FALSE;
    if (!(end = strchr( start, ';' ))) end = start + strlen(start);
    *list = end;
    while (end[-1] == ' ') end--;
    len = end - start;
    if (len >= size) len = 0;
    memcpy( buffer, start, len );
    buffer[len] = 0;
    /* "*.*" matches everything on Windows, including names without a dot */
    if (!len || !strcmp( buffer, "*.*" )) strcpy( buffer, "*" );
    return TRUE;
}

/* Append a (sa(us)) filter. */
static void append_filter( DBusMessageIter *iter, const char *name, const char *patterns )
{
    DBusMessageIter filter, array, entry;
    char buffer[256], *pattern = buffer;
    dbus_uint32_t type = 0;  /* glob */

    p_dbus_message_iter_open_container( iter, DBUS_TYPE_STRUCT, NULL, &filter );
    p_dbus_message_iter_append_basic( &filter, DBUS_TYPE_STRING, &name );
    p_dbus_message_iter_open_container( &filter, DBUS_TYPE_ARRAY, "(us)", &array );
    while (next_pattern( &patterns, buffer, sizeof(buffer) ))
    {
        p_dbus_message_iter_open_container( &array, DBUS_TYPE_STRUCT, NULL, &entry );
        p_dbus_message_iter_append_basic( &entry, DBUS_TYPE_UINT32, &type );
        p_dbus_message_iter_append_basic( &entry, DBUS_TYPE_STRING, &pattern );
        p_dbus_message_iter_close_container( &array, &entry );
    }
    p_dbus_message_iter_close_container( &filter, &array );
    p_dbus_message_iter_close_container( iter, &filter );
}

static BOOL next_filter( const char **ptr, const char **name, const char **patterns )
{
    if (!**ptr) return FALSE;
    *name = *ptr;
    *patterns = *name + strlen(*name) + 1;
    *ptr = *patterns + strlen(*patterns) + 1;
    return TRUE;
}

static void append_filters( DBusMessageIter *dict, const struct portal_file_chooser_params *params )
{
    const char *ptr = params->filters, *name, *patterns, *sel_name = NULL, *sel_patterns = NULL;
    DBusMessageIter entry, variant, array;
    UINT i;

    if (!*ptr) return;

    for (i = 1; next_filter( &ptr, &name, &patterns ); i++)
    {
        if (i != params->filter_index) continue;
        sel_name = name;
        sel_patterns = patterns;
    }

    /* The KDE backend ignores current_filter if it has more than one pattern, and
     * preselects the first filter instead. Always put the selected one first. */
    open_option( dict, "filters", "a(sa(us))", &entry, &variant );
    p_dbus_message_iter_open_container( &variant, DBUS_TYPE_ARRAY, "(sa(us))", &array );
    if (sel_name) append_filter( &array, sel_name, sel_patterns );
    for (i = 1, ptr = params->filters; next_filter( &ptr, &name, &patterns ); i++)
        if (i != params->filter_index) append_filter( &array, name, patterns );
    p_dbus_message_iter_close_container( &variant, &array );
    close_option( dict, &entry, &variant );

    if (sel_name)
    {
        open_option( dict, "current_filter", "(sa(us))", &entry, &variant );
        append_filter( &variant, sel_name, sel_patterns );
        close_option( dict, &entry, &variant );
    }
}

/* Replace the dosdevices symlink by its target, to show a sensible path to the user.
 * Other symlinks are preserved, so that the result maps back to the same drive. */
static const char *resolve_dosdevices( const char *path, char *buffer, size_t size )
{
    char prefix[PATH_MAX], target[PATH_MAX];
    const char *drive = strstr( path, "/dosdevices/" );
    size_t len;

    if (!drive) return path;
    drive += strlen( "/dosdevices/" );
    if (!drive[0] || drive[1] != ':' || (drive[2] && drive[2] != '/')) return path;
    len = drive + 2 - path;
    if (len >= sizeof(prefix)) return path;
    memcpy( prefix, path, len );
    prefix[len] = 0;
    if (!realpath( prefix, target )) return path;
    if (!strcmp( target, "/" )) target[0] = 0;
    if (snprintf( buffer, size, "%s%s", target, path + len ) >= size) return path;
    return buffer[0] ? buffer : "/";
}

static int hex_digit( char c )
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static NTSTATUS add_result( struct portal_file_chooser_params *params, size_t *pos, const char *uri )
{
    char *dst = params->results + *pos, *end = params->results + sizeof(params->results);
    int hi, lo;

    if (strncmp( uri, "file://", 7 ) || !(uri = strchr( uri + 7, '/' )))
    {
        WARN( "not a local file\n" );
        return STATUS_OBJECT_NAME_INVALID;
    }
    while (*uri)
    {
        if (dst >= end - 1) return STATUS_BUFFER_OVERFLOW;
        if (*uri == '%' && (hi = hex_digit( uri[1] )) != -1 && (lo = hex_digit( uri[2] )) != -1 && (hi || lo))
        {
            *dst++ = (hi << 4) | lo;
            uri += 3;
        }
        else *dst++ = *uri++;
    }
    *dst++ = 0;
    *pos = dst - params->results;
    params->result_count++;
    return STATUS_SUCCESS;
}

/* Find the index of a filter returned by the portal. The name alone should be enough, but
 * prefer an entry that has the same patterns too in case the application uses duplicate names. */
static UINT find_filter( const struct portal_file_chooser_params *params, DBusMessageIter *iter )
{
    const char *ptr = params->filters, *name, *patterns, *str, *ret_name;
    DBusMessageIter filter, array, array_start, entry;
    char buffer[256];
    UINT i, found = 0;

    if (p_dbus_message_iter_get_arg_type( iter ) != DBUS_TYPE_STRUCT) return 0;
    p_dbus_message_iter_recurse( iter, &filter );
    if (p_dbus_message_iter_get_arg_type( &filter ) != DBUS_TYPE_STRING) return 0;
    p_dbus_message_iter_get_basic( &filter, &ret_name );
    if (!p_dbus_message_iter_next( &filter )) return 0;
    if (p_dbus_message_iter_get_arg_type( &filter ) != DBUS_TYPE_ARRAY) return 0;
    p_dbus_message_iter_recurse( &filter, &array_start );

    for (i = 1; next_filter( &ptr, &name, &patterns ); i++)
    {
        BOOL match = TRUE;

        if (strcmp( name, ret_name )) continue;
        if (!found) found = i;

        array = array_start;
        while (match && next_pattern( &patterns, buffer, sizeof(buffer) ))
        {
            match = FALSE;
            if (p_dbus_message_iter_get_arg_type( &array ) != DBUS_TYPE_STRUCT) break;
            p_dbus_message_iter_recurse( &array, &entry );
            if (!p_dbus_message_iter_next( &entry )) break;
            if (p_dbus_message_iter_get_arg_type( &entry ) != DBUS_TYPE_STRING) break;
            p_dbus_message_iter_get_basic( &entry, &str );
            match = !strcmp( str, buffer );
            p_dbus_message_iter_next( &array );
        }
        if (match && p_dbus_message_iter_get_arg_type( &array ) == DBUS_TYPE_INVALID) return i;
    }
    return found;
}

/* Parse the (ua{sv}) arguments of the Response signal. */
static NTSTATUS parse_response( DBusMessage *msg, struct portal_file_chooser_params *params )
{
    DBusMessageIter args, dict, entry, variant, array;
    NTSTATUS status = STATUS_SUCCESS;
    UINT filter_index = 0;
    dbus_uint32_t response;
    const char *key, *uri;
    size_t pos = 0;

    if (!p_dbus_message_iter_init( msg, &args ) ||
        p_dbus_message_iter_get_arg_type( &args ) != DBUS_TYPE_UINT32)
        return STATUS_UNSUCCESSFUL;

    p_dbus_message_iter_get_basic( &args, &response );
    TRACE( "response %u\n", response );
    if (response == 1) return STATUS_CANCELLED;
    if (response) return STATUS_UNSUCCESSFUL;

    if (!p_dbus_message_iter_next( &args ) ||
        p_dbus_message_iter_get_arg_type( &args ) != DBUS_TYPE_ARRAY)
        return STATUS_UNSUCCESSFUL;

    for (p_dbus_message_iter_recurse( &args, &dict );
         p_dbus_message_iter_get_arg_type( &dict ) == DBUS_TYPE_DICT_ENTRY;
         p_dbus_message_iter_next( &dict ))
    {
        p_dbus_message_iter_recurse( &dict, &entry );
        if (p_dbus_message_iter_get_arg_type( &entry ) != DBUS_TYPE_STRING) continue;
        p_dbus_message_iter_get_basic( &entry, &key );
        if (!p_dbus_message_iter_next( &entry ) ||
            p_dbus_message_iter_get_arg_type( &entry ) != DBUS_TYPE_VARIANT) continue;
        p_dbus_message_iter_recurse( &entry, &variant );

        if (!strcmp( key, "current_filter" ))
            filter_index = find_filter( params, &variant );
        else if (!strcmp( key, "uris" ) &&
                 p_dbus_message_iter_get_arg_type( &variant ) == DBUS_TYPE_ARRAY)
        {
            for (p_dbus_message_iter_recurse( &variant, &array );
                 !status && p_dbus_message_iter_get_arg_type( &array ) == DBUS_TYPE_STRING;
                 p_dbus_message_iter_next( &array ))
            {
                p_dbus_message_iter_get_basic( &array, &uri );
                TRACE( "uri %s\n", debugstr_a(uri) );
                status = add_result( params, &pos, uri );
            }
        }
    }

    params->filter_index = filter_index;
    if (!status && !params->result_count) status = STATUS_UNSUCCESSFUL;
    return status;
}

static NTSTATUS wait_response( DBusConnection *conn, const char *handle,
                               struct portal_file_chooser_params *params )
{
    const char *name, *old_owner, *new_owner;
    DBusMessage *msg;
    NTSTATUS status;

    do
    {
        while ((msg = p_dbus_connection_pop_message( conn )))
        {
            if (p_dbus_message_is_signal( msg, "org.freedesktop.portal.Request", "Response" ) &&
                p_dbus_message_has_path( msg, handle ))
            {
                status = parse_response( msg, params );
                p_dbus_message_unref( msg );
                return status;
            }
            /* don't wait forever if the portal goes away */
            if (p_dbus_message_is_signal( msg, "org.freedesktop.DBus", "NameOwnerChanged" ) &&
                p_dbus_message_get_args( msg, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &old_owner,
                                         DBUS_TYPE_STRING, &new_owner, DBUS_TYPE_INVALID ) &&
                !strcmp( name, PORTAL_SERVICE ) && *old_owner)
            {
                WARN( "portal service exited\n" );
                p_dbus_message_unref( msg );
                return STATUS_UNSUCCESSFUL;
            }
            p_dbus_message_unref( msg );
        }
    } while (p_dbus_connection_read_write( conn, -1 ));

    WARN( "connection lost\n" );
    return STATUS_UNSUCCESSFUL;
}

static DBusMessage *build_request( const struct portal_file_chooser_params *params )
{
    static unsigned int token_seq;
    char token[64], parent[32] = "", folder[PATH_MAX];
    const char *str;
    DBusMessageIter args, dict;
    DBusMessage *msg;

    if (!(msg = p_dbus_message_new_method_call( PORTAL_SERVICE, "/org/freedesktop/portal/desktop",
                                                "org.freedesktop.portal.FileChooser",
                                                (params->flags & PORTAL_FLAG_SAVE) ? "SaveFile" : "OpenFile" )))
        return NULL;

    if (params->parent_xid) snprintf( parent, sizeof(parent), "x11:%x", params->parent_xid );
    snprintf( token, sizeof(token), "wine%u_%u", (unsigned int)getpid(), __sync_add_and_fetch( &token_seq, 1 ));

    p_dbus_message_iter_init_append( msg, &args );
    str = parent;
    p_dbus_message_iter_append_basic( &args, DBUS_TYPE_STRING, &str );
    str = params->title;
    p_dbus_message_iter_append_basic( &args, DBUS_TYPE_STRING, &str );
    p_dbus_message_iter_open_container( &args, DBUS_TYPE_ARRAY, "{sv}", &dict );

    append_string_option( &dict, "handle_token", token );
    if (params->flags & PORTAL_FLAG_MULTIPLE) append_bool_option( &dict, "multiple" );
    if (params->flags & PORTAL_FLAG_DIRECTORY) append_bool_option( &dict, "directory" );
    if (params->folder[0])
        append_path_option( &dict, "current_folder",
                            resolve_dosdevices( params->folder, folder, sizeof(folder) ));
    if (params->name[0]) append_string_option( &dict, "current_name", params->name );
    append_filters( &dict, params );

    p_dbus_message_iter_close_container( &args, &dict );
    return msg;
}

static NTSTATUS portal_file_chooser( void *args )
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    struct portal_file_chooser_params *params = args;
    DBusConnection *conn;
    DBusMessage *request, *reply;
    DBusError error;
    const char *handle;
    NTSTATUS status = STATUS_UNSUCCESSFUL;

    params->result_count = 0;
    pthread_once( &once, load_dbus );
    if (!dbus_loaded) return STATUS_NOT_SUPPORTED;

    /* Use a private connection: a shared one could be dispatched by another thread,
     * and exits the process by default when the bus goes away. */
    p_dbus_error_init( &error );
    if (!(conn = p_dbus_bus_get_private( DBUS_BUS_SESSION, &error )))
    {
        WARN( "failed to connect to the session bus: %s\n", debugstr_a(error.message) );
        p_dbus_error_free( &error );
        return STATUS_NOT_SUPPORTED;
    }
    p_dbus_connection_set_exit_on_disconnect( conn, FALSE );

    /* subscribe before sending the request, in order not to miss the response */
    p_dbus_bus_add_match( conn, "type='signal',sender='" PORTAL_SERVICE "',"
                          "interface='org.freedesktop.portal.Request',member='Response'", &error );
    if (!p_dbus_error_is_set( &error ))
        p_dbus_bus_add_match( conn, "type='signal',sender='org.freedesktop.DBus',"
                              "interface='org.freedesktop.DBus',member='NameOwnerChanged',"
                              "arg0='" PORTAL_SERVICE "'", &error );

    if (!p_dbus_error_is_set( &error ) && (request = build_request( params )))
    {
        reply = p_dbus_connection_send_with_reply_and_block( conn, request, -1, &error );
        p_dbus_message_unref( request );
        if (reply)
        {
            if (p_dbus_message_get_args( reply, &error, DBUS_TYPE_OBJECT_PATH, &handle, DBUS_TYPE_INVALID ))
                status = wait_response( conn, handle, params );
            p_dbus_message_unref( reply );
        }
    }

    if (p_dbus_error_is_set( &error ))
    {
        WARN( "portal request failed: %s (%s)\n", debugstr_a(error.message), debugstr_a(error.name) );
        p_dbus_error_free( &error );
    }
    p_dbus_connection_close( conn );
    p_dbus_connection_unref( conn );
    TRACE( "returning %#x, %u files, filter %u\n", (unsigned int)status, params->result_count, params->filter_index );
    return status;
}

#else  /* SONAME_LIBDBUS_1 */

static NTSTATUS portal_file_chooser( void *args )
{
    return STATUS_NOT_SUPPORTED;
}

#endif  /* SONAME_LIBDBUS_1 */

const unixlib_entry_t __wine_unix_call_funcs[] =
{
    portal_file_chooser,
};

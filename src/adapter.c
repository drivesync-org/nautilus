/* Native ABI and GLib asynchronous transport. Rust owns root classification. */
#include <nautilus-extension.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <gmodule.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "folder_logos.h"

extern void ds_reset(void);
extern bool ds_replace(uint64_t revision, const char *const *paths);
extern bool ds_is_root(const char *path);
extern bool ds_in_root(const char *path);

#define BUS "com.rtosta.DriveSync.Desktop"
#define OBJECT "/com/rtosta/DriveSync/Files"
#define IFACE "com.rtosta.DriveSync.Files1"
/* Nautilus draws emblems at 16 px with a dim style, so they are symbolic and theme-recolored. */
#define EMBLEM "emblem-drivesync-symbolic"
#define EMBLEM_SYNCED "emblem-drivesync-synced-symbolic"
#define EMBLEM_SYNCING "emblem-drivesync-syncing-symbolic"
#define EMBLEM_PENDING "emblem-drivesync-pending-symbolic"
#define EMBLEM_ATTENTION "emblem-drivesync-attention-symbolic"
#define EMBLEM_REMOTE "emblem-drivesync-remote-symbolic"
#define EMBLEM_INACTIVE "emblem-drivesync-inactive-symbolic"
static GHashTable *states;
static guint status_signal, provider_signal;
/* Roots on which the user wants no status, also remembered while DriveSync is not running. */
static GHashTable *hidden;
static guint64 status_revision, provider_revision;
static gboolean status_ready;
static gboolean online;
static gboolean roots_ready;
static gboolean active = TRUE;
static guint watch_id, signal_id;
static GDBusConnection *connection;
static gchar *owner;
static gchar **roots;
static guint64 generation;
static GCancellable *cancel;
/* state NULL records that DriveSync has no details for a path, so it is not queried again. */
typedef struct {
    gchar *state, *availability; gdouble progress;
    /* The item last presented with this path. Nautilus keeps it, and its emblem, when the file is
       renamed, as at the end of a download, and does not ask for the new name by itself. */
    GWeakRef item;
    gboolean gone;
} FileState;
#define FILE_CACHE_LIMIT 8192
static GHashTable *file_states, *file_pending;
static guint file_flush, file_signal, file_recheck;
static guint64 file_revision;
static gboolean file_request_busy;
static void file_free(gpointer value) { FileState *state = value; g_free(state->state); g_free(state->availability); g_weak_ref_clear(&state->item); g_free(state); }
static void queue_file(const gchar *path);
static void invalidate_file(const gchar *path) {
    GFile *location = g_file_new_for_path(path);
    NautilusFileInfo *info = nautilus_file_info_lookup(location);
    if (info) { nautilus_file_info_invalidate_extension_info(info); g_object_unref(info); }
    g_object_unref(location);
}
/* The presented item of a path that lost its details, when it now has another name. */
static NautilusFileInfo *renamed_item(const gchar *path, FileState *state) {
    NautilusFileInfo *info = g_weak_ref_get(&state->item);
    if (!info) return NULL;
    GFile *location = nautilus_file_info_get_location(info);
    gchar *current = location ? g_file_get_path(location) : NULL;
    gboolean renamed = current && strcmp(current, path) != 0;
    g_free(current); if (location) g_object_unref(location);
    if (!renamed) g_clear_object(&info);
    return info;
}
static gboolean redraw_renamed(const gchar *path, FileState *state) {
    NautilusFileInfo *info = renamed_item(path, state);
    if (!info) return FALSE;
    g_weak_ref_set(&state->item, NULL);
    state->gone = FALSE;
    nautilus_file_info_invalidate_extension_info(info);
    g_object_unref(info);
    return TRUE;
}
/* DriveSync can report the lost name before Nautilus notices the rename. */
static gboolean recheck_renamed(gpointer data) {
    (void)data; file_recheck = 0;
    if (!active || !file_states) return G_SOURCE_REMOVE;
    GHashTableIter iter; gpointer key, value;
    g_hash_table_iter_init(&iter, file_states);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        FileState *state = value;
        if (state->gone) redraw_renamed(key, state);
        state->gone = FALSE;
    }
    return G_SOURCE_REMOVE;
}
typedef struct { guint64 generation; gchar **paths; } FileRequest;
/* Stores a presented value and redraws the item only when it differs. */
static void set_file_state(const gchar *path, const gchar *state, const gchar *availability, gdouble progress) {
    FileState *previous = g_hash_table_lookup(file_states, path);
    if (previous && !g_strcmp0(previous->state, state) && !g_strcmp0(previous->availability, availability) && previous->progress == progress) return;
    FileState *next = previous;
    if (!next) {
        next = g_new0(FileState, 1);
        g_hash_table_insert(file_states, g_strdup(path), next);
    }
    g_free(next->state); g_free(next->availability);
    next->state = g_strdup(state); next->availability = g_strdup(availability); next->progress = progress;
    next->gone = state == NULL;
    if (state || !redraw_renamed(path, next)) invalidate_file(path);
    if (next->gone && !file_recheck) file_recheck = g_timeout_add(1000, recheck_renamed, NULL);
}
static void apply_file_states(GVariant *value, gchar **paths) {
    GHashTable *received = g_hash_table_new(g_str_hash, g_str_equal);
    GVariantIter *iter;
    const gchar *path, *state, *availability;
    gdouble progress;
    g_variant_get(value, "(a(sssd))", &iter);
    while (g_variant_iter_next(iter, "(&s&s&sd)", &path, &state, &availability, &progress)) {
        if (!g_strv_contains((const gchar *const *)paths, path) || !ds_in_root(path) || !*state) continue;
        g_hash_table_add(received, (gpointer)path);
        set_file_state(path, state, availability, progress);
    }
    // Omitted paths have no details; remember that instead of asking again on every redraw.
    for (gchar **p = paths; *p; ++p)
        if (!g_hash_table_contains(received, *p) && g_hash_table_contains(file_states, *p))
            set_file_state(*p, NULL, NULL, -1);
    g_hash_table_unref(received);
    g_variant_iter_free(iter);
}
/* DriveSync pushes only entries whose presentation changed for paths it was asked about. */
static void file_states_changed(GDBusConnection *c, const gchar *sender, const gchar *object,
    const gchar *iface, const gchar *signal, GVariant *params, gpointer data) {
    (void)c; (void)object; (void)iface; (void)signal; (void)data;
    if (!active || !file_states || g_strcmp0(sender, owner) != 0 || !g_variant_is_of_type(params, G_VARIANT_TYPE("(ta(sssd))"))) return;
    guint64 revision;
    GVariantIter *iter;
    const gchar *path, *state, *availability;
    gdouble progress;
    g_variant_get(params, "(ta(sssd))", &revision, &iter);
    if (revision > file_revision) {
        file_revision = revision;
        while (g_variant_iter_next(iter, "(&s&s&sd)", &path, &state, &availability, &progress))
            if (g_hash_table_contains(file_states, path) && ds_in_root(path))
                set_file_state(path, *state ? state : NULL, *state ? availability : NULL, *state ? progress : -1);
    }
    g_variant_iter_free(iter);
}
static void file_reply(GObject *source, GAsyncResult *result, gpointer data) {
    FileRequest *request = data;
    GVariant *value = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (active && request->generation == generation) file_request_busy = FALSE;
    if (value && active && request->generation == generation && file_states)
        apply_file_states(value, request->paths);
    if (value) g_variant_unref(value);
    g_strfreev(request->paths); g_free(request);
}
static gboolean flush_files(gpointer data) {
    (void)data; file_flush = 0;
    if (!active || !online || !connection || !owner || !file_pending) return G_SOURCE_REMOVE;
    if (file_request_busy) { file_flush = g_timeout_add(100, flush_files, NULL); return G_SOURCE_REMOVE; }
    GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
    GHashTableIter iter; gpointer key;
    g_hash_table_iter_init(&iter, file_pending);
    while (paths->len < 256 && g_hash_table_iter_next(&iter, &key, NULL)) {
        g_ptr_array_add(paths, g_strdup(key)); g_hash_table_iter_remove(&iter);
    }
    if (paths->len) {
        g_ptr_array_add(paths, NULL);
        FileRequest *request = g_new0(FileRequest, 1);
        request->generation = generation; request->paths = (gchar **)g_ptr_array_free(paths, FALSE);
        file_request_busy = TRUE;
        g_dbus_connection_call(connection, owner, OBJECT, IFACE, "GetFileStates", g_variant_new("(^as)", request->paths), G_VARIANT_TYPE("(a(sssd))"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, cancel, file_reply, request);
    } else g_ptr_array_free(paths, TRUE);
    if (g_hash_table_size(file_pending)) file_flush = g_timeout_add(100, flush_files, NULL);
    return G_SOURCE_REMOVE;
}
static void queue_file(const gchar *path) {
    if (!active || !online || !ds_in_root(path) || !file_pending || !file_states) return;
    g_hash_table_add(file_pending, g_strdup(path));
    if (!file_flush) file_flush = g_timeout_add(100, flush_files, NULL);
}
/* Drops details of items Nautilus no longer holds, keeping memory bounded without polling. */
static void prune_files(void) {
    GHashTableIter iter; gpointer key;
    g_hash_table_iter_init(&iter, file_states);
    while (g_hash_table_iter_next(&iter, &key, NULL)) {
        GFile *location = g_file_new_for_path(key);
        NautilusFileInfo *info = nautilus_file_info_lookup(location);
        if (info) g_object_unref(info);
        else g_hash_table_iter_remove(&iter);
        g_object_unref(location);
    }
}

static void invalidate(gchar **paths) {
    if (!paths) return;
    for (gchar **p = paths; *p; ++p) {
        GFile *location = g_file_new_for_path(*p);
        NautilusFileInfo *info = nautilus_file_info_lookup(location);
        if (info) {
            nautilus_file_info_invalidate_extension_info(info);
            g_object_unref(info);
        }
        g_object_unref(location);
    }
}
static GFile *cache_file(void) {
    gchar *path = g_build_filename(g_get_user_cache_dir(), "drivesync-nautilus-roots", NULL);
    GFile *file = g_file_new_for_path(path);
    g_free(path);
    return file;
}
static gboolean cache_busy, cache_dirty;
static void save_cache(void);
static void cache_done(GObject *source, GAsyncResult *result, gpointer data) {
    g_file_replace_contents_finish(G_FILE(source), result, NULL, NULL);
    g_bytes_unref(data);
    cache_busy = FALSE;
    if (active && cache_dirty) { cache_dirty = FALSE; save_cache(); }
}
static void save_cache(void) {
    if (cache_busy) { cache_dirty = TRUE; return; }
    cache_busy = TRUE;
    // A root without a status needs nothing before DriveSync is back.
    g_autoptr(GPtrArray) kept = g_ptr_array_new();
    for (gchar **p = roots; p && *p; ++p)
        if (!hidden || !g_hash_table_contains(hidden, *p)) g_ptr_array_add(kept, *p);
    GVariant *v = g_variant_ref_sink(g_variant_new_strv((const gchar *const *)kept->pdata, kept->len));
    gchar *serialized = g_variant_print(v, TRUE);
    GBytes *bytes = g_bytes_new_take(serialized, strlen(serialized));
    GFile *file = cache_file();
    g_file_replace_contents_bytes_async(file, bytes, NULL, FALSE,
        G_FILE_CREATE_PRIVATE | G_FILE_CREATE_REPLACE_DESTINATION, NULL, cache_done, bytes);
    g_object_unref(file);
    g_variant_unref(v);
}
static gboolean same_paths(gchar **left, gchar **right) {
    return left && right && g_strv_equal((const gchar *const *)left, (const gchar *const *)right);
}
static void check_roots(GTask *task, gpointer source, gpointer data, GCancellable *cancellable) {
    (void)source; (void)cancellable;
    g_autoptr(GStrvBuilder) connected = g_strv_builder_new();
    for (gchar **p = data; *p; ++p) if (logos_connected(*p)) g_strv_builder_add(connected, *p);
    g_task_return_pointer(task, g_strv_builder_end(connected), (GDestroyNotify)g_strfreev);
}
/* While DriveSync is not running, only folders that are still connected are its roots. */
static void roots_checked(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source;
    gboolean loaded = GPOINTER_TO_INT(data);
    gchar **checked = g_task_get_task_data(G_TASK(result));
    gchar **connected = g_task_propagate_pointer(G_TASK(result), NULL);
    // Roots published in the meantime are newer.
    if (!connected || !active || online || (loaded ? roots != NULL : !same_paths(roots, checked))) { g_strfreev(connected); return; }
    gboolean changed = !same_paths(checked, connected);
    gchar **old = roots;
    roots = connected;
    ds_replace(0, (const char *const *)roots);
    if (changed) save_cache();
    invalidate(old);
    invalidate(roots);
    g_strfreev(old);
}
static void start_check(gchar **paths, gboolean loaded) {
    GTask *task = g_task_new(NULL, NULL, roots_checked, GINT_TO_POINTER(loaded));
    g_task_set_task_data(task, paths, (GDestroyNotify)g_strfreev);
    g_task_run_in_thread(task, check_roots);
    g_object_unref(task);
}
static void load_done(GObject *source, GAsyncResult *result, gpointer data) {
    (void)data;
    gchar *contents = NULL;
    if (g_file_load_contents_finish(G_FILE(source), result, &contents, NULL, NULL, NULL)) {
        if (active && !roots) {
            GVariant *v = g_variant_parse(G_VARIANT_TYPE("as"), contents, NULL, NULL, NULL);
            if (v) {
                start_check(g_variant_dup_strv(v, NULL), TRUE);
                g_variant_unref(v);
            }
        }
        g_free(contents);
    }
}
static void apply(GVariant *value) {
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE("(tas)"))) return;
    guint64 revision;
    gchar **next;
    g_variant_get(value, "(t^as)", &revision, &next);
    if (ds_replace(revision, (const char *const *)next)) {
        gchar **old = roots;
        roots = next;
        roots_ready = TRUE;
        if (file_states) {
            GHashTableIter iter; gpointer key;
            g_hash_table_iter_init(&iter, file_states);
            while (g_hash_table_iter_next(&iter, &key, NULL)) invalidate_file(key);
            g_hash_table_remove_all(file_states);
        }
        if (file_pending) g_hash_table_remove_all(file_pending);
        save_cache();
        invalidate(old);
        invalidate(roots);
        g_strfreev(old);
    } else g_strfreev(next);
}
static void clear_service(void) {
    ++generation;
    if (cancel) g_cancellable_cancel(cancel);
    g_clear_object(&cancel);
    if (connection && signal_id) g_dbus_connection_signal_unsubscribe(connection, signal_id);
    if (connection && status_signal) g_dbus_connection_signal_unsubscribe(connection, status_signal);
    if (connection && provider_signal) g_dbus_connection_signal_unsubscribe(connection, provider_signal);
    provider_signal = 0;
    provider_revision = 0;
    logos_offline();
    if (connection && file_signal) g_dbus_connection_signal_unsubscribe(connection, file_signal);
    status_signal = 0;
    file_signal = 0;
    file_revision = 0;
    signal_id = 0;
    g_clear_object(&connection);
    g_clear_pointer(&owner, g_free);
    ds_reset();
    online = FALSE;
    file_request_busy = FALSE;
    roots_ready = FALSE;
    status_ready = FALSE;
    if (states) g_hash_table_remove_all(states);
    if (file_states) {
        GHashTableIter iter; gpointer key;
        g_hash_table_iter_init(&iter, file_states);
        while (g_hash_table_iter_next(&iter, &key, NULL)) invalidate_file(key);
        g_hash_table_remove_all(file_states);
    }
    if (file_pending) g_hash_table_remove_all(file_pending);
    if (roots) ds_replace(0, (const char *const *)roots);
    invalidate(roots);
}
static void reply(GObject *source, GAsyncResult *result, gpointer data) {
    guint64 requested = *(guint64 *)data;
    g_free(data);
    GError *error = NULL;
    GVariant *value = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    if (value && requested == generation) apply(value);
    if (value) g_variant_unref(value);
    g_clear_error(&error);
}
static void changed(GDBusConnection *c, const gchar *sender, const gchar *path,
                    const gchar *iface, const gchar *signal, GVariant *params, gpointer data) {
    (void)c; (void)path; (void)iface; (void)signal; (void)data;
    if (active && owner && g_strcmp0(sender, owner) == 0) apply(params);
}
static gboolean update_hidden(void) {
    GHashTable *next = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GHashTableIter iter; gpointer path, state;
    g_hash_table_iter_init(&iter, states);
    while (g_hash_table_iter_next(&iter, &path, &state))
        if (g_strcmp0(state, "hidden") == 0) g_hash_table_add(next, g_strdup(path));
    gboolean changed = g_hash_table_size(next) != (hidden ? g_hash_table_size(hidden) : 0);
    g_hash_table_iter_init(&iter, next);
    while (!changed && g_hash_table_iter_next(&iter, &path, NULL)) changed = !g_hash_table_contains(hidden, path);
    if (hidden) g_hash_table_unref(hidden);
    hidden = next;
    return changed;
}
static void apply_status(GVariant *value) {
    guint64 revision;
    GVariantIter *iter;
    const gchar *path, *state;
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE("(ta{ss})"))) return;
    g_variant_get(value, "(ta{ss})", &revision, &iter);
    if (!status_ready || revision >= status_revision) {
        status_revision = revision;
        status_ready = TRUE;
        g_hash_table_remove_all(states);
        while (g_variant_iter_next(iter, "{&s&s}", &path, &state))
            g_hash_table_replace(states, g_strdup(path), g_strdup(state));
        if (update_hidden() && roots_ready) save_cache();
        invalidate(roots);
    }
    g_variant_iter_free(iter);
}
static void status_reply(GObject *source, GAsyncResult *result, gpointer data) {
    guint64 requested = *(guint64 *)data;
    g_free(data);
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (v && requested == generation) apply_status(v);
    if (v) g_variant_unref(v);
}
static void status_changed(GDBusConnection *c, const gchar *sender, const gchar *path,
    const gchar *iface, const gchar *signal, GVariant *params, gpointer data) {
    (void)c; (void)path; (void)iface; (void)signal; (void)data;
    if (g_strcmp0(sender, owner) == 0) apply_status(params);
}
static void apply_providers(GVariant *value) {
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE("(ta{ss})"))) return;
    guint64 revision;
    g_autoptr(GVariant) providers = NULL;
    g_variant_get(value, "(t@a{ss})", &revision, &providers);
    if (revision < provider_revision) return;
    provider_revision = revision;
    logos_apply(providers);
}
/* A DriveSync without this method leaves the folders as they are. */
static void providers_reply(GObject *source, GAsyncResult *result, gpointer data) {
    guint64 requested = *(guint64 *)data;
    g_free(data);
    GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (v && active && requested == generation) apply_providers(v);
    if (v) g_variant_unref(v);
}
static void providers_changed(GDBusConnection *c, const gchar *sender, const gchar *path,
    const gchar *iface, const gchar *signal, GVariant *params, gpointer data) {
    (void)c; (void)path; (void)iface; (void)signal; (void)data;
    if (active && owner && g_strcmp0(sender, owner) == 0) apply_providers(params);
}
static void appeared(GDBusConnection *c, const gchar *name, const gchar *unique, gpointer data) {
    (void)name; (void)data;
    if (!active) return;
    clear_service();
    connection = g_object_ref(c);
    owner = g_strdup(unique);
    cancel = g_cancellable_new();
    online = TRUE;
    invalidate(roots);
    status_signal = g_dbus_connection_signal_subscribe(c, unique, IFACE, "RootStatesChanged", OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, status_changed, NULL, NULL);
    file_signal = g_dbus_connection_signal_subscribe(c, unique, IFACE, "FileStatesChanged", OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, file_states_changed, NULL, NULL);
    guint64 *status_requested = g_new(guint64, 1);
    *status_requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetRootStates", NULL, G_VARIANT_TYPE("(ta{ss})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, status_reply, status_requested);
    provider_signal = g_dbus_connection_signal_subscribe(c, unique, IFACE, "RootProvidersChanged", OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, providers_changed, NULL, NULL);
    guint64 *providers_requested = g_new(guint64, 1);
    *providers_requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetRootProviders", NULL, G_VARIANT_TYPE("(ta{ss})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, providers_reply, providers_requested);
    signal_id = g_dbus_connection_signal_subscribe(c, unique, IFACE, "SyncRootsChanged",
        OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, changed, NULL, NULL);
    guint64 *requested = g_new(guint64, 1);
    *requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetSyncRoots", NULL,
        G_VARIANT_TYPE("(tas)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, reply, requested);
}
static void vanished(GDBusConnection *c, const gchar *name, gpointer data) {
    (void)c; (void)name; (void)data;
    if (!active) return;
    clear_service();
    logos_check();
    if (roots) start_check(g_strdupv(roots), FALSE);
}
static gchar *root_path(NautilusFileInfo *info) {
    if (!active || !nautilus_file_info_is_directory(info) || nautilus_file_info_is_gone(info)) return NULL;
    GFile *location = nautilus_file_info_get_location(info);
    if (!location) return NULL;
    gchar *path = g_file_get_path(location);
    gboolean result = ds_is_root(path);
    g_object_unref(location);
    if (!result) g_clear_pointer(&path, g_free);
    return path;
}
typedef struct { const gchar *emblem, *label, *action; } Presentation;
static Presentation presentation(const gchar *path) {
    const gchar *state = states && status_ready && roots_ready ? g_hash_table_lookup(states, path) : NULL;
    if (hidden && g_hash_table_contains(hidden, path)) return (Presentation){NULL, "Open DriveSync", "open"};
    if (!online) return (Presentation){EMBLEM_INACTIVE, "DriveSync is not running", "open"};
    if (g_strcmp0(state, "synced") == 0) return (Presentation){EMBLEM_SYNCED, "Files synchronized — Open DriveSync", "open"};
    if (g_strcmp0(state, "syncing") == 0) return (Presentation){EMBLEM_SYNCING, "Synchronizing — Open DriveSync", "open"};
    if (g_strcmp0(state, "checking") == 0) return (Presentation){EMBLEM, "Checking files — Open DriveSync", "open"};
    if (g_strcmp0(state, "pending") == 0) return (Presentation){EMBLEM_PENDING, "Resolve problems in DriveSync", "problems"};
    if (g_strcmp0(state, "attention") == 0) return (Presentation){EMBLEM_ATTENTION, "Check synchronization in DriveSync", "problems"};
    return (Presentation){roots_ready ? EMBLEM : NULL, "Open DriveSync", "open"};
}
/* Descendants mark activity, problems, online-only files and synchronized local files; other states appear only in the column. */
static const gchar *file_emblem(const FileState *state) {
    if (g_strcmp0(state->state, "syncing") == 0) return EMBLEM_SYNCING;
    if (g_strcmp0(state->state, "conflict") == 0 || g_strcmp0(state->state, "attention") == 0) return EMBLEM_ATTENTION;
    if (g_strcmp0(state->availability, "remote-only") == 0) return EMBLEM_REMOTE;
    if (g_strcmp0(state->state, "synced") == 0 && g_strcmp0(state->availability, "local") == 0) return EMBLEM_SYNCED;
    return NULL;
}
/* Presentation of one descendant; unknown paths are queued for an asynchronous query. */
static gboolean describe_file(const gchar *file, NautilusFileInfo *info, const gchar **emblem, gchar **label) {
    if (!ds_in_root(file)) return FALSE;
    FileState *state = g_hash_table_lookup(file_states, file);
    if (!state) {
        if (g_hash_table_size(file_states) >= FILE_CACHE_LIMIT) prune_files();
        if (g_hash_table_size(file_states) >= FILE_CACHE_LIMIT) return FALSE;
        state = g_new0(FileState, 1); state->state = g_strdup("unverified"); state->availability = g_strdup("unknown"); state->progress = -1;
        g_hash_table_insert(file_states, g_strdup(file), state); queue_file(file);
    }
    g_weak_ref_set(&state->item, info);
    if (!state->state) return FALSE;
    *emblem = file_emblem(state);
    const gchar *text = g_strcmp0(state->state, "syncing") == 0 ? (g_strcmp0(state->availability, "remote-only") == 0 ? "Downloading" : "Synchronizing") :
        g_strcmp0(state->state, "conflict") == 0 ? "Conflict" :
        g_strcmp0(state->state, "attention") == 0 ? "Attention needed" :
        g_strcmp0(state->state, "waiting") == 0 ? "Waiting" :
        g_strcmp0(state->state, "synced") == 0 ? (g_strcmp0(state->availability, "remote-only") == 0 ? "Available online" : "Synchronized") : "Checking";
    *label = state->progress >= 0 ? g_strdup_printf("%s (%.0f%%)", text, state->progress * 100) : g_strdup(text);
    return TRUE;
}
typedef struct { GObject parent; } DriveSyncProvider;
typedef struct { GObjectClass parent; } DriveSyncProviderClass;
static void info_init(NautilusInfoProviderInterface *iface);
static void menu_init(NautilusMenuProviderInterface *iface);
static void columns_init(NautilusColumnProviderInterface *iface);
G_DEFINE_DYNAMIC_TYPE_EXTENDED(DriveSyncProvider, drivesync_provider, G_TYPE_OBJECT, 0,
    G_IMPLEMENT_INTERFACE_DYNAMIC(NAUTILUS_TYPE_INFO_PROVIDER, info_init)
    G_IMPLEMENT_INTERFACE_DYNAMIC(NAUTILUS_TYPE_MENU_PROVIDER, menu_init)
    G_IMPLEMENT_INTERFACE_DYNAMIC(NAUTILUS_TYPE_COLUMN_PROVIDER, columns_init))
static NautilusOperationResult update(NautilusInfoProvider *provider, NautilusFileInfo *info,
    GClosure *closure, NautilusOperationHandle **handle) {
    (void)provider; (void)closure; (void)handle;
    gchar *path = root_path(info);
    if (path) { Presentation p = presentation(path); if (p.emblem) nautilus_file_info_add_emblem(info, p.emblem); g_free(path); }
    else if (active && online && file_states) {
        GFile *location = nautilus_file_info_get_location(info);
        gchar *file = location ? g_file_get_path(location) : NULL;
        const gchar *emblem = NULL; gchar *label = NULL;
        if (file && describe_file(file, info, &emblem, &label)) {
            if (emblem) nautilus_file_info_add_emblem(info, emblem);
            nautilus_file_info_add_string_attribute(info, "drivesync::status", label);
        }
        g_free(label); g_free(file); if (location) g_object_unref(location);
    }
    return NAUTILUS_OPERATION_COMPLETE;
}
static void launch_app(void) {
    GAppInfo *app = G_APP_INFO(g_desktop_app_info_new("com.rtosta.DriveSync.desktop"));
    if (!app) return;
    g_app_info_launch(app, NULL, NULL, NULL);
    g_object_unref(app);
}
static void open_reply(GObject *source, GAsyncResult *result, gpointer data) {
    guint64 requested = *(guint64 *)data;
    g_free(data);
    GVariant *value = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (!value && active && requested == generation) launch_app();
    if (value) g_variant_unref(value);
}
static void activate(NautilusMenuItem *item, gpointer data) {
    (void)data;
    if (!active) return;
    const gchar *path = g_object_get_data(G_OBJECT(item), "root");
    if (online && connection && owner && path && roots_ready && status_ready) {
        guint64 *requested = g_new(guint64, 1);
        *requested = generation;
        g_dbus_connection_call(connection, owner, OBJECT, IFACE, "OpenRoot", g_variant_new("(ss)", path, presentation(path).action), G_VARIANT_TYPE("()"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, open_reply, requested);
    } else launch_app();
}
static GList *root_menu(NautilusFileInfo *info) {
    gchar *path = root_path(info);
    if (!path) return NULL;
    Presentation p = presentation(path);
    NautilusMenuItem *item = nautilus_menu_item_new("DriveSync::Open", p.label,
        p.label, "com.rtosta.DriveSync");
    g_object_set_data_full(G_OBJECT(item), "root", path, g_free);
    g_signal_connect(item, "activate", G_CALLBACK(activate), NULL);
    return g_list_append(NULL, item);
}
static GList *menu(NautilusMenuProvider *provider, GList *files) {
    (void)provider;
    return files && !files->next ? root_menu(files->data) : NULL;
}
static GList *background_menu(NautilusMenuProvider *provider, NautilusFileInfo *folder) {
    (void)provider;
    return root_menu(folder);
}
static GList *columns(NautilusColumnProvider *provider) {
    (void)provider;
    NautilusColumn *column = nautilus_column_new("DriveSync::Status", "drivesync::status", "DriveSync", "Synchronization state and transfer progress reported by DriveSync");
    return g_list_append(NULL, column);
}
static void columns_init(NautilusColumnProviderInterface *iface) { iface->get_columns = columns; }
static void info_init(NautilusInfoProviderInterface *iface) { iface->update_file_info = update; }
static void menu_init(NautilusMenuProviderInterface *iface) { iface->get_file_items = menu; iface->get_background_items = background_menu; }
static void drivesync_provider_init(DriveSyncProvider *self) { (void)self; }
static void drivesync_provider_class_init(DriveSyncProviderClass *klass) { (void)klass; }
static void drivesync_provider_class_finalize(DriveSyncProviderClass *klass) { (void)klass; }
G_MODULE_EXPORT void nautilus_module_initialize(GTypeModule *module) {
    active = TRUE;
    drivesync_provider_register_type(module);
    /* Async callbacks must remain executable for the process lifetime. */
    g_type_module_use(module);
    states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    file_pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GFile *file = cache_file();
    g_file_load_contents_async(file, NULL, load_done, NULL);
    g_object_unref(file);
    logos_start();
    watch_id = g_bus_watch_name(G_BUS_TYPE_SESSION, BUS, G_BUS_NAME_WATCHER_FLAGS_NONE,
        appeared, vanished, NULL, NULL);
}
G_MODULE_EXPORT void nautilus_module_shutdown(void) {
    if (watch_id) g_bus_unwatch_name(watch_id);
    watch_id = 0;
    active = FALSE;
    if (file_flush) { g_source_remove(file_flush); file_flush = 0; }
    if (file_recheck) { g_source_remove(file_recheck); file_recheck = 0; }
    clear_service();
    logos_stop();
    g_clear_pointer(&file_states, g_hash_table_unref);
    g_clear_pointer(&file_pending, g_hash_table_unref);
    g_clear_pointer(&roots, g_strfreev);
    g_clear_pointer(&states, g_hash_table_unref);
    g_clear_pointer(&hidden, g_hash_table_unref);
    ds_reset();
}
G_MODULE_EXPORT void nautilus_module_list_types(const GType **types, int *count) {
    static GType type;
    type = drivesync_provider_get_type();
    *types = &type;
    *count = 1;
}

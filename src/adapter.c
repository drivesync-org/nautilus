/* Native ABI and GLib asynchronous transport. Rust owns root classification. */
#include <nautilus-extension.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <gmodule.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

extern void ds_reset(void);
extern bool ds_replace(uint64_t revision, const char *const *paths);
extern bool ds_is_root(const char *path);

#define BUS "com.rtosta.DriveSync.Desktop"
#define OBJECT "/com/rtosta/DriveSync/Files"
#define IFACE "com.rtosta.DriveSync.Files1"
#define EMBLEM "emblem-drivesync"
static GHashTable *states;
static guint status_signal;
static guint64 status_revision;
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
    GVariant *v = g_variant_ref_sink(g_variant_new_strv((const gchar *const *)roots, -1));
    gchar *serialized = g_variant_print(v, TRUE);
    GBytes *bytes = g_bytes_new_take(serialized, strlen(serialized));
    GFile *file = cache_file();
    g_file_replace_contents_bytes_async(file, bytes, NULL, FALSE,
        G_FILE_CREATE_PRIVATE | G_FILE_CREATE_REPLACE_DESTINATION, NULL, cache_done, bytes);
    g_object_unref(file);
    g_variant_unref(v);
}
static void load_done(GObject *source, GAsyncResult *result, gpointer data) {
    (void)data;
    gchar *contents = NULL;
    if (g_file_load_contents_finish(G_FILE(source), result, &contents, NULL, NULL, NULL)) {
        if (active && !roots) {
            GVariant *v = g_variant_parse(G_VARIANT_TYPE("as"), contents, NULL, NULL, NULL);
            if (v) {
                roots = g_variant_dup_strv(v, NULL);
                ds_replace(0, (const char *const *)roots);
                invalidate(roots);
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
    status_signal = 0;
    signal_id = 0;
    g_clear_object(&connection);
    g_clear_pointer(&owner, g_free);
    ds_reset();
    online = FALSE;
    roots_ready = FALSE;
    status_ready = FALSE;
    if (states) g_hash_table_remove_all(states);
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
    guint64 *status_requested = g_new(guint64, 1);
    *status_requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetRootStates", NULL, G_VARIANT_TYPE("(ta{ss})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, status_reply, status_requested);
    signal_id = g_dbus_connection_signal_subscribe(c, unique, IFACE, "SyncRootsChanged",
        OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, changed, NULL, NULL);
    guint64 *requested = g_new(guint64, 1);
    *requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetSyncRoots", NULL,
        G_VARIANT_TYPE("(tas)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, reply, requested);
}
static void vanished(GDBusConnection *c, const gchar *name, gpointer data) {
    (void)c; (void)name; (void)data;
    if (active) clear_service();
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
    if (!online) return (Presentation){"emblem-drivesync-inactive", "DriveSync is not running", "open"};
    if (g_strcmp0(state, "synced") == 0) return (Presentation){"emblem-drivesync-synced", "Files synchronized — Open DriveSync", "open"};
    if (g_strcmp0(state, "pending") == 0) return (Presentation){"emblem-drivesync-pending", "Resolve problems in DriveSync", "problems"};
    if (g_strcmp0(state, "attention") == 0) return (Presentation){"emblem-drivesync-attention", "Check synchronization in DriveSync", "problems"};
    return (Presentation){roots_ready ? EMBLEM : NULL, "Open DriveSync", "open"};
}
typedef struct { GObject parent; } DriveSyncProvider;
typedef struct { GObjectClass parent; } DriveSyncProviderClass;
static void info_init(NautilusInfoProviderInterface *iface);
static void menu_init(NautilusMenuProviderInterface *iface);
G_DEFINE_DYNAMIC_TYPE_EXTENDED(DriveSyncProvider, drivesync_provider, G_TYPE_OBJECT, 0,
    G_IMPLEMENT_INTERFACE_DYNAMIC(NAUTILUS_TYPE_INFO_PROVIDER, info_init)
    G_IMPLEMENT_INTERFACE_DYNAMIC(NAUTILUS_TYPE_MENU_PROVIDER, menu_init))
static NautilusOperationResult update(NautilusInfoProvider *provider, NautilusFileInfo *info,
    GClosure *closure, NautilusOperationHandle **handle) {
    (void)provider; (void)closure; (void)handle;
    gchar *path = root_path(info);
    if (path) { Presentation p = presentation(path); if (p.emblem) nautilus_file_info_add_emblem(info, p.emblem); g_free(path); }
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
    GFile *file = cache_file();
    g_file_load_contents_async(file, NULL, load_done, NULL);
    g_object_unref(file);
    watch_id = g_bus_watch_name(G_BUS_TYPE_SESSION, BUS, G_BUS_NAME_WATCHER_FLAGS_NONE,
        appeared, vanished, NULL, NULL);
}
G_MODULE_EXPORT void nautilus_module_shutdown(void) {
    if (watch_id) g_bus_unwatch_name(watch_id);
    watch_id = 0;
    active = FALSE;
    clear_service();
    g_clear_pointer(&roots, g_strfreev);
    g_clear_pointer(&states, g_hash_table_unref);
    ds_reset();
}
G_MODULE_EXPORT void nautilus_module_list_types(const GType **types, int *count) {
    static GType type;
    type = drivesync_provider_get_type();
    *types = &type;
    *count = 1;
}

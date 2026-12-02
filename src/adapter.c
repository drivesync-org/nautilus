/* Native ABI and GLib asynchronous transport. Rust owns root classification. */
#include <nautilus-extension.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <gmodule.h>
#include <stdbool.h>
#include <stdint.h>

extern void ds_reset(void);
extern bool ds_replace(uint64_t revision, const char *const *paths);
extern bool ds_is_root(const char *path);

#define BUS "com.rtosta.DriveSync.Desktop"
#define OBJECT "/com/rtosta/DriveSync/Files"
#define IFACE "com.rtosta.DriveSync.Files1"
#define EMBLEM "emblem-drivesync"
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
static void apply(GVariant *value) {
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE("(tas)"))) return;
    guint64 revision;
    gchar **next;
    g_variant_get(value, "(t^as)", &revision, &next);
    if (ds_replace(revision, (const char *const *)next)) {
        gchar **old = roots;
        roots = next;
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
    signal_id = 0;
    g_clear_object(&connection);
    g_clear_pointer(&owner, g_free);
    ds_reset();
    gchar **old = roots;
    roots = NULL;
    invalidate(old);
    g_strfreev(old);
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
    if (g_strcmp0(sender, owner) == 0) apply(params);
}
static void appeared(GDBusConnection *c, const gchar *name, const gchar *unique, gpointer data) {
    (void)name; (void)data;
    clear_service();
    connection = g_object_ref(c);
    owner = g_strdup(unique);
    cancel = g_cancellable_new();
    signal_id = g_dbus_connection_signal_subscribe(c, unique, IFACE, "SyncRootsChanged",
        OBJECT, NULL, G_DBUS_SIGNAL_FLAGS_NONE, changed, NULL, NULL);
    guint64 *requested = g_new(guint64, 1);
    *requested = generation;
    g_dbus_connection_call(c, unique, OBJECT, IFACE, "GetSyncRoots", NULL,
        G_VARIANT_TYPE("(tas)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, cancel, reply, requested);
}
static void vanished(GDBusConnection *c, const gchar *name, gpointer data) {
    (void)c; (void)name; (void)data;
    clear_service();
}
static gboolean managed(NautilusFileInfo *info) {
    if (!nautilus_file_info_is_directory(info) || nautilus_file_info_is_gone(info)) return FALSE;
    GFile *location = nautilus_file_info_get_location(info);
    if (!location) return FALSE;
    gchar *path = g_file_get_path(location);
    gboolean result = ds_is_root(path);
    g_free(path);
    g_object_unref(location);
    return result;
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
    if (managed(info)) nautilus_file_info_add_emblem(info, EMBLEM);
    return NAUTILUS_OPERATION_COMPLETE;
}
static void activate(NautilusMenuItem *item, gpointer data) {
    (void)item; (void)data;
    GAppInfo *app = G_APP_INFO(g_desktop_app_info_new("com.rtosta.DriveSync.desktop"));
    if (!app) return;
    GError *error = NULL;
    if (!g_app_info_launch(app, NULL, NULL, &error)) {
        g_warning("DriveSync launch failed: %s", error->message);
        g_clear_error(&error);
    }
    g_object_unref(app);
}
static GList *menu(NautilusMenuProvider *provider, GList *files) {
    (void)provider;
    if (!files || files->next || !managed(files->data)) return NULL;
    NautilusMenuItem *item = nautilus_menu_item_new("DriveSync::Open", "Open DriveSync",
        "Open DriveSync", "com.rtosta.DriveSync");
    g_signal_connect(item, "activate", G_CALLBACK(activate), NULL);
    return g_list_append(NULL, item);
}
static void info_init(NautilusInfoProviderInterface *iface) { iface->update_file_info = update; }
static void menu_init(NautilusMenuProviderInterface *iface) { iface->get_file_items = menu; }
static void drivesync_provider_init(DriveSyncProvider *self) { (void)self; }
static void drivesync_provider_class_init(DriveSyncProviderClass *klass) { (void)klass; }
static void drivesync_provider_class_finalize(DriveSyncProviderClass *klass) { (void)klass; }
G_MODULE_EXPORT void nautilus_module_initialize(GTypeModule *module) {
    drivesync_provider_register_type(module);
    /* Async callbacks must remain executable for the process lifetime. */
    g_type_module_use(module);
    watch_id = g_bus_watch_name(G_BUS_TYPE_SESSION, BUS, G_BUS_NAME_WATCHER_FLAGS_NONE,
        appeared, vanished, NULL, NULL);
}
G_MODULE_EXPORT void nautilus_module_shutdown(void) {
    if (watch_id) g_bus_unwatch_name(watch_id);
    watch_id = 0;
    clear_service();
}
G_MODULE_EXPORT void nautilus_module_list_types(const GType **types, int *count) {
    static GType type;
    type = drivesync_provider_get_type();
    *types = &type;
    *count = 1;
}

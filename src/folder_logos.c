/* Logo of the service on each root.
 *
 * Nautilus reads a folder's custom icon from the user's GVfs metadata. The icon file is the
 * folder of the current icon theme with the logo over it, in the color of the folder. A second attribute records the icon
 * set here, so an icon chosen or removed by the user is recognized and never replaced.
 * All file and metadata access happens in a worker thread, one job at a time. */
#include "folder_logos.h"
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <string.h>

extern char *ds_folder_icon(const char *provider, const char *folder, const char *color);
extern uint32_t ds_logo_color(uint32_t front, uint32_t back);
extern void ds_free(char *value);

#define ICON "metadata::custom-icon"
#define ICON_NAME "metadata::custom-icon-name"
#define OURS "metadata::drivesync-icon"
/* DriveSync publishes its folders gradually while it starts. A folder must be missing for this
   long before it loses its logo. */
#define REMOVAL_DELAY_SECONDS 3

/* Root path -> provider id, on the main context. NULL until the stored list is read. */
static GHashTable *wanted;
static GVariant *latest;
static gboolean running, again, started;
static guint removal;
static GtkIconTheme *theme;
static gulong theme_signal;

/* dropped: folders found disconnected, when the job checks for them. */
typedef struct { GHashTable *wanted, *dropped; GFile *folder; gchar color[8]; gboolean check; } Job;
static void job_free(gpointer data) {
    Job *job = data;
    if (job->wanted) g_hash_table_unref(job->wanted);
    if (job->dropped) g_hash_table_unref(job->dropped);
    g_clear_object(&job->folder);
    g_free(job);
}
static GHashTable *new_map(void) { return g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free); }
static gchar *data_path(const gchar *name) {
    return g_build_filename(g_get_user_data_dir(), "drivesync-nautilus", name, NULL);
}

/* The stored list names every folder that may carry a logo, also from earlier sessions. */
static GHashTable *read_list(void) {
    GHashTable *map = new_map();
    g_autofree gchar *path = data_path("folders");
    g_autofree gchar *text = NULL;
    if (!g_file_get_contents(path, &text, NULL, NULL)) return map;
    g_autoptr(GVariant) value = g_variant_parse(G_VARIANT_TYPE("a{ss}"), text, NULL, NULL, NULL);
    if (!value) return map;
    GVariantIter iter; gchar *folder, *provider;
    g_variant_iter_init(&iter, value);
    while (g_variant_iter_next(&iter, "{ss}", &folder, &provider)) g_hash_table_replace(map, folder, provider);
    return map;
}
static gboolean write_list(GHashTable *map) {
    GVariantBuilder builder; GHashTableIter iter; gpointer key, value;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("a{ss}"));
    g_hash_table_iter_init(&iter, map);
    while (g_hash_table_iter_next(&iter, &key, &value)) g_variant_builder_add(&builder, "{ss}", key, value);
    g_autoptr(GVariant) list = g_variant_ref_sink(g_variant_builder_end(&builder));
    g_autofree gchar *text = g_variant_print(list, TRUE);
    g_autofree gchar *path = data_path("folders");
    g_autofree gchar *directory = g_path_get_dirname(path);
    return g_mkdir_with_parents(directory, 0700) == 0
        && g_file_set_contents_full(path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
}

static gchar *folder_data_uri(GFile *folder) {
    g_autofree gchar *data = NULL; gsize size = 0;
    if (!folder || !g_file_load_contents(folder, NULL, &data, &size, NULL, NULL) || !size) return NULL;
    const gchar *type = size > 8 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8) ? "png"
        : g_strstr_len(data, size, "<svg") ? "svg+xml" : NULL;
    if (!type) return NULL;
    g_autofree gchar *encoded = g_base64_encode((const guchar *)data, size);
    return g_strdup_printf("data:image/%s;base64,%s", type, encoded);
}
/* The name carries the content's checksum because Nautilus caches icons by location. */
static gchar *write_icon(const gchar *provider, const gchar *folder, const gchar *color) {
    char *icon = ds_folder_icon(provider, folder, color);
    if (!icon) return NULL;
    g_autofree gchar *checksum = g_compute_checksum_for_string(G_CHECKSUM_SHA256, icon, -1);
    g_autofree gchar *name = g_strdup_printf("%s-%.16s.svg", provider, checksum);
    g_autofree gchar *path = data_path(name);
    gboolean ready = g_file_test(path, G_FILE_TEST_IS_REGULAR) || g_file_set_contents(path, icon, -1, NULL);
    ds_free(icon);
    return ready ? g_filename_to_uri(path, NULL, NULL) : NULL;
}

static const gchar *text(GFileInfo *info, const gchar *name) {
    return g_file_info_get_attribute_type(info, name) == G_FILE_ATTRIBUTE_TYPE_STRING ? g_file_info_get_attribute_string(info, name) : NULL;
}
static gboolean put(GFile *folder, const gchar *name, const gchar *value) {
    return g_file_set_attribute(folder, name, value ? G_FILE_ATTRIBUTE_TYPE_STRING : G_FILE_ATTRIBUTE_TYPE_INVALID,
        (gpointer)value, G_FILE_QUERY_INFO_NONE, NULL, NULL);
}
/* Nautilus does not follow metadata changes. Setting the folder's current permissions again is
   reported by its file monitor, which makes it read the icon; nothing in the folder changes. */
static void refresh(const gchar *path) {
    GStatBuf status;
    if (g_stat(path, &status) == 0) (void)!g_chmod(path, status.st_mode & 07777);
}
/* Whether the folder may still carry a logo from here. A NULL icon gives the folder its own
   icon back. */
static gboolean set_icon(const gchar *path, const gchar *icon) {
    g_autoptr(GFile) folder = g_file_new_for_path(path);
    g_autoptr(GFileInfo) info = g_file_query_info(folder, ICON "," ICON_NAME "," OURS, G_FILE_QUERY_INFO_NONE, NULL, NULL);
    if (!info) return TRUE; // Not mounted now, or removed.
    const gchar *current = text(info, ICON), *ours = text(info, OURS);
    gboolean untouched = ours && g_strcmp0(current, ours) == 0;
    if (!icon) {
        if (untouched && !put(folder, ICON, NULL)) return TRUE;
        if (untouched) refresh(path);
        return ours && !put(folder, OURS, NULL);
    }
    if (ours ? !untouched : current || text(info, ICON_NAME)) return ours != NULL;
    if (g_strcmp0(current, icon) == 0) return TRUE;
    if (!put(folder, OURS, icon)) return ours != NULL;
    if (put(folder, ICON, icon)) refresh(path);
    else put(folder, OURS, ours);
    return TRUE;
}
gboolean logos_connected(const gchar *path) {
    if (!g_file_test(path, G_FILE_TEST_IS_DIR)) return TRUE; // Not mounted now, or removed.
    g_autofree gchar *private = g_build_filename(path, ".drivesync", NULL);
    g_autoptr(GError) error = NULL;
    g_autoptr(GDir) dir = g_dir_open(private, 0, &error);
    if (!dir) return !g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    const gchar *name;
    while ((name = g_dir_read_name(dir)))
        if (g_str_has_prefix(name, "root-") && g_str_has_suffix(name, ".json")) return TRUE;
    return FALSE;
}
static void remove_unused_icons(GHashTable *used) {
    g_autofree gchar *directory = data_path(NULL);
    g_autoptr(GDir) dir = g_dir_open(directory, 0, NULL);
    const gchar *name;
    while (dir && (name = g_dir_read_name(dir))) {
        if (!g_str_has_suffix(name, ".svg")) continue;
        g_autofree gchar *path = data_path(name);
        g_autofree gchar *uri = g_filename_to_uri(path, NULL, NULL);
        if (uri && !g_hash_table_contains(used, uri)) g_unlink(path);
    }
}
static void work(GTask *task, gpointer source, gpointer data, GCancellable *cancellable) {
    (void)source; (void)cancellable;
    Job *job = data;
    GHashTable *stored = read_list();
    if (!job->wanted) { g_task_return_pointer(task, stored, (GDestroyNotify)g_hash_table_unref); return; }
    g_autofree gchar *folder = folder_data_uri(job->folder);
    GHashTableIter iter; gpointer path, provider;
    if (job->check) {
        job->dropped = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        g_hash_table_iter_init(&iter, job->wanted);
        while (g_hash_table_iter_next(&iter, &path, NULL)) {
            if (logos_connected(path)) continue;
            g_hash_table_add(job->dropped, g_strdup(path));
            g_hash_table_iter_remove(&iter);
        }
    }
    // Recorded before any folder changes, so that no logo is ever left without a record.
    g_autoptr(GHashTable) all = new_map();
    g_hash_table_iter_init(&iter, stored);
    while (g_hash_table_iter_next(&iter, &path, &provider)) g_hash_table_replace(all, g_strdup(path), g_strdup(provider));
    g_hash_table_iter_init(&iter, job->wanted);
    while (g_hash_table_iter_next(&iter, &path, &provider)) g_hash_table_replace(all, g_strdup(path), g_strdup(provider));
    g_hash_table_unref(stored);
    if (!g_hash_table_size(all)) { g_task_return_pointer(task, NULL, NULL); return; }
    // Without the theme's folder nothing can be drawn; what exists stays as it is.
    if ((!folder && g_hash_table_size(job->wanted)) || !write_list(all)) { g_task_return_pointer(task, NULL, NULL); return; }
    g_autoptr(GHashTable) icons = new_map();
    g_autoptr(GHashTable) used = g_hash_table_new(g_str_hash, g_str_equal);
    gboolean complete = TRUE;
    g_hash_table_iter_init(&iter, all);
    while (g_hash_table_iter_next(&iter, &path, &provider)) {
        const gchar *icon = NULL;
        if (g_hash_table_contains(job->wanted, path)) {
            if (!g_hash_table_contains(icons, provider)) g_hash_table_insert(icons, g_strdup(provider), write_icon(provider, folder, job->color));
            icon = g_hash_table_lookup(icons, provider);
            if (icon) g_hash_table_add(used, (gpointer)icon);
        }
        gboolean exists = g_file_test(path, G_FILE_TEST_IS_DIR);
        if (!set_icon(path, icon)) g_hash_table_iter_remove(&iter);
        else if (!exists) complete = FALSE;
    }
    write_list(all);
    // A folder that is not mounted now can still refer to an older icon.
    if (complete) remove_unused_icons(used);
    g_task_return_pointer(task, NULL, NULL);
}

/* Average color of the opaque pixels between two rows, over the given columns. */
static uint32_t area_color(cairo_surface_t *surface, int left, int right, int top, int bottom) {
    const unsigned char *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface);
    guint64 r = 0, g = 0, b = 0, count = 0;
    for (int y = top; y < bottom; y++) {
        const uint32_t *row = (const uint32_t *)(data + y * stride);
        for (int x = left; x < right; x++) {
            if (row[x] >> 24 != 255) continue;
            r += row[x] >> 16 & 255; g += row[x] >> 8 & 255; b += row[x] & 255; count++;
        }
    }
    if (!count) return 0x808080;
    return (uint32_t)(r / count) << 16 | (uint32_t)(g / count) << 8 | (uint32_t)(b / count);
}
/* The back of a folder shows at its top edge, in the tab; the logo goes on the front. */
static uint32_t folder_color(GdkPaintable *folder) {
    GtkSnapshot *snapshot = gtk_snapshot_new();
    gdk_paintable_snapshot(folder, snapshot, 128, 128);
    GskRenderNode *node = gtk_snapshot_free_to_node(snapshot);
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 128, 128);
    if (node) {
        cairo_t *cr = cairo_create(surface);
        gsk_render_node_draw(node, cr);
        cairo_destroy(cr);
        gsk_render_node_unref(node);
    }
    cairo_surface_flush(surface);
    const unsigned char *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface), top = 0;
    for (gboolean found = FALSE; top < 96 && !found; top += !found)
        for (int x = 0; x < 128 && !found; x++)
            found = ((const uint32_t *)(data + top * stride))[x] >> 24 == 255;
    uint32_t back = area_color(surface, 0, 128, top + 2, top + 8), front = area_color(surface, 48, 80, 60, 92);
    cairo_surface_destroy(surface);
    return ds_logo_color(front, back);
}

static void run(void);
static void finished(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source; (void)data;
    GHashTable *stored = g_task_propagate_pointer(G_TASK(result), NULL);
    running = FALSE;
    if (!started) { if (stored) g_hash_table_unref(stored); return; }
    Job *job = g_task_get_task_data(G_TASK(result));
    gboolean dropped = job->dropped && g_hash_table_size(job->dropped);
    if (dropped) {
        GHashTableIter iter; gpointer path;
        g_hash_table_iter_init(&iter, job->dropped);
        while (g_hash_table_iter_next(&iter, &path, NULL)) g_hash_table_remove(wanted, path);
    }
    if (stored) { wanted = stored; again = TRUE; }
    // DriveSync may have published its folders in the meantime.
    if ((stored || dropped) && latest) { GVariant *value = g_steal_pointer(&latest); logos_apply(value); g_variant_unref(value); }
    if (again) run();
}
static void run(void) {
    if (running) { again = TRUE; return; }
    running = TRUE; again = FALSE;
    Job *job = g_new0(Job, 1);
    if (wanted) {
        job->check = !latest;
        job->wanted = new_map();
        GHashTableIter iter; gpointer key, value;
        g_hash_table_iter_init(&iter, wanted);
        while (g_hash_table_iter_next(&iter, &key, &value)) g_hash_table_insert(job->wanted, g_strdup(key), g_strdup(value));
        if (theme && gtk_icon_theme_has_icon(theme, "folder")) {
            GtkIconPaintable *icon = gtk_icon_theme_lookup_icon(theme, "folder", NULL, 128, 2, GTK_TEXT_DIR_NONE, 0);
            job->folder = gtk_icon_paintable_get_file(icon);
            g_snprintf(job->color, sizeof job->color, "#%06x", folder_color(GDK_PAINTABLE(icon)));
            g_object_unref(icon);
        }
    }
    GTask *task = g_task_new(NULL, NULL, finished, NULL);
    g_task_set_task_data(task, job, job_free);
    g_task_run_in_thread(task, work);
    g_object_unref(task);
}
static void theme_changed(GtkIconTheme *changed, gpointer data) { (void)changed; (void)data; if (wanted) run(); }

static gboolean remove_missing(gpointer data) {
    (void)data; removal = 0;
    GHashTableIter iter; gpointer key;
    g_hash_table_iter_init(&iter, wanted);
    while (g_hash_table_iter_next(&iter, &key, NULL))
        if (!g_variant_lookup(latest, key, "&s", NULL)) g_hash_table_iter_remove(&iter);
    run();
    return G_SOURCE_REMOVE;
}
void logos_apply(GVariant *providers) {
    if (!started) return;
    g_variant_ref(providers);
    g_clear_pointer(&latest, g_variant_unref);
    latest = providers;
    if (!wanted) return;
    gboolean changed = FALSE;
    GVariantIter iter; const gchar *path, *provider;
    g_variant_iter_init(&iter, latest);
    while (g_variant_iter_next(&iter, "{&s&s}", &path, &provider)) {
        // An empty provider is not known yet; the folder stays as it is.
        if (!*provider || !g_path_is_absolute(path) || !g_strcmp0(g_hash_table_lookup(wanted, path), provider)) continue;
        g_hash_table_replace(wanted, g_strdup(path), g_strdup(provider));
        changed = TRUE;
    }
    if (changed) run();
    g_clear_handle_id(&removal, g_source_remove);
    GHashTableIter known; gpointer key;
    g_hash_table_iter_init(&known, wanted);
    while (!removal && g_hash_table_iter_next(&known, &key, NULL))
        if (!g_variant_lookup(latest, key, "&s", NULL)) removal = g_timeout_add_seconds(REMOVAL_DELAY_SECONDS, remove_missing, NULL);
}
void logos_offline(void) {
    g_clear_handle_id(&removal, g_source_remove);
    g_clear_pointer(&latest, g_variant_unref);
}
void logos_check(void) { if (started && wanted) run(); }
void logos_start(void) {
    started = TRUE;
    GdkDisplay *display = gdk_display_get_default();
    if (display) {
        theme = gtk_icon_theme_get_for_display(display);
        theme_signal = g_signal_connect(theme, "changed", G_CALLBACK(theme_changed), NULL);
    }
    run();
}
void logos_stop(void) {
    started = FALSE;
    logos_offline();
    if (theme) g_signal_handler_disconnect(theme, theme_signal);
    theme = NULL;
    again = FALSE;
    g_clear_pointer(&wanted, g_hash_table_unref);
}

/* Native Files1 consumer acceptance against the installed production Flatpak.
 * Start this observer, quit DriveSync normally, then start it again.
 * This checks transport and lifecycle; it does not assert Nautilus rendering. */
#define nautilus_file_info_lookup test_file_info_lookup
#include "../src/adapter.c"
// File info lookup is provided by Nautilus only inside its own process.
NautilusFileInfo *test_file_info_lookup(GFile *file) { (void)file; return NULL; }

static GMainLoop *loop;
static gboolean connected_once, lost, reconnected;
static gboolean observe(gpointer data) {
    (void)data;
    if (online && roots_ready && status_ready) {
        if (!connected_once) {
            connected_once = TRUE;
            g_print("CONNECTED roots=%u\n", roots ? g_strv_length(roots) : 0);
        } else if (lost) {
            reconnected = TRUE;
            g_print("RECONNECTED roots=%u\n", roots ? g_strv_length(roots) : 0);
            g_main_loop_quit(loop);
            return G_SOURCE_REMOVE;
        }
    } else if (connected_once && !online && !lost) {
        lost = TRUE;
        g_assert_cmpuint(g_hash_table_size(states), ==, 0);
        g_assert_cmpuint(g_hash_table_size(file_states), ==, 0);
        g_print("DISCONNECTED live states cleared\n");
    }
    return G_SOURCE_CONTINUE;
}
static gboolean timeout(gpointer data) {
    (void)data; g_main_loop_quit(loop); return G_SOURCE_REMOVE;
}
int main(void) {
    states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    file_pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    loop = g_main_loop_new(NULL, FALSE);
    watch_id = g_bus_watch_name(G_BUS_TYPE_SESSION, BUS, G_BUS_NAME_WATCHER_FLAGS_NONE,
        appeared, vanished, NULL, NULL);
    g_timeout_add(50, observe, NULL);
    g_timeout_add_seconds(60, timeout, NULL);
    g_main_loop_run(loop);
    g_bus_unwatch_name(watch_id);
    active = FALSE; clear_service();
    g_main_loop_unref(loop);
    g_strfreev(roots);
    g_hash_table_unref(states); g_hash_table_unref(file_states); g_hash_table_unref(file_pending);
    return reconnected ? 0 : 1;
}

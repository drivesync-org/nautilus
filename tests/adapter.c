/* Exercise the actual native presentation and cache invalidation code. */
#define nautilus_file_info_lookup test_file_info_lookup
#include "../src/adapter.c"
// File info lookup is provided by Nautilus only inside its own process.
NautilusFileInfo *test_file_info_lookup(GFile *file) { (void)file; return NULL; }

static void root_presentation(void) {
    states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    online = roots_ready = status_ready = TRUE;
    g_hash_table_insert(states, g_strdup("/tmp/Drive"), g_strdup("checking"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM);
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("syncing"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_SYNCING);
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("synced"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_SYNCED);
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("pending"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_PENDING);
    g_assert_cmpstr(presentation("/tmp/Drive").action, ==, "problems");
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("attention"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_ATTENTION);
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("future"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM);
    clear_service();
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_INACTIVE);
    g_hash_table_unref(states); states = NULL;
}

static void root_status_hidden(void) {
    states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    online = TRUE;
    g_autoptr(GVariant) none = g_variant_ref_sink(g_variant_new_parsed("(uint64 1, {'/tmp/Drive': 'hidden', '/tmp/Other': 'synced'})"));
    apply_status(none);
    roots_ready = TRUE;
    g_assert_null(presentation("/tmp/Drive").emblem);
    g_assert_cmpstr(presentation("/tmp/Other").emblem, ==, EMBLEM_SYNCED);
    // The choice outlives the service.
    clear_service();
    g_assert_null(presentation("/tmp/Drive").emblem);
    g_assert_cmpstr(presentation("/tmp/Other").emblem, ==, EMBLEM_INACTIVE);
    online = roots_ready = TRUE;
    g_autoptr(GVariant) shown = g_variant_ref_sink(g_variant_new_parsed("(uint64 1, {'/tmp/Drive': 'synced', '/tmp/Other': 'synced'})"));
    roots_ready = FALSE;
    apply_status(shown);
    roots_ready = TRUE;
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM_SYNCED);
    clear_service();
    g_clear_pointer(&hidden, g_hash_table_unref);
    g_hash_table_unref(states); states = NULL;
}

static void wait_for_check(void) {
    for (int i = 0; i < 200 && (!roots || g_strv_length(roots) != 1 || cache_busy); i++) {
        g_main_context_iteration(NULL, FALSE);
        g_usleep(10000);
    }
}
/* Folders disconnected while Files was closed, or just before DriveSync stopped, are forgotten. */
static void disconnected_roots_are_forgotten(void) {
    g_autofree gchar *base = g_dir_make_tmp("drivesync-roots-XXXXXX", NULL);
    g_autofree gchar *kept = g_build_filename(base, "kept", NULL);
    g_autofree gchar *left = g_build_filename(base, "left", NULL);
    g_autofree gchar *conflict = g_build_filename(base, "conflict", NULL);
    g_autofree gchar *private = g_build_filename(kept, ".drivesync", NULL);
    g_autofree gchar *marker = g_build_filename(private, "root-one.json", NULL);
    g_autofree gchar *archive = g_build_filename(conflict, ".drivesync", "conflicts", NULL);
    g_autofree gchar *missing = g_build_filename(base, "missing", NULL);
    g_assert_cmpint(g_mkdir_with_parents(private, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(left, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(archive, 0700), ==, 0);
    g_assert_true(g_file_set_contents(marker, "{}", -1, NULL));
    g_assert_true(logos_connected(kept));
    g_assert_false(logos_connected(left));
    g_assert_false(logos_connected(conflict));
    g_assert_true(logos_connected(missing));
    active = TRUE; online = FALSE;
    const gchar *stored[] = {left, kept, conflict, NULL};
    for (int loaded = 0; loaded < 2; loaded++) {
        roots = loaded ? NULL : g_strdupv((gchar **)stored);
        start_check(g_strdupv((gchar **)stored), loaded);
        wait_for_check();
        g_assert_cmpuint(g_strv_length(roots), ==, 1);
        g_assert_true(ds_is_root(kept));
        g_assert_false(ds_is_root(left));
        g_clear_pointer(&roots, g_strfreev);
    }
    ds_reset();
}

static void omitted_file_details(void) {
    const char *paths[] = {"/tmp/Drive", NULL};
    ds_replace(1, paths);
    file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    file_pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    gchar *requested[] = {"/tmp/Drive/test", NULL};
    GVariant *value = g_variant_ref_sink(g_variant_new("(a(sssd))", NULL));
    FileState *old = g_new0(FileState, 1);
    old->state = g_strdup("syncing");
    g_hash_table_insert(file_states, g_strdup(requested[0]), old);
    apply_file_states(value, requested);
    // An omitted path is remembered without details, so redraws do not query it again.
    FileState *none = g_hash_table_lookup(file_states, requested[0]);
    g_assert_nonnull(none);
    g_assert_null(none->state);
    const gchar *emblem = NULL; gchar *label = NULL;
    online = active = TRUE;
    g_assert_false(describe_file(requested[0], NULL, &emblem, &label));
    g_assert_cmpuint(g_hash_table_size(file_pending), ==, 0);
    g_variant_unref(value);
    value = g_variant_ref_sink(g_variant_new_parsed("([('/tmp/Drive/unrequested', 'synced', 'local', 1.0)],)"));
    apply_file_states(value, requested);
    g_assert_false(g_hash_table_contains(file_states, "/tmp/Drive/unrequested"));
    g_variant_unref(value);
    online = FALSE;
    g_hash_table_unref(file_states); file_states = NULL;
    g_hash_table_unref(file_pending); file_pending = NULL;
    ds_reset();
}

static void pushed_file_changes(void) {
    const char *paths[] = {"/tmp/Drive", NULL};
    ds_replace(1, paths);
    active = TRUE;
    owner = g_strdup(":1.7");
    file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    FileState *known = g_new0(FileState, 1);
    known->state = g_strdup("unverified"); known->availability = g_strdup("local"); known->progress = -1;
    g_hash_table_insert(file_states, g_strdup("/tmp/Drive/a"), known);
    GVariant *change = g_variant_ref_sink(g_variant_new_parsed(
        "(uint64 2, [('/tmp/Drive/a', 'syncing', 'remote-only', 0.5), ('/tmp/Drive/unseen', 'synced', 'local', -1.0)])"));
    file_states_changed(NULL, ":1.9", NULL, NULL, NULL, change, NULL);
    g_assert_cmpstr(((FileState *)g_hash_table_lookup(file_states, "/tmp/Drive/a"))->state, ==, "unverified");
    file_states_changed(NULL, ":1.7", NULL, NULL, NULL, change, NULL);
    FileState *state = g_hash_table_lookup(file_states, "/tmp/Drive/a");
    g_assert_cmpstr(state->state, ==, "syncing");
    g_assert_cmpfloat(state->progress, ==, 0.5);
    // Only paths the consumer displays are cached; stale revisions are ignored.
    g_assert_false(g_hash_table_contains(file_states, "/tmp/Drive/unseen"));
    g_variant_unref(change);
    change = g_variant_ref_sink(g_variant_new_parsed("(uint64 1, [('/tmp/Drive/a', 'synced', 'local', -1.0)])"));
    file_states_changed(NULL, ":1.7", NULL, NULL, NULL, change, NULL);
    g_assert_cmpstr(((FileState *)g_hash_table_lookup(file_states, "/tmp/Drive/a"))->state, ==, "syncing");
    g_variant_unref(change);
    change = g_variant_ref_sink(g_variant_new_parsed("(uint64 3, [('/tmp/Drive/a', '', '', -1.0)])"));
    file_states_changed(NULL, ":1.7", NULL, NULL, NULL, change, NULL);
    g_assert_null(((FileState *)g_hash_table_lookup(file_states, "/tmp/Drive/a"))->state);
    g_variant_unref(change);
    g_hash_table_unref(file_states); file_states = NULL;
    g_clear_pointer(&owner, g_free);
    file_revision = 0;
    ds_reset();
}

/* One item that Nautilus keeps while its file is renamed. */
typedef struct { GObject parent; const gchar *path; guint redraws; } TestItem;
typedef struct { GObjectClass parent; } TestItemClass;
static GFile *item_location(NautilusFileInfo *info) { return g_file_new_for_path(((TestItem *)info)->path); }
static void item_redraw(NautilusFileInfo *info) { ((TestItem *)info)->redraws++; }
static void item_interface(NautilusFileInfoInterface *iface) {
    iface->get_location = item_location;
    iface->invalidate_extension_info = item_redraw;
}
G_DEFINE_TYPE_WITH_CODE(TestItem, test_item, G_TYPE_OBJECT, G_IMPLEMENT_INTERFACE(NAUTILUS_TYPE_FILE_INFO, item_interface))
static void test_item_class_init(TestItemClass *klass) { (void)klass; }
static void test_item_init(TestItem *item) { (void)item; }

static void renamed_file_is_redrawn(void) {
    const char *paths[] = {"/tmp/Drive", NULL};
    // DriveSync can report the lost name after or before Nautilus notices the rename.
    for (int late = 0; late < 2; ++late) {
        ds_replace(1, paths);
        file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
        file_pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        online = active = TRUE;
        TestItem *item = g_object_new(test_item_get_type(), NULL);
        const gchar *emblem = NULL; gchar *label = NULL;
        item->path = "/tmp/Drive/a.dsync";
        g_assert_true(describe_file(item->path, NAUTILUS_FILE_INFO(item), &emblem, &label));
        g_clear_pointer(&label, g_free);
        set_file_state("/tmp/Drive/a.dsync", "syncing", "remote-only", 0.5);
        item->redraws = 0;
        if (!late) item->path = "/tmp/Drive/a";
        set_file_state("/tmp/Drive/a.dsync", NULL, NULL, -1);
        g_assert_cmpuint(item->redraws, ==, late ? 0 : 1);
        item->path = "/tmp/Drive/a";
        g_source_remove(file_recheck);
        recheck_renamed(NULL);
        g_assert_cmpuint(item->redraws, ==, 1);
        g_assert_true(describe_file(item->path, NAUTILUS_FILE_INFO(item), &emblem, &label));
        g_clear_pointer(&label, g_free);
        g_assert_true(g_hash_table_contains(file_pending, "/tmp/Drive/a"));
        // The cache does not keep an item that Nautilus dropped.
        g_object_unref(item);
        g_assert_null(renamed_item("/tmp/Drive/a", g_hash_table_lookup(file_states, "/tmp/Drive/a")));
        g_clear_handle_id(&file_flush, g_source_remove);
        online = FALSE;
        g_hash_table_unref(file_states); file_states = NULL;
        g_hash_table_unref(file_pending); file_pending = NULL;
        ds_reset();
    }
}

static void file_emblems(void) {
    FileState state = {"synced", "local", -1};
    g_assert_cmpstr(file_emblem(&state), ==, EMBLEM_SYNCED);
    state.availability = "remote-only";
    g_assert_cmpstr(file_emblem(&state), ==, EMBLEM_REMOTE);
    state.state = "syncing";
    g_assert_cmpstr(file_emblem(&state), ==, EMBLEM_SYNCING);
    state.state = "conflict";
    g_assert_cmpstr(file_emblem(&state), ==, EMBLEM_ATTENTION);
    state.state = "waiting"; state.availability = "local";
    g_assert_null(file_emblem(&state));
    state.state = "unverified";
    g_assert_null(file_emblem(&state));
    state.state = "synced"; state.availability = "not-applicable";
    g_assert_null(file_emblem(&state));
    state.availability = "unknown";
    g_assert_null(file_emblem(&state));
}

static void emblem_files_installed(void) {
    const char *names[] = {EMBLEM, EMBLEM_SYNCED, EMBLEM_SYNCING, EMBLEM_PENDING, EMBLEM_ATTENTION, EMBLEM_REMOTE, EMBLEM_INACTIVE};
    for (gsize i = 0; i < G_N_ELEMENTS(names); i++) {
        g_autofree gchar *file = g_strdup_printf("%s/data/%s.svg", SOURCE_DIR, names[i]);
        g_assert_true(g_file_test(file, G_FILE_TEST_IS_REGULAR));
    }
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
    g_test_add_func("/adapter/root-presentation", root_presentation);
    g_test_add_func("/adapter/root-status-hidden", root_status_hidden);
    g_test_add_func("/adapter/disconnected-roots-are-forgotten", disconnected_roots_are_forgotten);
    g_test_add_func("/adapter/omitted-file-details", omitted_file_details);
    g_test_add_func("/adapter/pushed-file-changes", pushed_file_changes);
    g_test_add_func("/adapter/renamed-file-is-redrawn", renamed_file_is_redrawn);
    g_test_add_func("/adapter/file-emblems", file_emblems);
    g_test_add_func("/adapter/emblem-files-installed", emblem_files_installed);
    return g_test_run();
}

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
    g_assert_false(describe_file(requested[0], &emblem, &label));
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
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/adapter/root-presentation", root_presentation);
    g_test_add_func("/adapter/omitted-file-details", omitted_file_details);
    g_test_add_func("/adapter/pushed-file-changes", pushed_file_changes);
    g_test_add_func("/adapter/file-emblems", file_emblems);
    g_test_add_func("/adapter/emblem-files-installed", emblem_files_installed);
    return g_test_run();
}

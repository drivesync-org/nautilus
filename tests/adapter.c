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
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, "emblem-synchronizing");
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("pending"));
    g_assert_cmpstr(presentation("/tmp/Drive").action, ==, "problems");
    g_hash_table_replace(states, g_strdup("/tmp/Drive"), g_strdup("future"));
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, EMBLEM);
    clear_service();
    g_assert_cmpstr(presentation("/tmp/Drive").emblem, ==, "emblem-drivesync-inactive");
    g_hash_table_unref(states); states = NULL;
}

static void omitted_file_details(void) {
    const char *paths[] = {"/tmp/Drive", NULL};
    ds_replace(1, paths);
    file_states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    gchar *requested[] = {"/tmp/Drive/test", NULL};
    GVariant *value = g_variant_ref_sink(g_variant_new("(a(sssd))", NULL));
    FileState *old = g_new0(FileState, 1);
    old->state = g_strdup("syncing");
    g_hash_table_insert(file_states, g_strdup(requested[0]), old);
    apply_file_states(value, requested);
    g_assert_cmpuint(g_hash_table_size(file_states), ==, 0);
    g_variant_unref(value);
    value = g_variant_ref_sink(g_variant_new_parsed("([('/tmp/Drive/unrequested', 'synced', 'local', 1.0)],)"));
    apply_file_states(value, requested);
    g_assert_cmpuint(g_hash_table_size(file_states), ==, 0);
    g_variant_unref(value);
    g_hash_table_unref(file_states); file_states = NULL;
    ds_reset();
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/adapter/root-presentation", root_presentation);
    g_test_add_func("/adapter/omitted-file-details", omitted_file_details);
    return g_test_run();
}

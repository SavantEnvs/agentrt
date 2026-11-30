/* commons yaml_minimal: the parser behind model.yaml and the daemon configs. */
#include "fuzz_common.h"
#include "yaml_minimal.h"

static void walk(struct yaml_node *n, int depth)
{
    if (!n || depth > 32)
        return;
    (void)yaml_as_string(n, NULL);
    (void)yaml_as_int64(n, 0);
    (void)yaml_as_double(n, 0.0);
    (void)yaml_as_bool(n, false);
    (void)yaml_get(n, "name");
    size_t k = yaml_size(n);
    for (size_t i = 0; i < k && i < 64; i++)
        walk(yaml_get_index(n, i), depth + 1);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    yaml_document_t *doc = yaml_create();
    if (doc) {
        if (yaml_parse_multi(doc, s, size) == 0) {
            for (yaml_document_t *d = doc; d; d = d->next) {
                walk(yaml_root(d), 0);
                char buf[4096];
                if (yaml_root(d))
                    yaml_dump(yaml_root(d), buf, sizeof buf, 0);
            }
            char *out = yaml_serialize(doc);
            free(out);
        }
        yaml_destroy_chain(doc);
    }
    free(s);
    return 0;
}

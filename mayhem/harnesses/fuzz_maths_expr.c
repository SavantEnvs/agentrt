/* daemons maths_d: recursive-descent expression parser/evaluator (model-supplied expressions). */
#include "fuzz_common.h"
#include "expr_eval.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    double r = 0;
    char err[256];
    (void)maths_d_eval(s, &r, err, sizeof err);
    (void)maths_d_eval_at(s, "x", 1.5, &r, err, sizeof err);
    free(s);
    return 0;
}

#include "kb_app.h"

#include <assert.h>
#include <stdint.h>

int main(void) {
    kb_options o;
    char *plain[] = {(char *)"kilix-billiards"};
    char *self[] = {(char *)"kilix-billiards", (char *)"--selftest",
                    (char *)"42", (char *)"100"};
    char *bad_zero[] = {(char *)"kilix-billiards", (char *)"--selftest",
                        (char *)"42", (char *)"0"};
    char *extra[] = {(char *)"kilix-billiards", (char *)"--rules-test",
                     (char *)"extra"};
    assert(kb_parse_options(1, plain, &o));
    assert(o.mode == KB_RUN_INTERACTIVE);
    assert(kb_parse_options(4, self, &o));
    assert(o.mode == KB_RUN_SELFTEST && o.seed == UINT64_C(42) && o.shots == 100);
    assert(!kb_parse_options(4, bad_zero, &o));
    assert(!kb_parse_options(3, extra, &o));
    return 0;
}


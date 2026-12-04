#include "kb_app.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    kb_options o;
    char *plain[] = {(char *)"kilix-billiards"};
    char *self[] = {(char *)"kilix-billiards", (char *)"--selftest",
                    (char *)"42", (char *)"100"};
    char *bad_zero[] = {(char *)"kilix-billiards", (char *)"--selftest",
                        (char *)"42", (char *)"0"};
    char *extra[] = {(char *)"kilix-billiards", (char *)"--rules-test",
                     (char *)"extra"};
    char *practice[] = {(char *)"kilix-billiards", (char *)"--practice"};
    char *gpu[] = {(char *)"kilix-billiards", (char *)"--match",
                   (char *)"--backend", (char *)"gl"};
    char *headless[]={(char*)"kilix-billiards",(char*)"--renderer=headless"};
    char *renderer[]={(char*)"kilix-billiards",(char*)"--renderer=scalar"};
    char *bad_backend[] = {(char *)"kilix-billiards", (char *)"--backend",
                           (char *)"magic"};
    char *profile[]={(char*)"kilix-billiards",(char*)"--physics-profile",(char*)"content/physics-v1.json"};
    char *simulate[]={(char*)"kilix-billiards",(char*)"--simulate-shot",(char*)"break-v1",(char*)"0,32000,0,0,0"};
    char *assets[]={(char*)"kilix-billiards",(char*)"--asset-check"};
    char *render[]={(char*)"kilix-billiards",(char*)"--render-test",
                    (char*)"/tmp",(char*)"aim",(char*)"--renderer=scalar"};
    char *render_bad[]={(char*)"kilix-billiards",(char*)"--render-test",
                        (char*)"/tmp",(char*)"aim",(char*)"--renderer=auto"};
    char *render_gl[]={(char*)"kilix-billiards",(char*)"--render-test",
                       (char*)"/tmp",(char*)"aim",(char*)"--renderer=gl"};
    assert(kb_parse_options(1, plain, &o));
    assert(o.mode == KB_RUN_INTERACTIVE);
    assert(kb_parse_options(4, self, &o));
    assert(o.mode == KB_RUN_SELFTEST && o.seed == UINT64_C(42) && o.shots == 100);
    assert(!kb_parse_options(4, bad_zero, &o));
    assert(!kb_parse_options(3, extra, &o));
    assert(kb_parse_options(2, practice, &o) && o.practice);
    assert(kb_parse_options(4, gpu, &o) && !o.practice &&
           o.backend == KB_BACKEND_OPENGL);
    assert(!kb_parse_options(3, bad_backend, &o));
    assert(kb_parse_options(2,renderer,&o)&&o.backend==KB_BACKEND_SCALAR);
    assert(!kb_parse_options(2,headless,&o));
    assert(kb_parse_options(3,profile,&o)&&o.mode==KB_RUN_PROFILE_CHECK);
    assert(kb_parse_options(4,simulate,&o)&&o.mode==KB_RUN_SIMULATE_SHOT&&o.input_path==simulate[2]);
    assert(kb_parse_options(2,assets,&o)&&o.mode==KB_RUN_ASSET_CHECK);
    assert(kb_parse_options(5,render,&o)&&o.mode==KB_RUN_RENDER_TEST&&
           o.backend==KB_BACKEND_SCALAR&&o.scene_id==render[3]);
    assert(!kb_parse_options(5,render_bad,&o));
    {char *exp[]={(char*)"kilix-billiards",(char*)"--export-replay",(char*)"out.kbgr"};
     char *exp_bad[]={(char*)"kilix-billiards",(char*)"--export-replay",(char*)""};
     assert(kb_parse_options(3,exp,&o)&&o.mode==KB_RUN_EXPORT_REPLAY&&strcmp(o.output_path,"out.kbgr")==0);
     assert(!kb_parse_options(3,exp_bad,&o));}
    assert(kb_parse_options(5,render_gl,&o)&&o.mode==KB_RUN_RENDER_TEST&&o.backend==KB_BACKEND_OPENGL);
    return 0;
}

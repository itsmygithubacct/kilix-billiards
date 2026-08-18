#include "kb_gpu.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);return EXIT_FAILURE;}}while(0)
int main(void)
{
    kb_backend backend=KB_BACKEND_AUTO;
    CHECK(kb_backend_parse("auto",&backend)&&backend==KB_BACKEND_AUTO);
    CHECK(kb_backend_parse("gl",&backend)&&backend==KB_BACKEND_OPENGL);
    CHECK(kb_backend_parse("opengl",&backend)&&backend==KB_BACKEND_OPENGL);
    CHECK(kb_backend_parse("scalar",&backend)&&backend==KB_BACKEND_SCALAR);
    CHECK(kb_backend_parse("terminal",&backend)&&backend==KB_BACKEND_SCALAR);
    CHECK(!kb_backend_parse("headless",&backend));
    CHECK(!kb_backend_parse("gpu-ish",&backend));
    CHECK(!kb_backend_parse(NULL,&backend));
    CHECK(kb_backend_name(KB_BACKEND_AUTO)[0]=='a');
    puts("gpu selection tests passed");return EXIT_SUCCESS;
}

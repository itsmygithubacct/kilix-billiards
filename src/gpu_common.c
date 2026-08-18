#include "kb_gpu.h"
#include <string.h>

const char *kb_backend_name(kb_backend backend)
{
    switch(backend){case KB_BACKEND_AUTO:return "auto";case KB_BACKEND_OPENGL:return "gl";case KB_BACKEND_SCALAR:return "scalar";}
    return "invalid";
}

bool kb_backend_parse(const char *text,kb_backend *out)
{
    if(!text||!out)return false;
    if(strcmp(text,"auto")==0)*out=KB_BACKEND_AUTO;
    else if(strcmp(text,"gl")==0||strcmp(text,"opengl")==0)*out=KB_BACKEND_OPENGL;
    else if(strcmp(text,"scalar")==0||strcmp(text,"terminal")==0||
            strcmp(text,"headless")==0)*out=KB_BACKEND_SCALAR;
    else return false;
    return true;
}

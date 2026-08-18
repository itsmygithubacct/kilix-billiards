#include <stdio.h>
#include <stdlib.h>

#ifdef KB_HAVE_GPU

#include "kb_ball_texture.h"
#include "kb_gpu_scene.h"
#include "kb_game.h"
#include "kr3d_gl.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <math.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);goto done;}}while(0)
#define SLICES 12u
#define STACKS 8u
#define VERTICES ((SLICES+1u)*(STACKS+1u))
#define INDICES (SLICES*STACKS*6u)
static uint64_t cpu_ns(void){struct timespec t;if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)!=0)return 0;return(uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;}
static int u64_compare(const void*a,const void*b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return x<y?-1:x>y?1:0;}
static uint64_t image_hash(const uint32_t*p,size_t n){uint64_t h=UINT64_C(1469598103934665603);for(size_t i=0;i<n;++i){h^=p[i];h*=UINT64_C(1099511628211);}return h;}

static bool make_sphere(kr3d_gl_device*d,kr3d_mesh_handle*out)
{
    kr3d_vertex vertices[VERTICES];uint32_t indices[INDICES];unsigned at=0;
    for(unsigned stack=0;stack<=STACKS;++stack){float v=(float)stack/(float)STACKS;
      float phi=v*3.14159265358979323846f;
      for(unsigned slice=0;slice<=SLICES;++slice){float u=(float)slice/(float)SLICES;
        float theta=u*6.28318530717958647692f,x=sinf(phi)*cosf(theta),
              y=sinf(phi)*sinf(theta),z=cosf(phi);
        vertices[stack*(SLICES+1u)+slice]=(kr3d_vertex){{x,y,z},{x,y,z},{u,v},UINT32_MAX};}}
    for(unsigned stack=0;stack<STACKS;++stack)for(unsigned slice=0;slice<SLICES;++slice){
      uint32_t a=stack*(SLICES+1u)+slice,b=a+SLICES+1u;
      indices[at++]=a;indices[at++]=b;indices[at++]=a+1u;
      indices[at++]=a+1u;indices[at++]=b;indices[at++]=b+1u;}
    kr3d_mesh_desc desc={sizeof desc,vertices,VERTICES,indices,INDICES};kr3d_error error;
    return kr3d_gl_mesh_create(d,&desc,out,&error);
}

static bool make_table(kr3d_gl_device*d,kr3d_mesh_handle*out)
{
    static const kr3d_vertex vertices[]={
      {{-.92f,-.82f,.45f},{0,0,-1},{0,0},UINT32_MAX},
      {{ .92f,-.82f,.45f},{0,0,-1},{1,0},UINT32_MAX},
      {{ .92f, .82f,.45f},{0,0,-1},{1,1},UINT32_MAX},
      {{-.92f, .82f,.45f},{0,0,-1},{0,1},UINT32_MAX}};
    static const uint32_t indices[]={0,1,2,0,2,3};
    kr3d_mesh_desc desc={sizeof desc,vertices,4,indices,6};kr3d_error error;
    return kr3d_gl_mesh_create(d,&desc,out,&error);
}

static bool render_size(kr3d_gl_device*d,kr3d_mesh_handle table,
                        kr3d_mesh_handle sphere,kr3d_material_handle cloth,
                        kr3d_material_handle ball,uint32_t width,uint32_t height)
{
    kr3d_error error;kr3d_frame_desc frame={sizeof frame,width,height,NULL,NULL,
      UINT32_C(0xff0f0b09),kr3d_mat4_identity(),kr3d_mat4_identity(),
      {-.4f,-.6f,-1},.45f,.75f};
    kr3d_draw_desc draw={sizeof draw,table,cloth,kr3d_mat4_identity()};
    kr3d_frame_result result={.struct_size=sizeof result};
    if(!kr3d_gl_frame_begin(d,&frame,&error)||!kr3d_gl_draw(d,&draw,&error))return false;
    draw=(kr3d_draw_desc){sizeof draw,sphere,ball,
      kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){0,0,0}),
                    kr3d_mat4_scale((kr3d_vec3){.38f,.38f,.38f}))};
    if(!kr3d_gl_draw(d,&draw,&error)||!kr3d_gl_frame_end(d,&result,&error))return false;
    if(!result.color||!result.depth||result.width!=width||result.height!=height||
       result.submitted_triangles<100u)return false;
    size_t center=(size_t)(height/2u)*width+width/2u,corner=0;
    return result.color[center]!=result.color[corner]&&result.depth[center]<.8f&&
           result.depth[corner]>.99f;
}

static bool write_ppm(const char *path,const kr3d_frame_result *frame){
    FILE *stream=fopen(path,"wb");if(!stream)return false;
    if(fprintf(stream,"P6\n%u %u\n255\n",frame->width,frame->height)<0){fclose(stream);return false;}
    for(size_t i=0;i<(size_t)frame->width*frame->height;++i){
        uint32_t pixel=frame->color[i];uint8_t rgb[3]={(uint8_t)pixel,(uint8_t)(pixel>>8u),(uint8_t)(pixel>>16u)};
        if(fwrite(rgb,1,sizeof rgb,stream)!=sizeof rgb){fclose(stream);return false;}
    }
    return fclose(stream)==0;
}

int main(int argc,char **argv)
{
    EGLDisplay display=EGL_NO_DISPLAY;EGLContext context=EGL_NO_CONTEXT;
    EGLSurface surface=EGL_NO_SURFACE;kr3d_gl_device*device=NULL;int status=EXIT_FAILURE;
    kr3d_mesh_handle table=0,sphere=0;kr3d_texture_handle texture=0;
    kr3d_material_handle cloth=0,ball=0;kr3d_error error={0};kb_gpu_scene production={0},steady={0};kb_physics_world world;kb_match match;kb_camera camera;kb_ui_hud_model hud;kb_settings settings;kb_pointer pointer;uint64_t authority=0;
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform=(PFNEGLGETPLATFORMDISPLAYEXTPROC)
        eglGetProcAddress("eglGetPlatformDisplayEXT");
    if(platform)display=platform(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,NULL);
    if(display==EGL_NO_DISPLAY)display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major=0,minor=0;CHECK(display!=EGL_NO_DISPLAY&&eglInitialize(display,&major,&minor));
    CHECK(eglBindAPI(EGL_OPENGL_API));
    const EGLint config_attributes[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,
      EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    EGLConfig config;EGLint count=0;CHECK(eglChooseConfig(display,config_attributes,&config,1,&count)&&count==1);
    const EGLint surface_attributes[]={EGL_WIDTH,640,EGL_HEIGHT,400,EGL_NONE};
    surface=eglCreatePbufferSurface(display,config,surface_attributes);CHECK(surface!=EGL_NO_SURFACE);
    const EGLint context_attributes[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,
      EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};
    context=eglCreateContext(display,config,EGL_NO_CONTEXT,context_attributes);CHECK(context!=EGL_NO_CONTEXT);
    CHECK(eglMakeCurrent(display,surface,surface,context));
    {const kr3d_gl_fault faults[]={KR3D_GL_FAULT_SHADER_COMPILE,KR3D_GL_FAULT_PROGRAM_LINK};for(size_t i=0;i<sizeof faults/sizeof faults[0];++i){kb_gpu_scene faulted={0};kb_gpu_failure failure;CHECK(!kb_gpu_scene_init_fault(&faulted,64,64,true,faults[i]));failure=kb_gpu_scene_get_failure(&faulted);CHECK(failure.stage==KB_GPU_FAILURE_SCENE_INIT&&failure.technical_code==KR3D_ERROR_UNSUPPORTED&&failure.message[0]&&strlen(failure.message)<sizeof failure.message);kb_gpu_scene_destroy(&faulted);}}
    {kb_gpu_scene invalid={0};kb_gpu_failure failure;CHECK(!kb_gpu_scene_init(&invalid,0u,193u,true));failure=kb_gpu_scene_get_failure(&invalid);CHECK(failure.stage==KB_GPU_FAILURE_SCENE_INIT&&failure.message[0]);kb_gpu_scene_destroy(&invalid);}
    CHECK(kb_game_begin(&world,&match,UINT64_C(1337)));authority=kb_physics_hash(&world);kb_camera_init(&camera);camera.target[0]=0;camera.target[1]=0;camera.target[2]=0;camera.distance=3.18;camera.yaw=2.225;camera.pitch=.546;kb_camera_update(&camera,0);kb_settings_default(&settings);kb_pointer_init(&pointer);CHECK(kb_ui_hud_from_match(&hud,&match,false,.25,0,0,0,0,false,false));
    {const kr3d_gl_fault faults[]={KR3D_GL_FAULT_FRAME_BEGIN_CONTEXT_LOST,KR3D_GL_FAULT_DRAW_CONTEXT_LOST,KR3D_GL_FAULT_FRAME_END_CONTEXT_LOST};const kb_gpu_failure_stage stages[]={KB_GPU_FAILURE_FRAME_BEGIN,KB_GPU_FAILURE_DRAW_SUBMIT,KB_GPU_FAILURE_FRAME_END};for(size_t i=0;i<sizeof faults/sizeof faults[0];++i){kb_gpu_scene faulted={0};kb_gpu_failure failure;CHECK(kb_gpu_scene_init_fault(&faulted,64,64,true,faults[i]));kb_gpu_scene_set_camera(&faulted,&camera);CHECK(!kb_gpu_scene_draw(&faulted,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));failure=kb_gpu_scene_get_failure(&faulted);CHECK(failure.stage==stages[i]&&failure.technical_code==KR3D_ERROR_DEVICE_LOST&&strstr(failure.message,"context loss"));CHECK(!kb_gpu_scene_draw(&faulted,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&faulted).technical_code==KR3D_ERROR_DEVICE_LOST);kb_gpu_scene_destroy(&faulted);}}
    CHECK(kb_gpu_scene_init(&production,640,400,true));kb_gpu_scene_set_camera(&production,&camera);CHECK(!kb_gpu_scene_draw(&production,&world,0u,64u,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&production).stage==KB_GPU_FAILURE_FRAME_BEGIN);{kr3d_mesh_handle saved=production.cube;production.cube=0;CHECK(!kb_gpu_scene_draw(&production,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&production).stage==KB_GPU_FAILURE_DRAW_SUBMIT);production.cube=saved;}CHECK(kb_gpu_scene_draw(&production,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&production).stage==KB_GPU_FAILURE_NONE);CHECK(kb_gpu_scene_result(&production)->color&&kb_gpu_scene_result(&production)->depth);CHECK(kb_gpu_scene_draw(&production,&world,127,73,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,true,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_physics_hash(&world)==authority);{const kr3d_frame_result*r=kb_gpu_scene_result(&production);size_t center=(size_t)(r->height/2u)*r->width+r->width/2u;CHECK(r->submitted_triangles>1000u&&r->color[center]!=UINT32_C(0xff0c0c0b)&&r->depth[center]<1.0f);}
    if(argc==3){char path[4096];CHECK(strcmp(argv[2],"aim")==0&&snprintf(path,sizeof path,"%s/aim.ppm",argv[1])>0);CHECK(kb_ui_hud_from_match(&hud,&match,false,.55,.2,-.1,.15,5,false,false));CHECK(kb_gpu_scene_draw(&production,&world,640,400,.55,false,true,5,true,&hud,false,&settings,0,false,&pointer));CHECK(write_ppm(path,kb_gpu_scene_result(&production)));printf("wrote %s scene=aim backend=gl hash=%016" PRIx64 "\n",path,authority);}
    {kb_camera degenerate=camera;degenerate.target[0]=degenerate.position[0];degenerate.target[1]=degenerate.position[1];degenerate.target[2]=degenerate.position[2];kb_gpu_scene_set_camera(&production,&degenerate);CHECK(!kb_gpu_scene_draw(&production,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&production).stage==KB_GPU_FAILURE_FRAME_BEGIN);kb_gpu_scene_set_camera(&production,&camera);CHECK(kb_gpu_scene_draw(&production,&world,64,64,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));CHECK(kb_gpu_scene_get_failure(&production).stage==KB_GPU_FAILURE_NONE);}
    {uint64_t normal,scaled,contrast;const kr3d_frame_result*r;
     CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,true,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);normal=image_hash(r->color,(size_t)r->width*r->height);
     settings.render_scale=50;CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,true,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);scaled=image_hash(r->color,(size_t)r->width*r->height);
     settings.high_contrast=true;CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,true,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);contrast=image_hash(r->color,(size_t)r->width*r->height);
     CHECK(normal!=scaled&&scaled!=contrast);kb_settings_default(&settings);}
    {kb_notice notice={0};uint64_t normal,scaled,contrast;const kr3d_frame_result*r;CHECK(kb_notice_post(&notice,KB_NOTICE_SAVE_FAILED,0,true));kb_ui_hud_set_notice(&hud,&notice);
     CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);normal=image_hash(r->color,(size_t)r->width*r->height);
     settings.render_scale=50;CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);scaled=image_hash(r->color,(size_t)r->width*r->height);
     settings.high_contrast=true;CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);contrast=image_hash(r->color,(size_t)r->width*r->height);
     CHECK(normal!=scaled&&scaled!=contrast);kb_settings_default(&settings);kb_ui_hud_set_notice(&hud,NULL);}

    {uint64_t samples[1000],production_before,production_after;kb_gpu_scene_stats before,after;kb_camera alternate=camera;const kr3d_frame_result*r;CHECK(kb_gpu_scene_init(&steady,257,193,false));alternate.yaw+=.5;kb_gpu_scene_set_camera(&steady,&alternate);alternate.yaw+=.5;CHECK(steady.camera.yaw!=alternate.yaw&&production.camera.yaw==camera.yaw);CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);production_before=image_hash(r->color,(size_t)r->width*r->height);kb_gpu_scene_set_camera(&steady,&alternate);CHECK(kb_gpu_scene_draw(&production,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));r=kb_gpu_scene_result(&production);production_after=image_hash(r->color,(size_t)r->width*r->height);CHECK(production_before==production_after);kb_gpu_scene_set_camera(&steady,&camera);CHECK(kb_gpu_scene_draw(&steady,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));before=kb_gpu_scene_get_stats(&steady);for(size_t i=0;i<1000u;++i){uint64_t start=cpu_ns();hud.power_percent=(uint8_t)(i%101u);CHECK(start&&kb_gpu_scene_draw(&steady,&world,257,193,.25,false,true,0,true,&hud,false,&settings,0,false,&pointer));samples[i]=cpu_ns()-start;}after=kb_gpu_scene_get_stats(&steady);CHECK(after.texture_creates==before.texture_creates&&after.texture_updates==before.texture_updates+1000u&&after.texture_destroys==before.texture_destroys&&after.transient_allocations==before.transient_allocations);qsort(samples,1000u,sizeof samples[0],u64_compare);printf("production GL submit p95_ns=%" PRIu64 " frames=1000 readback=off\n",samples[949]);}

    kr3d_device_desc device_desc={sizeof device_desc,4,2,4,257,193};
    kr3d_gl_options options={sizeof options,true,true,KR3D_GL_FAULT_NONE};
    CHECK(kr3d_gl_device_create(&device_desc,&options,&device,&error));
    CHECK(make_table(device,&table)&&make_sphere(device,&sphere));
    uint32_t pixels[64u*32u];CHECK(kb_ball_texture_generate(9,pixels,64,32));
    kr3d_texture_desc texture_desc={sizeof texture_desc,64,32,pixels,
      KR3D_FILTER_BILINEAR,KR3D_ADDRESS_REPEAT,KR3D_ADDRESS_CLAMP,0,NULL};
    CHECK(kr3d_gl_texture_create(device,&texture_desc,&texture,&error));
    kr3d_material_desc material={sizeof material,0,UINT32_C(0xff275e14),0,KR3D_ALPHA_OPAQUE,.5f,.8f,.08f};
    CHECK(kr3d_gl_material_create(device,&material,&cloth,&error));
    material.texture=texture;material.rgba=UINT32_MAX;
    CHECK(kr3d_gl_material_create(device,&material,&ball,&error));
    CHECK(render_size(device,table,sphere,cloth,ball,64,64));
    CHECK(render_size(device,table,sphere,cloth,ball,127,73));
    CHECK(render_size(device,table,sphere,cloth,ball,257,193));

    {kr3d_frame_desc invalid={.struct_size=sizeof invalid,.width=258,.height=193,
       .view=kr3d_mat4_identity(),.projection=kr3d_mat4_identity()};
     CHECK(!kr3d_gl_frame_begin(device,&invalid,&error));}
    {kr3d_frame_desc valid={sizeof valid,64,64,NULL,NULL,0,
       kr3d_mat4_identity(),kr3d_mat4_identity(),{0,0,-1},.2f,.8f};
     kr3d_frame_result result={.struct_size=sizeof result};
     CHECK(kr3d_gl_frame_begin(device,&valid,&error));
     CHECK(!kr3d_gl_frame_begin(device,&valid,&error));
     CHECK(kr3d_gl_frame_end(device,&result,&error));
     CHECK(!kr3d_gl_frame_end(device,&result,&error));}
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    {kr3d_gl_device*missing=(kr3d_gl_device*)(uintptr_t)1;
     CHECK(!kr3d_gl_device_create(&device_desc,&options,&missing,&error));
     CHECK(missing==NULL);}
    CHECK(eglMakeCurrent(display,surface,surface,context));
    status=EXIT_SUCCESS;
done:
    kb_gpu_scene_destroy(&steady);
    kb_gpu_scene_set_camera(&production,NULL);kb_gpu_scene_destroy(&production);
    kr3d_gl_device_destroy(device);
    if(display!=EGL_NO_DISPLAY){
      eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
      if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);
      if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);
      eglTerminate(display);
    }
    if(status==EXIT_SUCCESS)puts("native GL representative scene tests passed");
    return status;
}

#else
int main(void){puts("native GL scene test skipped: GPU backend not built");return EXIT_SUCCESS;}
#endif

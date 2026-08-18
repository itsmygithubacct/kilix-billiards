#include "kb_render.h"

#include "kr3d.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define KB_PI_F 3.14159265358979323846f
#define SPHERE_SLICES 16u
#define SPHERE_STACKS 10u
#define SPHERE_VERTICES ((SPHERE_STACKS + 1u) * (SPHERE_SLICES + 1u))
#define SPHERE_INDICES (SPHERE_STACKS * SPHERE_SLICES * 6u)

typedef struct kb_render_resources {
    kr3d_device *device;
    kr3d_mesh_handle cube;
    kr3d_mesh_handle sphere;
    kr3d_material_handle cloth;
    kr3d_material_handle wood;
    kr3d_material_handle ball[KB_MAX_BALLS];
} kb_render_resources;

static uint32_t rgba(unsigned r, unsigned g, unsigned b) {
    return (uint32_t)r | ((uint32_t)g << 8u) | ((uint32_t)b << 16u) |
           UINT32_C(0xff000000);
}

static bool create_material(kr3d_device *device, uint32_t color,
                            kr3d_material_handle *handle) {
    kr3d_material_desc desc = {.struct_size = sizeof(desc), .rgba = color,
        .alpha_mode = KR3D_ALPHA_OPAQUE, .alpha_cutoff = 0.5f};
    kr3d_error error;
    return kr3d_material_create(device, &desc, handle, &error);
}

static bool create_cube(kr3d_device *device, kr3d_mesh_handle *handle) {
    static const kr3d_vertex vertices[] = {
        {{-1,-1, 1},{0,0,1},{0,0},UINT32_MAX}, {{1,-1, 1},{0,0,1},{1,0},UINT32_MAX},
        {{1,1,1},{0,0,1},{1,1},UINT32_MAX}, {{-1,1,1},{0,0,1},{0,1},UINT32_MAX},
        {{-1,-1,-1},{0,0,-1},{0,0},UINT32_MAX}, {{-1,1,-1},{0,0,-1},{0,1},UINT32_MAX},
        {{1,1,-1},{0,0,-1},{1,1},UINT32_MAX}, {{1,-1,-1},{0,0,-1},{1,0},UINT32_MAX},
        {{-1,1,-1},{0,1,0},{0,0},UINT32_MAX}, {{-1,1,1},{0,1,0},{0,1},UINT32_MAX},
        {{1,1,1},{0,1,0},{1,1},UINT32_MAX}, {{1,1,-1},{0,1,0},{1,0},UINT32_MAX},
        {{-1,-1,-1},{0,-1,0},{0,0},UINT32_MAX}, {{1,-1,-1},{0,-1,0},{1,0},UINT32_MAX},
        {{1,-1,1},{0,-1,0},{1,1},UINT32_MAX}, {{-1,-1,1},{0,-1,0},{0,1},UINT32_MAX},
        {{1,-1,-1},{1,0,0},{0,0},UINT32_MAX}, {{1,1,-1},{1,0,0},{1,0},UINT32_MAX},
        {{1,1,1},{1,0,0},{1,1},UINT32_MAX}, {{1,-1,1},{1,0,0},{0,1},UINT32_MAX},
        {{-1,-1,-1},{-1,0,0},{0,0},UINT32_MAX}, {{-1,-1,1},{-1,0,0},{0,1},UINT32_MAX},
        {{-1,1,1},{-1,0,0},{1,1},UINT32_MAX}, {{-1,1,-1},{-1,0,0},{1,0},UINT32_MAX}
    };
    static const uint32_t indices[] = {
        0,1,2,0,2,3, 4,5,6,4,6,7, 8,9,10,8,10,11,
        12,13,14,12,14,15, 16,17,18,16,18,19, 20,21,22,20,22,23
    };
    kr3d_mesh_desc desc = {.struct_size=sizeof(desc), .vertices=vertices,
        .vertex_count=sizeof(vertices)/sizeof(vertices[0]), .indices=indices,
        .index_count=sizeof(indices)/sizeof(indices[0])};
    kr3d_error error;
    return kr3d_mesh_create(device, &desc, handle, &error);
}

static bool create_sphere(kr3d_device *device, kr3d_mesh_handle *handle) {
    kr3d_vertex vertices[SPHERE_VERTICES];
    uint32_t indices[SPHERE_INDICES];
    unsigned stack, slice, at = 0;
    for (stack = 0; stack <= SPHERE_STACKS; ++stack) {
        float v = (float)stack / (float)SPHERE_STACKS;
        float phi = v * KB_PI_F;
        for (slice = 0; slice <= SPHERE_SLICES; ++slice) {
            float u = (float)slice / (float)SPHERE_SLICES;
            float theta = u * 2.0f * KB_PI_F;
            float x = sinf(phi) * cosf(theta);
            float y = sinf(phi) * sinf(theta);
            float z = cosf(phi);
            unsigned i = stack * (SPHERE_SLICES + 1u) + slice;
            vertices[i] = (kr3d_vertex){{x,y,z},{x,y,z},{u,v},UINT32_MAX};
        }
    }
    for (stack = 0; stack < SPHERE_STACKS; ++stack) {
        for (slice = 0; slice < SPHERE_SLICES; ++slice) {
            uint32_t a = stack * (SPHERE_SLICES + 1u) + slice;
            uint32_t b = a + SPHERE_SLICES + 1u;
            indices[at++] = a; indices[at++] = b; indices[at++] = a + 1u;
            indices[at++] = a + 1u; indices[at++] = b; indices[at++] = b + 1u;
        }
    }
    {
        kr3d_mesh_desc desc = {.struct_size=sizeof(desc), .vertices=vertices,
            .vertex_count=SPHERE_VERTICES, .indices=indices,
            .index_count=SPHERE_INDICES};
        kr3d_error error;
        return kr3d_mesh_create(device, &desc, handle, &error);
    }
}

static bool resources_init(kb_render_resources *r, unsigned width, unsigned height) {
    static const uint32_t colors[KB_MAX_BALLS] = {
        0xf4f2e8,0xe4bd21,0x315bb5,0xc83c32,0x6c4297,0xe77924,0x278653,0x7c2025,
        0x202025,0xe4bd21,0x315bb5,0xc83c32,0x6c4297,0xe77924,0x278653,0x7c2025};
    kr3d_device_desc desc = {.struct_size=sizeof(desc), .max_meshes=4,
        .max_textures=1, .max_materials=20, .max_width=width, .max_height=height};
    kr3d_error error;
    unsigned i;
    if (!kr3d_device_create(&desc, &r->device, &error) ||
        !create_cube(r->device, &r->cube) || !create_sphere(r->device, &r->sphere) ||
        !create_material(r->device, rgba(20,94,62), &r->cloth) ||
        !create_material(r->device, rgba(103,54,30), &r->wood)) return false;
    for (i=0; i<KB_MAX_BALLS; ++i) {
        uint32_t c=colors[i];
        if (!create_material(r->device, rgba(c>>16u,(c>>8u)&255u,c&255u), &r->ball[i]))
            return false;
    }
    return true;
}

static bool draw_scaled(kr3d_device *device, kr3d_mesh_handle mesh,
                        kr3d_material_handle material, float x,float y,float z,
                        float sx,float sy,float sz) {
    kr3d_draw_desc draw = {.struct_size=sizeof(draw), .mesh=mesh,
        .material=material, .model=kr3d_mat4_mul(kr3d_mat4_translate((kr3d_vec3){x,y,z}),
        kr3d_mat4_scale((kr3d_vec3){sx,sy,sz}))};
    kr3d_error error;
    return kr3d_draw(device,&draw,&error);
}

static bool write_ppm(const char *path, const uint32_t *pixels,
                      unsigned width, unsigned height) {
    FILE *file = fopen(path,"wb"); unsigned i;
    if (file == NULL) return false;
    if (fprintf(file,"P6\n%u %u\n255\n",width,height) < 0) { fclose(file); return false; }
    for (i=0; i<width*height; ++i) {
        unsigned char rgb[3]={(unsigned char)pixels[i],(unsigned char)(pixels[i]>>8u),
                              (unsigned char)(pixels[i]>>16u)};
        if (fwrite(rgb,1,3,file)!=3) { fclose(file); return false; }
    }
    return fclose(file)==0;
}

bool kb_render_table_rgba(const kb_physics_world *world, uint32_t *color,
                          float *depth, unsigned width, unsigned height) {
    kb_render_resources r={0}; kr3d_frame_desc frame={0}; kr3d_frame_result result={0};
    kr3d_mat4 view, projection; kr3d_error error; unsigned i; bool ok=false;
    if (world==NULL || color==NULL || depth==NULL || width<64 || height<64 ||
        !resources_init(&r,width,height)) goto done;
    if (!kr3d_mat4_look_at((kr3d_vec3){1.65f,-2.15f,1.65f},(kr3d_vec3){0,0,0},
                           (kr3d_vec3){0,0,1},&view) ||
        !kr3d_mat4_perspective(0.78f,(float)width/(float)height,0.05f,20.0f,&projection)) goto done;
    frame=(kr3d_frame_desc){.struct_size=sizeof(frame),.width=width,.height=height,
        .color=color,.depth=depth,
        .clear_rgba=rgba(14,13,20),.view=view,.projection=projection,
        .light_direction={-0.4f,-0.6f,-1.0f},.ambient=0.35f,.directional=0.85f};
    if (!kr3d_frame_begin(r.device,&frame,&error)) goto done;
    if (!draw_scaled(r.device,r.cube,r.wood,0,0,-0.07f,0.82f,1.46f,0.09f) ||
        !draw_scaled(r.device,r.cube,r.cloth,0,0,0,0.635f,1.27f,0.012f) ||
        !draw_scaled(r.device,r.cube,r.wood,-0.70f,0,0.06f,0.06f,1.40f,0.08f) ||
        !draw_scaled(r.device,r.cube,r.wood,0.70f,0,0.06f,0.06f,1.40f,0.08f) ||
        !draw_scaled(r.device,r.cube,r.wood,0,-1.34f,0.06f,0.70f,0.05f,0.08f) ||
        !draw_scaled(r.device,r.cube,r.wood,0,1.34f,0.06f,0.70f,0.05f,0.08f)) goto done;
    for(i=0;i<KB_MAX_BALLS;++i) if(world->balls[i].active&&!world->balls[i].pocketed) {
        float radius=(float)world->profile.ball_radius;
        if(!draw_scaled(r.device,r.sphere,r.ball[i],(float)world->balls[i].position.x,
                        (float)world->balls[i].position.y,(float)world->balls[i].position.z,
                        radius,radius,radius)) goto done;
    }
    result.struct_size=sizeof(result);
    if(!kr3d_frame_end(r.device,&result,&error)) goto done;
    ok=result.color==color && result.depth==depth;
done:
    if(r.device) kr3d_device_destroy(r.device);
    return ok;
}

bool kb_render_table_ppm(const kb_physics_world *world, const char *path,
                         unsigned width, unsigned height) {
    size_t count;
    uint32_t *color;
    float *depth;
    bool ok;
    if(world==NULL||path==NULL||width<64||height<64||
       (size_t)width>SIZE_MAX/(size_t)height) return false;
    count=(size_t)width*(size_t)height;
    if(count>SIZE_MAX/sizeof(*color)||count>SIZE_MAX/sizeof(*depth)) return false;
    color=malloc(count*sizeof(*color)); depth=malloc(count*sizeof(*depth));
    if(color==NULL||depth==NULL){free(color);free(depth);return false;}
    ok=kb_render_table_rgba(world,color,depth,width,height)&&
       write_ppm(path,color,width,height);
    free(depth); free(color); return ok;
}

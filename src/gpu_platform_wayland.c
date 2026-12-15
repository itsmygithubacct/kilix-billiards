#include "kb_gpu.h"
#include "kb_gpu_platform.h"
#include "xdg-shell-client-protocol.h"
#include "kilix_game_wayland.h"

#include <EGL/egl.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

struct kb_gpu_window {
    kilix_game_outputs outputs;
    struct wl_display*d;struct wl_registry*registry;struct wl_compositor*compositor;
    struct wl_surface*surface;struct wl_seat*seat;struct wl_keyboard*keyboard;struct wl_pointer*pointer;
    struct wl_callback*frame_callback;
    struct xdg_wm_base*wm;struct xdg_surface*xdg_surface;struct xdg_toplevel*toplevel;
    struct wl_egl_window*egl_window;EGLDisplay egl_display;EGLContext context;EGLSurface egl_surface;
    struct xkb_context*xkb_context;struct xkb_keymap*xkb_keymap;struct xkb_state*xkb_state;
    kb_gpu_event_buffer event_buffer;uint32_t width,height,pointer_buttons;
    kb_gpu_repeat_state repeat;
    double pointer_x,pointer_y,axis_x,axis_y;int32_t axis_x120,axis_y120;
    bool configured,close,pointer_inside,axis_pending,activated,suspended,frame_ready,swap_interval;
    kb_gpu_failure failure;
};

static void set_error(char*out,uint32_t size,const char*message){if(out&&size)(void)snprintf(out,size,"%s",message);}
static void set_failure(kb_gpu_failure*out,kb_gpu_failure_stage stage,int32_t code,const char*message)
{if(!out)return;*out=(kb_gpu_failure){.stage=stage,.technical_code=code};if(message)(void)snprintf(out->message,sizeof out->message,"%s",message);}

static void push_event(kb_gpu_window*w,kb_gpu_event e){(void)kb_gpu_event_buffer_push(&w->event_buffer,e);}
static uint64_t monotonic_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t)!=0)return 0;return(uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;}
static void reset_key_state(kb_gpu_window*w){if(!w->xkb_keymap)return;struct xkb_state*next=xkb_state_new(w->xkb_keymap);if(next){xkb_state_unref(w->xkb_state);w->xkb_state=next;}}
static void pointer_release_all(kb_gpu_window*w);
static void focus_event(kb_gpu_window*w,bool focused)
{bool discarded=w->event_buffer.read_at!=w->event_buffer.write_at||w->event_buffer.overflow_pending;reset_key_state(w);kb_gpu_repeat_cancel(&w->repeat);kb_gpu_event_buffer_reset(&w->event_buffer);if(discarded)push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_OVERFLOW});if(!focused){pointer_release_all(w);w->axis_pending=false;w->axis_x=w->axis_y=0;w->axis_x120=w->axis_y120=0;}push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_FOCUS,.focused=focused});}

enum { POINTER_LEFT_CODE=0x110,POINTER_RIGHT_CODE=0x111,
       POINTER_LEFT_MASK=1,POINTER_RIGHT_MASK=2 };
static kb_gpu_pointer_button pointer_button(uint32_t button)
{if(button==POINTER_LEFT_CODE)return KB_GPU_POINTER_BUTTON_LEFT;if(button==POINTER_RIGHT_CODE)return KB_GPU_POINTER_BUTTON_RIGHT;return KB_GPU_POINTER_BUTTON_NONE;}
static uint32_t pointer_mask(kb_gpu_pointer_button button)
{if(button==KB_GPU_POINTER_BUTTON_LEFT)return POINTER_LEFT_MASK;if(button==KB_GPU_POINTER_BUTTON_RIGHT)return POINTER_RIGHT_MASK;return 0;}
static void pointer_destroy(struct wl_pointer*p)
{if(!p)return;if(wl_pointer_get_version(p)>=WL_POINTER_RELEASE_SINCE_VERSION)wl_pointer_release(p);else wl_pointer_destroy(p);}
static void pointer_release_all(kb_gpu_window*w)
{for(unsigned mask=POINTER_LEFT_MASK;mask<=POINTER_RIGHT_MASK;mask<<=1u)if(w->pointer_buttons&mask)push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_BUTTON,.button=mask==POINTER_LEFT_MASK?KB_GPU_POINTER_BUTTON_LEFT:KB_GPU_POINTER_BUTTON_RIGHT,.pressed=false,.surface_x=w->pointer_x,.surface_y=w->pointer_y});w->pointer_buttons=0;}
static void pointer_enter(void*data,struct wl_pointer*p,uint32_t serial,struct wl_surface*s,wl_fixed_t x,wl_fixed_t y)
{kb_gpu_window*w=data;(void)p;(void)serial;if(s!=w->surface)return;w->pointer_x=wl_fixed_to_double(x);w->pointer_y=wl_fixed_to_double(y);w->pointer_inside=true;push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_ENTER,.surface_x=w->pointer_x,.surface_y=w->pointer_y});}
static void pointer_leave(void*data,struct wl_pointer*p,uint32_t serial,struct wl_surface*s)
{kb_gpu_window*w=data;(void)p;(void)serial;if(s!=w->surface)return;pointer_release_all(w);w->pointer_inside=false;w->axis_pending=false;w->axis_x=w->axis_y=0;w->axis_x120=w->axis_y120=0;push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_LEAVE,.surface_x=w->pointer_x,.surface_y=w->pointer_y});}
static void pointer_motion(void*data,struct wl_pointer*p,uint32_t time,wl_fixed_t x,wl_fixed_t y)
{kb_gpu_window*w=data;(void)p;(void)time;if(!w->pointer_inside)return;w->pointer_x=wl_fixed_to_double(x);w->pointer_y=wl_fixed_to_double(y);push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_MOTION,.surface_x=w->pointer_x,.surface_y=w->pointer_y});}
static void pointer_button_event(void*data,struct wl_pointer*p,uint32_t serial,uint32_t time,uint32_t code,uint32_t state)
{kb_gpu_window*w=data;(void)p;(void)serial;(void)time;kb_gpu_pointer_button button=pointer_button(code);uint32_t mask=pointer_mask(button);if(!mask||!w->pointer_inside)return;bool pressed=state==WL_POINTER_BUTTON_STATE_PRESSED;if(pressed)w->pointer_buttons|=mask;else w->pointer_buttons&=~mask;push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_BUTTON,.button=button,.pressed=pressed,.surface_x=w->pointer_x,.surface_y=w->pointer_y});}
static void pointer_emit_axis(kb_gpu_window*w)
{if(!w->axis_pending)return;push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_AXIS,.surface_x=w->pointer_x,.surface_y=w->pointer_y,.axis_x=w->axis_x,.axis_y=w->axis_y,.axis_x120=w->axis_x120,.axis_y120=w->axis_y120});w->axis_x=w->axis_y=0;w->axis_x120=w->axis_y120=0;w->axis_pending=false;}
static void pointer_axis(void*data,struct wl_pointer*p,uint32_t time,uint32_t axis,wl_fixed_t value)
{kb_gpu_window*w=data;(void)p;(void)time;if(!w->pointer_inside)return;if(axis==WL_POINTER_AXIS_HORIZONTAL_SCROLL)w->axis_x+=wl_fixed_to_double(value);else if(axis==WL_POINTER_AXIS_VERTICAL_SCROLL)w->axis_y+=wl_fixed_to_double(value);else return;w->axis_pending=true;if(wl_pointer_get_version(w->pointer)<WL_POINTER_FRAME_SINCE_VERSION)pointer_emit_axis(w);}
static void pointer_frame(void*data,struct wl_pointer*p){(void)p;pointer_emit_axis(data);}
static void pointer_axis_source(void*data,struct wl_pointer*p,uint32_t source){(void)data;(void)p;(void)source;}
static void pointer_axis_stop(void*data,struct wl_pointer*p,uint32_t time,uint32_t axis){(void)data;(void)p;(void)time;(void)axis;}
static void pointer_axis_discrete(void*data,struct wl_pointer*p,uint32_t axis,int32_t discrete)
{kb_gpu_window*w=data;(void)p;if(axis==WL_POINTER_AXIS_HORIZONTAL_SCROLL)w->axis_x120=discrete*120;else if(axis==WL_POINTER_AXIS_VERTICAL_SCROLL)w->axis_y120=discrete*120;w->axis_pending=true;}
#ifdef WL_POINTER_AXIS_VALUE120_SINCE_VERSION
static void pointer_axis_value120(void*data,struct wl_pointer*p,uint32_t axis,int32_t value120)
{kb_gpu_window*w=data;(void)p;if(axis==WL_POINTER_AXIS_HORIZONTAL_SCROLL)w->axis_x120=value120;else if(axis==WL_POINTER_AXIS_VERTICAL_SCROLL)w->axis_y120=value120;w->axis_pending=true;}
#endif
static const struct wl_pointer_listener pointer_listener={
    .enter=pointer_enter,.leave=pointer_leave,.motion=pointer_motion,
    .button=pointer_button_event,.axis=pointer_axis,.frame=pointer_frame,
    .axis_source=pointer_axis_source,.axis_stop=pointer_axis_stop,
    .axis_discrete=pointer_axis_discrete,
#ifdef WL_POINTER_AXIS_VALUE120_SINCE_VERSION
    .axis_value120=pointer_axis_value120,
#endif
};

static kb_gpu_key translate(xkb_keysym_t s)
{switch(s){case XKB_KEY_Escape:return KB_GPU_KEY_ESCAPE;case XKB_KEY_Return:return KB_GPU_KEY_ENTER;case XKB_KEY_space:return KB_GPU_KEY_SPACE;case XKB_KEY_Left:return KB_GPU_KEY_LEFT;case XKB_KEY_Right:return KB_GPU_KEY_RIGHT;case XKB_KEY_Up:return KB_GPU_KEY_UP;case XKB_KEY_Down:return KB_GPU_KEY_DOWN;case XKB_KEY_a:case XKB_KEY_A:return KB_GPU_KEY_A;case XKB_KEY_b:case XKB_KEY_B:return KB_GPU_KEY_B;case XKB_KEY_c:case XKB_KEY_C:return KB_GPU_KEY_C;case XKB_KEY_d:case XKB_KEY_D:return KB_GPU_KEY_D;case XKB_KEY_e:case XKB_KEY_E:return KB_GPU_KEY_E;case XKB_KEY_f:case XKB_KEY_F:return KB_GPU_KEY_F;case XKB_KEY_g:case XKB_KEY_G:return KB_GPU_KEY_G;case XKB_KEY_h:case XKB_KEY_H:return KB_GPU_KEY_H;case XKB_KEY_i:case XKB_KEY_I:return KB_GPU_KEY_I;case XKB_KEY_j:case XKB_KEY_J:return KB_GPU_KEY_J;case XKB_KEY_k:case XKB_KEY_K:return KB_GPU_KEY_K;case XKB_KEY_l:case XKB_KEY_L:return KB_GPU_KEY_L;case XKB_KEY_o:case XKB_KEY_O:return KB_GPU_KEY_O;case XKB_KEY_p:case XKB_KEY_P:return KB_GPU_KEY_P;case XKB_KEY_q:case XKB_KEY_Q:return KB_GPU_KEY_Q;case XKB_KEY_r:case XKB_KEY_R:return KB_GPU_KEY_R;case XKB_KEY_s:case XKB_KEY_S:return KB_GPU_KEY_S;case XKB_KEY_v:case XKB_KEY_V:return KB_GPU_KEY_V;case XKB_KEY_w:case XKB_KEY_W:return KB_GPU_KEY_W;case XKB_KEY_x:case XKB_KEY_X:return KB_GPU_KEY_X;case XKB_KEY_z:case XKB_KEY_Z:return KB_GPU_KEY_Z;case XKB_KEY_bracketleft:return KB_GPU_KEY_LEFT_BRACKET;case XKB_KEY_bracketright:return KB_GPU_KEY_RIGHT_BRACKET;case XKB_KEY_Tab:case XKB_KEY_ISO_Left_Tab:return KB_GPU_KEY_TAB;case XKB_KEY_m:case XKB_KEY_M:return KB_GPU_KEY_M;case XKB_KEY_n:case XKB_KEY_N:return KB_GPU_KEY_N;case XKB_KEY_u:case XKB_KEY_U:return KB_GPU_KEY_U;case XKB_KEY_t:case XKB_KEY_T:return KB_GPU_KEY_T;case XKB_KEY_y:case XKB_KEY_Y:return KB_GPU_KEY_Y;case XKB_KEY_BackSpace:return KB_GPU_KEY_BACKSPACE;case XKB_KEY_minus:case XKB_KEY_underscore:case XKB_KEY_KP_Subtract:return KB_GPU_KEY_MINUS;case XKB_KEY_equal:case XKB_KEY_plus:case XKB_KEY_KP_Add:return KB_GPU_KEY_EQUAL;case XKB_KEY_F1:return KB_GPU_KEY_F1;case XKB_KEY_KP_Enter:return KB_GPU_KEY_ENTER;default:return KB_GPU_KEY_NONE;}}

static void keyboard_keymap(void*data,struct wl_keyboard*k,uint32_t format,int32_t fd,uint32_t size)
{kb_gpu_window*w=data;(void)k;if(format!=WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1){close(fd);return;}char*map=mmap(NULL,size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);if(map==MAP_FAILED)return;struct xkb_keymap*keymap=xkb_keymap_new_from_string(w->xkb_context,map,XKB_KEYMAP_FORMAT_TEXT_V1,XKB_KEYMAP_COMPILE_NO_FLAGS);munmap(map,size);if(!keymap)return;struct xkb_state*state=xkb_state_new(keymap);if(!state){xkb_keymap_unref(keymap);return;}xkb_state_unref(w->xkb_state);xkb_keymap_unref(w->xkb_keymap);w->xkb_keymap=keymap;w->xkb_state=state;}
static void keyboard_enter(void*d,struct wl_keyboard*k,uint32_t serial,struct wl_surface*s,struct wl_array*keys){kb_gpu_window*w=d;(void)k;(void)serial;(void)s;(void)keys;focus_event(w,true);}
static void keyboard_leave(void*d,struct wl_keyboard*k,uint32_t serial,struct wl_surface*s){kb_gpu_window*w=d;(void)k;(void)serial;(void)s;focus_event(w,false);}
static void keyboard_key(void*data,struct wl_keyboard*k,uint32_t serial,uint32_t time,uint32_t key,uint32_t state)
{
    kb_gpu_window *w = data;
    (void)k;
    (void)serial;
    (void)time;
    if (!w->xkb_state) return;
    xkb_keycode_t code = key + 8u;
    kb_gpu_key translated = translate(xkb_state_key_get_one_sym(w->xkb_state, code));
    bool pressed = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    if (translated == KB_GPU_KEY_NONE) return;
    /* Ctrl+C is not a camera turn. Still process releases of a held C. */
    if (pressed && translated == KB_GPU_KEY_C &&
        xkb_state_mod_name_is_active(w->xkb_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
        return;
    push_event(w, (kb_gpu_event){
        .kind = KB_GPU_EVENT_KEY, .key = translated, .pressed = pressed,
        .shift = xkb_state_mod_name_is_active(w->xkb_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0
    });
    kb_gpu_repeat_key(&w->repeat, translated, pressed,
                      w->xkb_keymap && xkb_keymap_key_repeats(w->xkb_keymap, code), monotonic_ns());
}
static void keyboard_modifiers(void*data,struct wl_keyboard*k,uint32_t serial,uint32_t depressed,uint32_t latched,uint32_t locked,uint32_t group)
{kb_gpu_window*w=data;(void)k;(void)serial;if(w->xkb_state)xkb_state_update_mask(w->xkb_state,depressed,latched,locked,0,0,group);}
static void keyboard_repeat(void*d,struct wl_keyboard*k,int32_t rate,int32_t delay){(void)k;kb_gpu_repeat_configure(&((kb_gpu_window*)d)->repeat,rate,delay);}
static const struct wl_keyboard_listener keyboard_listener={keyboard_keymap,keyboard_enter,keyboard_leave,keyboard_key,keyboard_modifiers,keyboard_repeat};

static void seat_capabilities(void*data,struct wl_seat*seat,uint32_t caps)
{kb_gpu_window*w=data;if((caps&WL_SEAT_CAPABILITY_KEYBOARD)&&!w->keyboard){w->keyboard=wl_seat_get_keyboard(seat);wl_keyboard_add_listener(w->keyboard,&keyboard_listener,w);}else if(!(caps&WL_SEAT_CAPABILITY_KEYBOARD)&&w->keyboard){wl_keyboard_destroy(w->keyboard);w->keyboard=NULL;}if((caps&WL_SEAT_CAPABILITY_POINTER)&&!w->pointer){w->pointer=wl_seat_get_pointer(seat);wl_pointer_add_listener(w->pointer,&pointer_listener,w);}else if(!(caps&WL_SEAT_CAPABILITY_POINTER)&&w->pointer){pointer_release_all(w);if(w->pointer_inside)push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_POINTER_LEAVE,.surface_x=w->pointer_x,.surface_y=w->pointer_y});w->pointer_inside=false;w->axis_pending=false;w->axis_x=w->axis_y=0;w->axis_x120=w->axis_y120=0;pointer_destroy(w->pointer);w->pointer=NULL;}}
static void seat_name(void*d,struct wl_seat*s,const char*n){(void)d;(void)s;(void)n;}
static const struct wl_seat_listener seat_listener={seat_capabilities,seat_name};
static void wm_ping(void*d,struct xdg_wm_base*wm,uint32_t serial){(void)d;xdg_wm_base_pong(wm,serial);}
static const struct xdg_wm_base_listener wm_listener={wm_ping};
static void xdg_configure(void*data,struct xdg_surface*s,uint32_t serial){kb_gpu_window*w=data;xdg_surface_ack_configure(s,serial);w->configured=true;}
static const struct xdg_surface_listener xdg_surface_listener={xdg_configure};
static void top_configure(void*data,struct xdg_toplevel*t,int32_t width,int32_t height,struct wl_array*states)
{
 kb_gpu_window*w=data;
 if (!w->configured && width == 0 && height == 0) {
     int client_w = (int)w->width, client_h = (int)w->height;
     kilix_game_initial_size(&w->outputs, KB_GPU_MIN_WIDTH, KB_GPU_MIN_HEIGHT,
                             &client_w, &client_h);
     w->width = (uint32_t)client_w;
     w->height = (uint32_t)client_h;
 }
 uint32_t next_w=kb_gpu_dimension_resolve(width>0?(uint32_t)width:0,w->width,KB_GPU_MIN_WIDTH,KB_GPU_MAX_WIDTH),next_h=kb_gpu_dimension_resolve(height>0?(uint32_t)height:0,w->height,KB_GPU_MIN_HEIGHT,KB_GPU_MAX_HEIGHT);uint32_t*state;bool activated=false,suspended=false;(void)t;if(states&&states->size%sizeof(uint32_t)==0)wl_array_for_each(state,states){if(*state==XDG_TOPLEVEL_STATE_ACTIVATED)activated=true;
 if(*state==XDG_TOPLEVEL_STATE_SUSPENDED)suspended=true;
 }w->activated=activated;w->suspended=suspended;w->width=next_w;w->height=next_h;if(w->egl_window)wl_egl_window_resize(w->egl_window,(int)next_w,(int)next_h,0,0);}
static void top_close(void*data,struct xdg_toplevel*t){kb_gpu_window*w=data;(void)t;w->close=true;}
static void top_bounds(void*d,struct xdg_toplevel*t,int32_t w,int32_t h)
{
    kb_gpu_window *window = d;
    (void)t;
    window->outputs.bound_width = w;
    window->outputs.bound_height = h;
}
static void top_caps(void*d,struct xdg_toplevel*t,struct wl_array*caps){(void)d;(void)t;(void)caps;}
static const struct xdg_toplevel_listener top_listener={top_configure,top_close,top_bounds,top_caps};

static void registry_global(void*data,struct wl_registry*r,uint32_t name,const char*interface,uint32_t version)
{kb_gpu_window*w=data;if(strcmp(interface,wl_compositor_interface.name)==0)w->compositor=wl_registry_bind(r,name,&wl_compositor_interface,version<4u?version:4u);else if(strcmp(interface,xdg_wm_base_interface.name)==0){uint32_t supported=(uint32_t)xdg_wm_base_interface.version;w->wm=wl_registry_bind(r,name,&xdg_wm_base_interface,version<supported?version:supported);xdg_wm_base_add_listener(w->wm,&wm_listener,w);}else if(strcmp(interface,wl_output_interface.name)==0){kilix_game_output_bind(&w->outputs,r,name,version);}else if(strcmp(interface,wl_seat_interface.name)==0){uint32_t bind_version=version<8u?version:8u;w->seat=wl_registry_bind(r,name,&wl_seat_interface,bind_version);wl_seat_add_listener(w->seat,&seat_listener,w);}}
static void registry_remove(void*d,struct wl_registry*r,uint32_t name)
{
    kb_gpu_window *w = d;
    (void)r;
    kilix_game_output_remove(&w->outputs, name);
}
static const struct wl_registry_listener registry_listener={registry_global,registry_remove};

bool kb_gpu_available(void)
{const char*name=getenv("WAYLAND_DISPLAY");if(!name||!*name)return false;struct wl_display*d=wl_display_connect(NULL);if(!d)return false;wl_display_disconnect(d);return true;}

bool kb_gpu_window_create_diagnostic(uint32_t width,uint32_t height,const char*title,kb_gpu_window**out,char*error,uint32_t error_size,kb_gpu_failure*failure)
{
    set_failure(failure,KB_GPU_FAILURE_NONE,0,NULL);
    if(out)*out=NULL;
    if(!out||width<KB_GPU_MIN_WIDTH||height<KB_GPU_MIN_HEIGHT||width>KB_GPU_MAX_WIDTH||height>KB_GPU_MAX_HEIGHT){set_error(error,error_size,"invalid GPU window request");set_failure(failure,KB_GPU_FAILURE_PLATFORM_CREATE,EINVAL,"invalid GPU window request");return false;}kb_gpu_window*w=calloc(1,sizeof*w);if(!w){set_error(error,error_size,"GPU window allocation failed");set_failure(failure,KB_GPU_FAILURE_PLATFORM_CREATE,ENOMEM,"GPU window allocation failed");return false;}w->egl_display=EGL_NO_DISPLAY;w->context=EGL_NO_CONTEXT;w->egl_surface=EGL_NO_SURFACE;w->width=width;w->height=height;w->frame_ready=true;
    w->d=wl_display_connect(NULL);if(!w->d){set_error(error,error_size,"Wayland display unavailable");goto fail;}w->registry=wl_display_get_registry(w->d);wl_registry_add_listener(w->registry,&registry_listener,w);if(wl_display_roundtrip(w->d)<0||!w->compositor||!w->wm){set_error(error,error_size,"Wayland compositor lacks xdg-shell");goto fail;}
    w->xkb_context=xkb_context_new(XKB_CONTEXT_NO_FLAGS);if(!w->xkb_context){set_error(error,error_size,"xkb context creation failed");goto fail;}w->surface=wl_compositor_create_surface(w->compositor);w->xdg_surface=xdg_wm_base_get_xdg_surface(w->wm,w->surface);xdg_surface_add_listener(w->xdg_surface,&xdg_surface_listener,w);w->toplevel=xdg_surface_get_toplevel(w->xdg_surface);xdg_toplevel_add_listener(w->toplevel,&top_listener,w);xdg_toplevel_set_title(w->toplevel,title?title:"Kilix Billiards");xdg_toplevel_set_app_id(w->toplevel,"com.kilix.Billiards");xdg_toplevel_set_min_size(w->toplevel,KB_GPU_MIN_WIDTH,KB_GPU_MIN_HEIGHT);xdg_toplevel_set_max_size(w->toplevel,KB_GPU_MAX_WIDTH,KB_GPU_MAX_HEIGHT);wl_surface_commit(w->surface);while(!w->configured)if(wl_display_dispatch(w->d)<0){set_error(error,error_size,"Wayland initial configure failed");goto fail;}
    kilix_game_outputs_finish(&w->outputs);
    w->egl_display=eglGetDisplay((EGLNativeDisplayType)w->d);EGLint major=0,minor=0;if(w->egl_display==EGL_NO_DISPLAY||!eglInitialize(w->egl_display,&major,&minor)||!eglBindAPI(EGL_OPENGL_API)){set_error(error,error_size,"EGL initialization failed");goto fail;}
    const EGLint ca[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};EGLConfig config;EGLint count=0;if(!eglChooseConfig(w->egl_display,ca,&config,1,&count)||count!=1){set_error(error,error_size,"no EGL window configuration");goto fail;}const EGLint ctx[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};w->context=eglCreateContext(w->egl_display,config,EGL_NO_CONTEXT,ctx);w->egl_window=wl_egl_window_create(w->surface,(int)w->width,(int)w->height);if(w->context==EGL_NO_CONTEXT||!w->egl_window){set_error(error,error_size,"EGL context or native window creation failed");goto fail;}w->egl_surface=eglCreateWindowSurface(w->egl_display,config,(EGLNativeWindowType)w->egl_window,NULL);if(w->egl_surface==EGL_NO_SURFACE||!eglMakeCurrent(w->egl_display,w->egl_surface,w->egl_surface,w->context)){set_error(error,error_size,"EGL window surface failed");goto fail;}w->swap_interval=eglSwapInterval(w->egl_display,1)==EGL_TRUE;*out=w;return true;
fail:set_failure(failure,KB_GPU_FAILURE_PLATFORM_CREATE,(int32_t)eglGetError(),error&&error_size?error:"platform create failed");kb_gpu_window_destroy(w);return false;
}
bool kb_gpu_window_create(uint32_t width,uint32_t height,const char*title,kb_gpu_window**out,char*error,uint32_t error_size)
{return kb_gpu_window_create_diagnostic(width,height,title,out,error,error_size,NULL);}

void kb_gpu_window_destroy(kb_gpu_window*w)
{if(!w)return;if(w->frame_callback)wl_callback_destroy(w->frame_callback);if(w->egl_display!=EGL_NO_DISPLAY)eglMakeCurrent(w->egl_display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(w->egl_surface!=EGL_NO_SURFACE)eglDestroySurface(w->egl_display,w->egl_surface);if(w->context!=EGL_NO_CONTEXT)eglDestroyContext(w->egl_display,w->context);if(w->egl_display!=EGL_NO_DISPLAY)eglTerminate(w->egl_display);if(w->egl_window)wl_egl_window_destroy(w->egl_window);xkb_state_unref(w->xkb_state);xkb_keymap_unref(w->xkb_keymap);xkb_context_unref(w->xkb_context);pointer_destroy(w->pointer);if(w->keyboard)wl_keyboard_destroy(w->keyboard);if(w->seat)wl_seat_destroy(w->seat);if(w->toplevel)xdg_toplevel_destroy(w->toplevel);if(w->xdg_surface)xdg_surface_destroy(w->xdg_surface);if(w->surface)wl_surface_destroy(w->surface);if(w->wm)xdg_wm_base_destroy(w->wm);if(w->compositor)wl_compositor_destroy(w->compositor);kilix_game_outputs_finish(&w->outputs);if(w->registry)wl_registry_destroy(w->registry);if(w->d)wl_display_disconnect(w->d);free(w);}

bool kb_gpu_window_dispatch(kb_gpu_window*w,int timeout_ms)
{kb_gpu_event repeated;if(!w||!w->d)return false;if(wl_display_dispatch_pending(w->d)<0)return false;if(kb_gpu_repeat_next(&w->repeat,monotonic_ns(),&repeated))push_event(w,repeated);short events=POLLIN;if(wl_display_flush(w->d)<0){if(errno!=EAGAIN)return false;events=(short)(events|POLLOUT);}struct pollfd p={wl_display_get_fd(w->d),events,0};int ready;do{ready=poll(&p,1,timeout_ms);}while(ready<0&&errno==EINTR);if(ready<0)return false;if(ready==0)return true;if(p.revents&(POLLERR|POLLHUP|POLLNVAL))return false;if((p.revents&POLLOUT)&&wl_display_flush(w->d)<0&&errno!=EAGAIN)return false;if(p.revents&POLLIN)return wl_display_dispatch(w->d)>=0;return true;}
bool kb_gpu_window_next_event(kb_gpu_window*w,kb_gpu_event*event){if(!w||!kb_gpu_event_buffer_pop(&w->event_buffer,event))return false;if(event->kind==KB_GPU_EVENT_KEY&&event->repeat&&w->xkb_state)event->shift=xkb_state_mod_name_is_active(w->xkb_state,XKB_MOD_NAME_SHIFT,XKB_STATE_MODS_EFFECTIVE)>0;return true;}
bool kb_gpu_window_should_close(const kb_gpu_window*w){return !w||w->close;}
static void frame_done(void*data,struct wl_callback*callback,uint32_t time)
{kb_gpu_window*w=data;(void)time;if(callback)wl_callback_destroy(callback);if(w&&w->frame_callback==callback){w->frame_callback=NULL;w->frame_ready=true;}}
static const struct wl_callback_listener frame_listener={frame_done};
bool kb_gpu_window_renderable(const kb_gpu_window*w){return w&&kb_gpu_surface_renderable(w->configured,w->suspended);}
bool kb_gpu_window_frame_ready(const kb_gpu_window*w){return w&&w->frame_ready;}
bool kb_gpu_window_request_frame(kb_gpu_window*w){if(!kb_gpu_window_renderable(w)||!w->frame_ready||w->frame_callback)return false;w->frame_callback=wl_surface_frame(w->surface);if(!w->frame_callback)return false;wl_callback_add_listener(w->frame_callback,&frame_listener,w);w->frame_ready=false;return true;}
kb_gpu_present_mode kb_gpu_window_present_mode(const kb_gpu_window*w){return kb_gpu_present_mode_select(w&&w->swap_interval);}
uint32_t kb_gpu_window_width(const kb_gpu_window*w){return w?w->width:0;}
uint32_t kb_gpu_window_height(const kb_gpu_window*w){return w?w->height:0;}
bool kb_gpu_window_swap_diagnostic(kb_gpu_window*w,kb_gpu_failure*failure)
{set_failure(failure,KB_GPU_FAILURE_NONE,0,NULL);if(!w){set_failure(failure,KB_GPU_FAILURE_SWAP,EINVAL,"invalid GPU window");return false;}if(eglSwapBuffers(w->egl_display,w->egl_surface)==EGL_TRUE){w->failure=(kb_gpu_failure){0};return true;}set_failure(&w->failure,KB_GPU_FAILURE_SWAP,(int32_t)eglGetError(),"eglSwapBuffers failed");if(failure)*failure=w->failure;return false;}
bool kb_gpu_window_swap(kb_gpu_window*w){return kb_gpu_window_swap_diagnostic(w,NULL);}
kb_gpu_failure kb_gpu_window_get_failure(const kb_gpu_window*w)
{return w?w->failure:(kb_gpu_failure){0};}

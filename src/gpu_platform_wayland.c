#include "kb_gpu.h"
#include "kb_gpu_platform.h"
#include "xdg-shell-client-protocol.h"

#include <EGL/egl.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

struct kb_gpu_window {
    struct wl_display*d;struct wl_registry*registry;struct wl_compositor*compositor;
    struct wl_surface*surface;struct wl_seat*seat;struct wl_keyboard*keyboard;
    struct xdg_wm_base*wm;struct xdg_surface*xdg_surface;struct xdg_toplevel*toplevel;
    struct wl_egl_window*egl_window;EGLDisplay egl_display;EGLContext context;EGLSurface egl_surface;
    struct xkb_context*xkb_context;struct xkb_keymap*xkb_keymap;struct xkb_state*xkb_state;
    kb_gpu_event_buffer event_buffer;uint32_t width,height;
    bool configured,close;
};

static void set_error(char*out,uint32_t size,const char*message){if(out&&size)(void)snprintf(out,size,"%s",message);}

static void push_event(kb_gpu_window*w,kb_gpu_event e){(void)kb_gpu_event_buffer_push(&w->event_buffer,e);}
static void reset_key_state(kb_gpu_window*w){if(!w->xkb_keymap)return;struct xkb_state*next=xkb_state_new(w->xkb_keymap);if(next){xkb_state_unref(w->xkb_state);w->xkb_state=next;}}
static void focus_event(kb_gpu_window*w,bool focused)
{bool discarded=w->event_buffer.read_at!=w->event_buffer.write_at||w->event_buffer.overflow_pending;reset_key_state(w);kb_gpu_event_buffer_reset(&w->event_buffer);if(discarded)push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_OVERFLOW});push_event(w,(kb_gpu_event){.kind=KB_GPU_EVENT_FOCUS,.focused=focused});}

static kb_gpu_key translate(xkb_keysym_t s)
{switch(s){case XKB_KEY_Escape:return KB_GPU_KEY_ESCAPE;case XKB_KEY_Return:return KB_GPU_KEY_ENTER;case XKB_KEY_space:return KB_GPU_KEY_SPACE;case XKB_KEY_Left:return KB_GPU_KEY_LEFT;case XKB_KEY_Right:return KB_GPU_KEY_RIGHT;case XKB_KEY_Up:return KB_GPU_KEY_UP;case XKB_KEY_Down:return KB_GPU_KEY_DOWN;case XKB_KEY_a:case XKB_KEY_A:return KB_GPU_KEY_A;case XKB_KEY_c:case XKB_KEY_C:return KB_GPU_KEY_C;case XKB_KEY_d:case XKB_KEY_D:return KB_GPU_KEY_D;case XKB_KEY_g:case XKB_KEY_G:return KB_GPU_KEY_G;case XKB_KEY_h:case XKB_KEY_H:return KB_GPU_KEY_H;case XKB_KEY_i:case XKB_KEY_I:return KB_GPU_KEY_I;case XKB_KEY_j:case XKB_KEY_J:return KB_GPU_KEY_J;case XKB_KEY_k:case XKB_KEY_K:return KB_GPU_KEY_K;case XKB_KEY_l:case XKB_KEY_L:return KB_GPU_KEY_L;case XKB_KEY_o:case XKB_KEY_O:return KB_GPU_KEY_O;case XKB_KEY_p:case XKB_KEY_P:return KB_GPU_KEY_P;case XKB_KEY_q:case XKB_KEY_Q:return KB_GPU_KEY_Q;case XKB_KEY_r:case XKB_KEY_R:return KB_GPU_KEY_R;case XKB_KEY_s:case XKB_KEY_S:return KB_GPU_KEY_S;case XKB_KEY_v:case XKB_KEY_V:return KB_GPU_KEY_V;case XKB_KEY_w:case XKB_KEY_W:return KB_GPU_KEY_W;case XKB_KEY_x:case XKB_KEY_X:return KB_GPU_KEY_X;case XKB_KEY_bracketleft:return KB_GPU_KEY_LEFT_BRACKET;case XKB_KEY_bracketright:return KB_GPU_KEY_RIGHT_BRACKET;case XKB_KEY_Tab:return KB_GPU_KEY_TAB;default:return KB_GPU_KEY_NONE;}}

static void keyboard_keymap(void*data,struct wl_keyboard*k,uint32_t format,int32_t fd,uint32_t size)
{kb_gpu_window*w=data;(void)k;if(format!=WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1){close(fd);return;}char*map=mmap(NULL,size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);if(map==MAP_FAILED)return;struct xkb_keymap*keymap=xkb_keymap_new_from_string(w->xkb_context,map,XKB_KEYMAP_FORMAT_TEXT_V1,XKB_KEYMAP_COMPILE_NO_FLAGS);munmap(map,size);if(!keymap)return;struct xkb_state*state=xkb_state_new(keymap);if(!state){xkb_keymap_unref(keymap);return;}xkb_state_unref(w->xkb_state);xkb_keymap_unref(w->xkb_keymap);w->xkb_keymap=keymap;w->xkb_state=state;}
static void keyboard_enter(void*d,struct wl_keyboard*k,uint32_t serial,struct wl_surface*s,struct wl_array*keys){kb_gpu_window*w=d;(void)k;(void)serial;(void)s;(void)keys;focus_event(w,true);}
static void keyboard_leave(void*d,struct wl_keyboard*k,uint32_t serial,struct wl_surface*s){kb_gpu_window*w=d;(void)k;(void)serial;(void)s;focus_event(w,false);}
static void keyboard_key(void*data,struct wl_keyboard*k,uint32_t serial,uint32_t time,uint32_t key,uint32_t state)
{kb_gpu_window*w=data;(void)k;(void)serial;(void)time;if(!w->xkb_state)return;xkb_keysym_t sym=xkb_state_key_get_one_sym(w->xkb_state,key+8u);kb_gpu_key translated=translate(sym);if(translated!=KB_GPU_KEY_NONE)push_event(w,(kb_gpu_event){KB_GPU_EVENT_KEY,translated,state==WL_KEYBOARD_KEY_STATE_PRESSED,false,false});}
static void keyboard_modifiers(void*data,struct wl_keyboard*k,uint32_t serial,uint32_t depressed,uint32_t latched,uint32_t locked,uint32_t group)
{kb_gpu_window*w=data;(void)k;(void)serial;if(w->xkb_state)xkb_state_update_mask(w->xkb_state,depressed,latched,locked,0,0,group);}
static void keyboard_repeat(void*d,struct wl_keyboard*k,int32_t rate,int32_t delay){(void)d;(void)k;(void)rate;(void)delay;}
static const struct wl_keyboard_listener keyboard_listener={keyboard_keymap,keyboard_enter,keyboard_leave,keyboard_key,keyboard_modifiers,keyboard_repeat};

static void seat_capabilities(void*data,struct wl_seat*seat,uint32_t caps)
{kb_gpu_window*w=data;if((caps&WL_SEAT_CAPABILITY_KEYBOARD)&&!w->keyboard){w->keyboard=wl_seat_get_keyboard(seat);wl_keyboard_add_listener(w->keyboard,&keyboard_listener,w);}else if(!(caps&WL_SEAT_CAPABILITY_KEYBOARD)&&w->keyboard){wl_keyboard_destroy(w->keyboard);w->keyboard=NULL;}}
static void seat_name(void*d,struct wl_seat*s,const char*n){(void)d;(void)s;(void)n;}
static const struct wl_seat_listener seat_listener={seat_capabilities,seat_name};
static void wm_ping(void*d,struct xdg_wm_base*wm,uint32_t serial){(void)d;xdg_wm_base_pong(wm,serial);}
static const struct xdg_wm_base_listener wm_listener={wm_ping};
static void xdg_configure(void*data,struct xdg_surface*s,uint32_t serial){kb_gpu_window*w=data;xdg_surface_ack_configure(s,serial);w->configured=true;}
static const struct xdg_surface_listener xdg_surface_listener={xdg_configure};
static void top_configure(void*data,struct xdg_toplevel*t,int32_t width,int32_t height,struct wl_array*states)
{kb_gpu_window*w=data;(void)t;(void)states;uint32_t next_w=kb_gpu_dimension_resolve(width>0?(uint32_t)width:0,w->width,KB_GPU_MIN_WIDTH,KB_GPU_MAX_WIDTH),next_h=kb_gpu_dimension_resolve(height>0?(uint32_t)height:0,w->height,KB_GPU_MIN_HEIGHT,KB_GPU_MAX_HEIGHT);w->width=next_w;w->height=next_h;if(w->egl_window)wl_egl_window_resize(w->egl_window,(int)next_w,(int)next_h,0,0);}
static void top_close(void*data,struct xdg_toplevel*t){kb_gpu_window*w=data;(void)t;w->close=true;}
static void top_bounds(void*d,struct xdg_toplevel*t,int32_t w,int32_t h){(void)d;(void)t;(void)w;(void)h;}
static void top_caps(void*d,struct xdg_toplevel*t,struct wl_array*caps){(void)d;(void)t;(void)caps;}
static const struct xdg_toplevel_listener top_listener={top_configure,top_close,top_bounds,top_caps};

static void registry_global(void*data,struct wl_registry*r,uint32_t name,const char*interface,uint32_t version)
{kb_gpu_window*w=data;if(strcmp(interface,wl_compositor_interface.name)==0)w->compositor=wl_registry_bind(r,name,&wl_compositor_interface,version<4u?version:4u);else if(strcmp(interface,xdg_wm_base_interface.name)==0){w->wm=wl_registry_bind(r,name,&xdg_wm_base_interface,version<2u?version:2u);xdg_wm_base_add_listener(w->wm,&wm_listener,w);}else if(strcmp(interface,wl_seat_interface.name)==0){w->seat=wl_registry_bind(r,name,&wl_seat_interface,version<5u?version:5u);wl_seat_add_listener(w->seat,&seat_listener,w);}}
static void registry_remove(void*d,struct wl_registry*r,uint32_t name){(void)d;(void)r;(void)name;}
static const struct wl_registry_listener registry_listener={registry_global,registry_remove};

bool kb_gpu_available(void)
{const char*name=getenv("WAYLAND_DISPLAY");if(!name||!*name)return false;struct wl_display*d=wl_display_connect(NULL);if(!d)return false;wl_display_disconnect(d);return true;}

bool kb_gpu_window_create(uint32_t width,uint32_t height,const char*title,kb_gpu_window**out,char*error,uint32_t error_size)
{
    if(out)*out=NULL;
    if(!out||width<KB_GPU_MIN_WIDTH||height<KB_GPU_MIN_HEIGHT||width>KB_GPU_MAX_WIDTH||height>KB_GPU_MAX_HEIGHT){set_error(error,error_size,"invalid GPU window request");return false;}kb_gpu_window*w=calloc(1,sizeof*w);if(!w){set_error(error,error_size,"GPU window allocation failed");return false;}w->egl_display=EGL_NO_DISPLAY;w->context=EGL_NO_CONTEXT;w->egl_surface=EGL_NO_SURFACE;w->width=width;w->height=height;
    w->d=wl_display_connect(NULL);if(!w->d){set_error(error,error_size,"Wayland display unavailable");goto fail;}w->registry=wl_display_get_registry(w->d);wl_registry_add_listener(w->registry,&registry_listener,w);if(wl_display_roundtrip(w->d)<0||!w->compositor||!w->wm){set_error(error,error_size,"Wayland compositor lacks xdg-shell");goto fail;}
    w->xkb_context=xkb_context_new(XKB_CONTEXT_NO_FLAGS);if(!w->xkb_context){set_error(error,error_size,"xkb context creation failed");goto fail;}w->surface=wl_compositor_create_surface(w->compositor);w->xdg_surface=xdg_wm_base_get_xdg_surface(w->wm,w->surface);xdg_surface_add_listener(w->xdg_surface,&xdg_surface_listener,w);w->toplevel=xdg_surface_get_toplevel(w->xdg_surface);xdg_toplevel_add_listener(w->toplevel,&top_listener,w);xdg_toplevel_set_title(w->toplevel,title?title:"Kilix Billiards");xdg_toplevel_set_app_id(w->toplevel,"com.kilix.Billiards");xdg_toplevel_set_min_size(w->toplevel,KB_GPU_MIN_WIDTH,KB_GPU_MIN_HEIGHT);xdg_toplevel_set_max_size(w->toplevel,KB_GPU_MAX_WIDTH,KB_GPU_MAX_HEIGHT);wl_surface_commit(w->surface);while(!w->configured)if(wl_display_dispatch(w->d)<0){set_error(error,error_size,"Wayland initial configure failed");goto fail;}
    w->egl_display=eglGetDisplay((EGLNativeDisplayType)w->d);EGLint major=0,minor=0;if(w->egl_display==EGL_NO_DISPLAY||!eglInitialize(w->egl_display,&major,&minor)||!eglBindAPI(EGL_OPENGL_API)){set_error(error,error_size,"EGL initialization failed");goto fail;}
    const EGLint ca[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};EGLConfig config;EGLint count=0;if(!eglChooseConfig(w->egl_display,ca,&config,1,&count)||count!=1){set_error(error,error_size,"no EGL window configuration");goto fail;}const EGLint ctx[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};w->context=eglCreateContext(w->egl_display,config,EGL_NO_CONTEXT,ctx);w->egl_window=wl_egl_window_create(w->surface,(int)w->width,(int)w->height);if(w->context==EGL_NO_CONTEXT||!w->egl_window){set_error(error,error_size,"EGL context or native window creation failed");goto fail;}w->egl_surface=eglCreateWindowSurface(w->egl_display,config,(EGLNativeWindowType)w->egl_window,NULL);if(w->egl_surface==EGL_NO_SURFACE||!eglMakeCurrent(w->egl_display,w->egl_surface,w->egl_surface,w->context)){set_error(error,error_size,"EGL window surface failed");goto fail;}eglSwapInterval(w->egl_display,1);*out=w;return true;
fail:kb_gpu_window_destroy(w);return false;
}

void kb_gpu_window_destroy(kb_gpu_window*w)
{if(!w)return;if(w->egl_display!=EGL_NO_DISPLAY)eglMakeCurrent(w->egl_display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(w->egl_surface!=EGL_NO_SURFACE)eglDestroySurface(w->egl_display,w->egl_surface);if(w->context!=EGL_NO_CONTEXT)eglDestroyContext(w->egl_display,w->context);if(w->egl_display!=EGL_NO_DISPLAY)eglTerminate(w->egl_display);if(w->egl_window)wl_egl_window_destroy(w->egl_window);xkb_state_unref(w->xkb_state);xkb_keymap_unref(w->xkb_keymap);xkb_context_unref(w->xkb_context);if(w->keyboard)wl_keyboard_destroy(w->keyboard);if(w->seat)wl_seat_destroy(w->seat);if(w->toplevel)xdg_toplevel_destroy(w->toplevel);if(w->xdg_surface)xdg_surface_destroy(w->xdg_surface);if(w->surface)wl_surface_destroy(w->surface);if(w->wm)xdg_wm_base_destroy(w->wm);if(w->compositor)wl_compositor_destroy(w->compositor);if(w->registry)wl_registry_destroy(w->registry);if(w->d)wl_display_disconnect(w->d);free(w);}

bool kb_gpu_window_dispatch(kb_gpu_window*w,int timeout_ms)
{if(!w||!w->d)return false;if(wl_display_dispatch_pending(w->d)<0)return false;short events=POLLIN;if(wl_display_flush(w->d)<0){if(errno!=EAGAIN)return false;events=(short)(events|POLLOUT);}struct pollfd p={wl_display_get_fd(w->d),events,0};int ready;do{ready=poll(&p,1,timeout_ms);}while(ready<0&&errno==EINTR);if(ready<0)return false;if(ready==0)return true;if(p.revents&(POLLERR|POLLHUP|POLLNVAL))return false;if((p.revents&POLLOUT)&&wl_display_flush(w->d)<0&&errno!=EAGAIN)return false;if(p.revents&POLLIN)return wl_display_dispatch(w->d)>=0;return true;}
bool kb_gpu_window_next_event(kb_gpu_window*w,kb_gpu_event*event){return w&&kb_gpu_event_buffer_pop(&w->event_buffer,event);}
bool kb_gpu_window_should_close(const kb_gpu_window*w){return !w||w->close;}
uint32_t kb_gpu_window_width(const kb_gpu_window*w){return w?w->width:0;}
uint32_t kb_gpu_window_height(const kb_gpu_window*w){return w?w->height:0;}
bool kb_gpu_window_swap(kb_gpu_window*w){return w&&eglSwapBuffers(w->egl_display,w->egl_surface)==EGL_TRUE;}

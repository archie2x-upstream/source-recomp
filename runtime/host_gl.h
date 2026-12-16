// OpenGL de l'hôte pour les ponts GL (gl.c, sdl_video.c) : OpenGL.framework
// legacy sur macOS, gl4es (OpenGL 2.1 de bureau sur OpenGL ES) sur iOS,
// libGL (Mesa) par SDL sur Linux.
#pragma once
#include "host.h"
#if TARGET_OS_IPHONE
#include "ios/gl_ios.h"
typedef CGLShareGroupObj RtHostGLShareGroup;
#define rt_host_gl_current_context CGLGetCurrentContext
static inline RtHostGLShareGroup rt_host_gl_share(void) { return CGLGetShareGroup(CGLGetCurrentContext()); }
static inline void rt_host_gl_register(void *context, void *shared) { (void)context; (void)shared; }
static inline void rt_host_gl_unregister(void *context) { (void)context; }
#elif defined(__APPLE__)
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <dlfcn.h>
typedef CGLShareGroupObj RtHostGLShareGroup;
#define rt_host_gl_current_context CGLGetCurrentContext
static inline RtHostGLShareGroup rt_host_gl_share(void) { return CGLGetShareGroup(CGLGetCurrentContext()); }
static inline void rt_host_gl_register(void *context, void *shared) { (void)context; (void)shared; }
static inline void rt_host_gl_unregister(void *context) { (void)context; }
static inline void *rt_host_gl_open(void) {
    return dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL);
}
static inline void *rt_host_gl_symbol(void *library, const char *name) { return dlsym(library, name); }
#elif defined(__linux__)
#define GL_GLEXT_PROTOTYPES 1
#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <dlfcn.h>
typedef void *RtHostGLShareGroup;
#define rt_host_gl_current_context SDL_GL_GetCurrentContext
RtHostGLShareGroup rt_host_gl_share(void);
void rt_host_gl_register(void *context, void *shared);
void rt_host_gl_unregister(void *context);
static inline void *rt_host_gl_open(void) { return dlopen("libGL.so.1", RTLD_LAZY | RTLD_LOCAL); }
static inline void *rt_host_gl_symbol(void *library, const char *name) { return dlsym(library, name); }
#endif

// APPLE_row_bytes pixel-store parameters; 0 where the host lacks them (Mesa
// has the names but not the extension), which gl.c then skips.
#ifdef __APPLE__
#define RT_GL_UNPACK_ROW_BYTES GL_UNPACK_ROW_BYTES_APPLE
#define RT_GL_PACK_ROW_BYTES GL_PACK_ROW_BYTES_APPLE
#else
#define RT_GL_UNPACK_ROW_BYTES 0
#define RT_GL_PACK_ROW_BYTES 0
#endif

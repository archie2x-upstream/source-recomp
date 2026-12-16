// GL share groups on Linux (runtime/host_gl.c): destroying the last context of a
// group frees the bridge's state for its buffers. macOS: checks_gl.c.
#ifdef __linux__
#include "checks.h"
#include "host_gl.h"
#include <stdarg.h>
#include <stdio.h>

#define STACK 0x20010000u
#define DATA 0x20012000u

static uint32_t gl(const char *name, unsigned n, ...) {
    CPU cpu;
    uint32_t fn = rt_gl_proc_address(name);
    assert(fn);
    va_list list; va_start(list, n);
    for (unsigned i = 0; i < n; ++i) W32(STACK + 4 * i, va_arg(list, uint32_t));
    va_end(list);
    rt_cpu_reset(&cpu); cpu.esp = STACK;
    rt_call(&cpu, fn, RT_RETURN_SENTINEL);
    return cpu.eax;
}
static uint32_t mapped_buffer(void) {
    gl("glGenBuffersARB", 2, 1, DATA);
    gl("glBindBufferARB", 2, GL_ARRAY_BUFFER, R32(DATA));
    gl("glBufferDataARB", 4, GL_ARRAY_BUFFER, 64, 0, GL_STREAM_DRAW);
    uint32_t mirror = gl("glMapBufferARB", 2, GL_ARRAY_BUFFER, GL_WRITE_ONLY);
    assert(mirror && rt_heap_usable_size(mirror));
    return mirror;
}

RT_CHECK(host_gl_frees_a_share_group_with_its_last_context) {
    SDL_Window *window = NULL;
    SDL_GLContext first = NULL;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        window = SDL_CreateWindow("checks", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (window) first = SDL_GL_CreateContext(window);
    }
    if (!first) {
        fprintf(stderr, "skip: no OpenGL context (%s)\n", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return;
    }
    rt_host_gl_register(first, NULL);
    uint32_t kept = mapped_buffer();
    SDL_GLContext second = SDL_GL_CreateContext(window);
    assert(second);
    rt_host_gl_register(second, NULL);
    void *group = rt_host_gl_share();
    uint32_t mirror = mapped_buffer();
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    SDL_GLContext third = SDL_GL_CreateContext(window);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    assert(third);
    rt_host_gl_register(third, second);
    assert(rt_host_gl_share() == group);

    rt_host_gl_unregister(second); SDL_GL_DeleteContext(second);
    assert(rt_heap_usable_size(mirror));        // the third context still shares the buffer
    rt_host_gl_unregister(third); SDL_GL_DeleteContext(third);
    assert(!rt_heap_usable_size(mirror) && rt_heap_usable_size(kept));
    rt_host_gl_unregister(first); SDL_GL_DeleteContext(first);
    assert(!rt_heap_usable_size(kept));
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
#endif

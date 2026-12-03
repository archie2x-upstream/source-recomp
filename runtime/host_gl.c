#include "host_gl.h"
#ifdef __linux__
#include <pthread.h>
#include <stdlib.h>
// SDL exposes sharing at context creation, but no share-group query afterward.
// Keep group identity alive while any of its contexts remains registered.
typedef struct Group { size_t refs; } Group;
typedef struct Context { void *context; Group *group; struct Context *next; } Context;
static Context *contexts;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Context *find(void *context) {
    for (Context *c = contexts; c; c = c->next) if (c->context == context) return c;
    return NULL;
}
void rt_host_gl_register(void *context, void *shared) {
    Context *entry = calloc(1, sizeof(*entry));
    if (!entry) abort();
    pthread_mutex_lock(&lock);
    Context *parent = find(shared);
    entry->group = parent ? parent->group : calloc(1, sizeof(Group));
    if (!entry->group) abort();
    ++entry->group->refs;
    entry->context = context; entry->next = contexts; contexts = entry;
    pthread_mutex_unlock(&lock);
}
void rt_host_gl_unregister(void *context) {
    pthread_mutex_lock(&lock);
    Context **at = &contexts;
    while (*at && (*at)->context != context) at = &(*at)->next;
    if (*at) { Context *old = *at; *at = old->next;
        // The GL bridge retains buffer mirrors keyed by group identity, so do
        // not recycle the token for an unrelated future group.
        --old->group->refs;
        free(old);
    }
    pthread_mutex_unlock(&lock);
}
RtHostGLShareGroup rt_host_gl_share(void) {
    void *current = SDL_GL_GetCurrentContext();
    pthread_mutex_lock(&lock);
    Context *entry = find(current);
    void *group = entry ? (void *)entry->group : current;
    pthread_mutex_unlock(&lock);
    return group;
}
#endif

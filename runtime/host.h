// Host OS services shared by the native bridges.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <pthread.h>
#include <time.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#include <TargetConditionals.h>
#include <mach/mach_time.h>
#include <os/lock.h>
typedef os_unfair_lock RtHostLock;
#define RT_HOST_LOCK_INIT OS_UNFAIR_LOCK_INIT
#define rt_host_lock os_unfair_lock_lock
#define rt_host_unlock os_unfair_lock_unlock
#define rt_host_is_main_thread pthread_main_np
#define rt_host_ticks mach_absolute_time
#define RtHostTimebase mach_timebase_info_data_t
#define rt_host_timebase mach_timebase_info
#define RT_STAT_ATIME st_atimespec
#define RT_STAT_MTIME st_mtimespec
#define RT_STAT_CTIME st_ctimespec
#else
#include <ucontext.h>
#define TARGET_OS_IPHONE 0
typedef pthread_mutex_t RtHostLock;
#define RT_HOST_LOCK_INIT PTHREAD_MUTEX_INITIALIZER
#define rt_host_lock pthread_mutex_lock
#define rt_host_unlock pthread_mutex_unlock
int rt_host_is_main_thread(void);
uint64_t rt_host_ticks(void);
typedef struct { uint32_t numer, denom; } RtHostTimebase;
static inline int rt_host_timebase(RtHostTimebase *base) { base->numer = base->denom = 1; return 0; }
#define RT_STAT_ATIME st_atim
#define RT_STAT_MTIME st_mtim
#define RT_STAT_CTIME st_ctim
#endif
int rt_host_executable(char *path, uint32_t *size);
uint64_t rt_host_memory(void);
// Actual host mapping permissions, including the guard outside guest memory.
int rt_host_region(const void *address, uintptr_t *end, int *protection);
uint64_t rt_host_monotonic_ns(void);
#if defined(__aarch64__)
static inline uintptr_t rt_host_pc(const ucontext_t *uc) {
#ifdef __APPLE__
    return uc->uc_mcontext->__ss.__pc;
#else
    return uc->uc_mcontext.pc;
#endif
}
static inline uintptr_t rt_host_lr(const ucontext_t *uc) {
#ifdef __APPLE__
    return uc->uc_mcontext->__ss.__lr;
#else
    return uc->uc_mcontext.regs[30];
#endif
}
static inline uintptr_t rt_host_fp(const ucontext_t *uc) {
#ifdef __APPLE__
    return uc->uc_mcontext->__ss.__fp;
#else
    return uc->uc_mcontext.regs[29];
#endif
}
#endif

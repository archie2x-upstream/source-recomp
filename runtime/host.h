// Host OS services shared by the native bridges. Each host has one block of
// types and macros here and one file of functions: host_darwin.c (macOS and
// iOS) and host_linux.c. Bridges use these instead of testing the OS
// themselves; RT_HOST_MACOS (Cocoa), RT_HOST_METAL and TARGET_OS_IPHONE
// (gl4es, UIKit) remain for what really differs.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <pthread.h>
#include <time.h>
#include <sys/socket.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#include <sys/mount.h>
#include <netinet/tcp.h>
#include <TargetConditionals.h>
#include <mach/mach_time.h>
#include <os/lock.h>
#define RT_HOST_MACOS (!TARGET_OS_IPHONE)
#define RT_HOST_METAL 1
#define RT_HOST_CPU_NAME "Apple Silicon"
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
#define RT_HOST_TCP_KEEPIDLE TCP_KEEPALIVE
#define RT_HOST_UC_PC(uc) ((uc)->uc_mcontext->__ss.__pc)
#define RT_HOST_UC_LR(uc) ((uc)->uc_mcontext->__ss.__lr)
#define RT_HOST_UC_FP(uc) ((uc)->uc_mcontext->__ss.__fp)
// BSD socket addresses carry their length in their first byte.
static inline void rt_host_sockaddr_set_len(void *address, socklen_t length) {
    ((struct sockaddr *)address)->sa_len = (uint8_t)length;
}
static inline socklen_t rt_host_sockaddr_len(const void *address) {
    return ((const struct sockaddr *)address)->sa_len;
}
#else
#include <ucontext.h>
#include <sys/vfs.h>
#include <netinet/tcp.h>
#define TARGET_OS_IPHONE 0
#define RT_HOST_MACOS 0
#define RT_HOST_METAL 0
#define RT_HOST_CPU_NAME "ARM64"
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
#define RT_HOST_TCP_KEEPIDLE TCP_KEEPIDLE
#define RT_HOST_UC_PC(uc) ((uc)->uc_mcontext.pc)
#define RT_HOST_UC_LR(uc) ((uc)->uc_mcontext.regs[30])
#define RT_HOST_UC_FP(uc) ((uc)->uc_mcontext.regs[29])
// Linux socket addresses have no length field: the length travels apart.
static inline void rt_host_sockaddr_set_len(void *address, socklen_t length) { (void)address; (void)length; }
static inline socklen_t rt_host_sockaddr_len(const void *address) { (void)address; return 0; }
#endif

// Process and memory.
int rt_host_executable(char *path, uint32_t *size);
uint64_t rt_host_memory(void);
uint64_t rt_host_monotonic_ns(void);
// Actual host mapping permissions, including the guard outside guest memory.
int rt_host_region(const void *address, uintptr_t *end, int *protection);
// Resident size of this process in bytes.
int rt_host_resident(uint64_t *bytes);
// Size of the L2 cache in bytes, 0 if unknown.
uint64_t rt_host_l2_cache(void);
// Linux /proc/meminfo lines for the host's memory and swap.
int rt_host_write_meminfo(FILE *out);
// Arguments of another process, NUL-separated as in /proc/<pid>/cmdline.
int rt_host_write_process_args(FILE *out, int pid);

// Threads.
// Names the calling thread.
void rt_host_name_thread(const char *name);
// Interactive priority, where the host has one: for the main thread itself,
// and for the game's threads (audio mixing, jobs) through their attributes.
void rt_host_main_thread_interactive(void);
int rt_host_thread_attr_interactive(pthread_attr_t *attr);
// pthread_cond_wait until a CLOCK_MONOTONIC deadline; ETIMEDOUT after it.
int rt_host_cond_wait_until(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *deadline);

// Files.
// 1 if the volume holding path compares names without case.
int rt_host_case_insensitive(const char *path);
// 1 if path is a native library of this host (Mach-O or ELF64 AArch64).
int rt_host_is_native_image(const char *path);
// Linux statfs fields: f_type magic (0 if unknown), mount flags, fsid words.
uint32_t rt_host_statfs_type(const struct statfs *s);
uint32_t rt_host_statfs_flags(const struct statfs *s);
uint32_t rt_host_statfs_fsid(const struct statfs *s, int word);

#if defined(__aarch64__)
static inline uintptr_t rt_host_pc(const ucontext_t *uc) { return RT_HOST_UC_PC(uc); }
static inline uintptr_t rt_host_lr(const ucontext_t *uc) { return RT_HOST_UC_LR(uc); }
static inline uintptr_t rt_host_fp(const ucontext_t *uc) { return RT_HOST_UC_FP(uc); }
#endif

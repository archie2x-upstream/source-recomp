// Host OS services (host.h) for Linux.
#ifdef __linux__
#include "host.h"
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/sysinfo.h>

uint64_t rt_host_monotonic_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}
uint64_t rt_host_ticks(void) { return rt_host_monotonic_ns(); }
int rt_host_is_main_thread(void) { return (pid_t)syscall(SYS_gettid) == getpid(); }

static int copy_file(FILE *out, const char *path) {
    FILE *in = fopen(path, "rb");
    if (!in) return -1;
    char bytes[4096]; size_t n; int error = 0;
    while ((n = fread(bytes, 1, sizeof(bytes), in)))
        if (fwrite(bytes, 1, n, out) != n) { error = -1; break; }
    if (ferror(in)) error = -1;
    fclose(in);
    return error;
}

int rt_host_executable(char *path, uint32_t *size) {
    if (!*size) { errno = ENAMETOOLONG; return -1; }
    ssize_t n = readlink("/proc/self/exe", path, *size);
    if (n < 0) return -1;
    if ((uint64_t)n >= *size) { errno = ENAMETOOLONG; return -1; }
    path[n] = 0;
    return 0;
}

uint64_t rt_host_memory(void) {
    struct sysinfo info;
    return sysinfo(&info) ? 0 : (uint64_t)info.totalram * info.mem_unit;
}

int rt_host_region(const void *address, uintptr_t *end, int *protection) {
    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) return -1;
    char line[4096], permissions[5];
    unsigned long start, limit;
    int result = -1;
    while (fgets(line, sizeof(line), maps)) {
        if (sscanf(line, "%lx-%lx %4s", &start, &limit, permissions) != 3) continue;
        if ((uintptr_t)address < start || (uintptr_t)address >= limit) continue;
        *end = limit;
        *protection = (permissions[0] == 'r' ? PROT_READ : 0) |
                      (permissions[1] == 'w' ? PROT_WRITE : 0) |
                      (permissions[2] == 'x' ? PROT_EXEC : 0);
        result = 0;
        break;
    }
    fclose(maps);
    return result;
}

int rt_host_resident(uint64_t *bytes) {
    FILE *in = fopen("/proc/self/statm", "r");
    unsigned long long pages, resident;
    if (!in) return -1;
    int ok = fscanf(in, "%llu %llu", &pages, &resident) == 2;
    fclose(in);
    if (!ok) return -1;
    *bytes = resident * (uint64_t)sysconf(_SC_PAGESIZE);
    return 0;
}

uint64_t rt_host_l2_cache(void) {
    long cache = sysconf(_SC_LEVEL2_CACHE_SIZE);
    return cache > 0 ? (uint64_t)cache : 0;
}

int rt_host_write_meminfo(FILE *out) { return copy_file(out, "/proc/meminfo"); }

int rt_host_write_process_args(FILE *out, int pid) {
    char path[64]; snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    return copy_file(out, path);
}

void rt_host_name_thread(const char *name) { pthread_setname_np(pthread_self(), name); }

// Normal scheduling: raising priority needs privileges game2pi does not have.
void rt_host_main_thread_interactive(void) {}
int rt_host_thread_attr_interactive(pthread_attr_t *attr) { (void)attr; return 0; }

int rt_host_cond_wait_until(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *deadline) {
    return pthread_cond_clockwait(cond, mutex, CLOCK_MONOTONIC, deadline);
}

// Linux file systems compare names with case.
int rt_host_case_insensitive(const char *path) { (void)path; return 0; }

// ELF64 little-endian AArch64 only: do not intercept the original ELF32 modules.
int rt_host_is_native_image(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char header[20] = {0};
    size_t n = fread(header, 1, sizeof(header), f);
    fclose(f);
    return n == sizeof(header) && !memcmp(header, "\177ELF", 4) && header[4] == 2 && header[5] == 1 &&
           header[18] == 183 && header[19] == 0;
}

// The host is Linux: its statfs already holds the Linux values.
uint32_t rt_host_statfs_type(const struct statfs *s) { return (uint32_t)s->f_type; }
uint32_t rt_host_statfs_flags(const struct statfs *s) { return (uint32_t)s->f_flags; }
uint32_t rt_host_statfs_fsid(const struct statfs *s, int word) { return (uint32_t)s->f_fsid.__val[word]; }
#endif

// Host OS services (host.h) for macOS and iOS.
#ifdef __APPLE__
#include "host.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach/mach_vm.h>
#include <sys/sysctl.h>

uint64_t rt_host_monotonic_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}

int rt_host_executable(char *path, uint32_t *size) { return _NSGetExecutablePath(path, size); }

static uint64_t sysctl_u64(const char *name) {
    uint64_t value = 0; size_t size = sizeof(value);
    if (sysctlbyname(name, &value, &size, NULL, 0)) return 0;
    if (size == 4) { uint32_t v32; memcpy(&v32, &value, 4); return v32; }
    return value;
}

uint64_t rt_host_memory(void) { return sysctl_u64("hw.memsize"); }

int rt_host_region(const void *address, uintptr_t *end, int *protection) {
    mach_vm_address_t region = (mach_vm_address_t)(uintptr_t)address;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    kern_return_t result = mach_vm_region(mach_task_self(), &region, &size, VM_REGION_BASIC_INFO_64,
                                          (vm_region_info_t)&info, &count, &object);
    if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
    if (result != KERN_SUCCESS || region > (uintptr_t)address) return -1;
    *end = region + size;
    *protection = info.protection;
    return 0;
}

int rt_host_resident(uint64_t *bytes) {
    mach_task_basic_info_data_t info; mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) return -1;
    *bytes = info.resident_size;
    return 0;
}

uint64_t rt_host_l2_cache(void) {
    uint64_t l2 = sysctl_u64("hw.perflevel0.l2cachesize");
    return l2 ? l2 : sysctl_u64("hw.l2cachesize");
}

int rt_host_write_meminfo(FILE *out) {
    uint64_t total = sysctl_u64("hw.memsize");
    vm_size_t page = 0; host_page_size(mach_host_self(), &page);
    vm_statistics64_data_t vm; mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count) != KERN_SUCCESS) return -1;
    struct xsw_usage swap = {0}; size_t swap_size = sizeof(swap);
    sysctlbyname("vm.swapusage", &swap, &swap_size, NULL, 0);
    uint64_t kb = 1024, free_kb = (uint64_t)vm.free_count * page / kb;
    uint64_t inactive_kb = (uint64_t)vm.inactive_count * page / kb;
    uint64_t active_kb = (uint64_t)vm.active_count * page / kb;
    uint64_t purgeable_kb = (uint64_t)vm.purgeable_count * page / kb;
    uint64_t cached_kb = (uint64_t)vm.external_page_count * page / kb;
    fprintf(out, "MemTotal:       %8llu kB\n", (unsigned long long)(total / kb));
    fprintf(out, "MemFree:        %8llu kB\n", (unsigned long long)free_kb);
    fprintf(out, "MemAvailable:   %8llu kB\n", (unsigned long long)(free_kb + inactive_kb + purgeable_kb));
    fprintf(out, "Buffers:        %8llu kB\n", 0ULL);
    fprintf(out, "Cached:         %8llu kB\n", (unsigned long long)cached_kb);
    fprintf(out, "SwapCached:     %8llu kB\n", 0ULL);
    fprintf(out, "Active:         %8llu kB\n", (unsigned long long)active_kb);
    fprintf(out, "Inactive:       %8llu kB\n", (unsigned long long)inactive_kb);
    fprintf(out, "SwapTotal:      %8llu kB\n", (unsigned long long)(swap.xsu_total / kb));
    fprintf(out, "SwapFree:       %8llu kB\n", (unsigned long long)(swap.xsu_avail / kb));
    return 0;
}

// Arguments réels via KERN_PROCARGS2.
int rt_host_write_process_args(FILE *out, int pid) {
    int mib[3] = {CTL_KERN, KERN_PROCARGS2, pid};
    size_t size = 0;
    if (sysctl(mib, 3, NULL, &size, NULL, 0) || size < sizeof(int)) return -1;
    char *buffer = malloc(size);
    if (!buffer) return -1;
    if (sysctl(mib, 3, buffer, &size, NULL, 0)) { free(buffer); return -1; }
    int argc; memcpy(&argc, buffer, sizeof(argc));
    char *at = buffer + sizeof(int), *end = buffer + size;
    while (at < end && *at) ++at;          // chemin de l'exécutable
    while (at < end && !*at) ++at;         // remplissage
    for (int i = 0; i < argc && at < end; ++i) {
        size_t n = strnlen(at, (size_t)(end - at));
        fwrite(at, 1, n, out); fputc(0, out);
        at += n + 1;
    }
    free(buffer);
    return 0;
}

void rt_host_name_thread(const char *name) { pthread_setname_np(name); }

void rt_host_main_thread_interactive(void) { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); }

// Threads du jeu (mixage audio, travaux) : même qualité de service que le thread principal.
int rt_host_thread_attr_interactive(pthread_attr_t *attr) {
    return pthread_attr_set_qos_class_np(attr, QOS_CLASS_USER_INTERACTIVE, 0);
}

int rt_host_cond_wait_until(pthread_cond_t *cond, pthread_mutex_t *mutex, const struct timespec *deadline) {
    struct timespec now, left;
    clock_gettime(CLOCK_MONOTONIC, &now);
    left.tv_sec = deadline->tv_sec - now.tv_sec; left.tv_nsec = deadline->tv_nsec - now.tv_nsec;
    if (left.tv_nsec < 0) { --left.tv_sec; left.tv_nsec += 1000000000; }
    if (left.tv_sec < 0 || (left.tv_sec == 0 && left.tv_nsec == 0)) return ETIMEDOUT;
    return pthread_cond_timedwait_relative_np(cond, mutex, &left);
}

int rt_host_case_insensitive(const char *path) { return pathconf(path, _PC_CASE_SENSITIVE) == 0; }

int rt_host_is_native_image(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint32_t magic = 0;
    size_t n = fread(&magic, 1, 4, f);
    fclose(f);
    return n == 4 && (magic == 0xfeedfacfu || magic == 0xbebafecau || magic == 0xcafebabeu);
}

// Magic Linux du système de fichiers hôte (statfs.f_type). 0 si inconnu.
uint32_t rt_host_statfs_type(const struct statfs *s) {
    static const struct { const char *name; uint32_t magic; } table[] = {
        {"hfs", 0x482b},            // HFSPLUS_SUPER_MAGIC
        {"apfs", 0x4253584e},       // pilote Linux apfs : magic du conteneur « NXSB »
        {"msdos", 0x4d44}, {"exfat", 0x2011bab0}, {"ntfs", 0x5346544e},
        {"nfs", 0x6969}, {"smbfs", 0xff534d42}, {"devfs", 0x1373}, {"autofs", 0x0187},
        {"webdav", 0}, {"tmpfs", 0x01021994},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(*table); ++i)
        if (!strcmp(s->f_fstypename, table[i].name)) return table[i].magic;
    return 0;
}

uint32_t rt_host_statfs_flags(const struct statfs *s) {
    uint32_t flags = s->f_flags, result = 0;
    if (flags & MNT_RDONLY) result |= 1;
    if (flags & MNT_NOSUID) result |= 2;
    if (flags & MNT_NODEV) result |= 4;
    if (flags & MNT_NOEXEC) result |= 8;
    if (flags & MNT_SYNCHRONOUS) result |= 16;
    if (flags & MNT_NOATIME) result |= 1024;
    return result;
}

uint32_t rt_host_statfs_fsid(const struct statfs *s, int word) { return (uint32_t)s->f_fsid.val[word]; }
#endif

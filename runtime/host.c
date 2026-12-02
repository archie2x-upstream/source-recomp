#include "host.h"
#include <errno.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach/mach_vm.h>
#include <sys/sysctl.h>
#else
#include <sys/syscall.h>
#include <sys/sysinfo.h>
#endif

uint64_t rt_host_monotonic_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}
#ifndef __APPLE__
uint64_t rt_host_ticks(void) { return rt_host_monotonic_ns(); }
int rt_host_is_main_thread(void) { return (pid_t)syscall(SYS_gettid) == getpid(); }
#endif
int rt_host_executable(char *path, uint32_t *size) {
#ifdef __APPLE__
    return _NSGetExecutablePath(path, size);
#else
    if (!*size) { errno = ENAMETOOLONG; return -1; }
    ssize_t n = readlink("/proc/self/exe", path, *size);
    if (n < 0) return -1;
    if ((uint64_t)n >= *size) { errno = ENAMETOOLONG; return -1; }
    path[n] = 0;
    return 0;
#endif
}
uint64_t rt_host_memory(void) {
#ifdef __APPLE__
    uint64_t memory = 0; size_t size = sizeof(memory);
    return sysctlbyname("hw.memsize", &memory, &size, NULL, 0) ? 0 : memory;
#else
    struct sysinfo info;
    return sysinfo(&info) ? 0 : (uint64_t)info.totalram * info.mem_unit;
#endif
}
int rt_host_region(const void *address, uintptr_t *end, int *protection) {
#ifdef __APPLE__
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
#else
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
#endif
}

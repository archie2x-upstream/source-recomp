// Fichiers /proc Linux lus par le jeu, générés à chaque ouverture depuis
// l'état réel de l'hôte (mémoire, swap, processus) et le profil CPU invité
// de cpu.c (CPUID, horloge virtuelle de 1 GHz). Ils sont écrits dans un
// dossier temporaire privé et ouverts par le chemin qu'on renvoie à fopen/open.
// Les autres chemins /proc renvoient ENOENT et sont signalés une fois.
#include "rt.h"
#include <errno.h>
#include "host.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char directory[1024];
static char *cmdline; static size_t cmdline_size;

void rt_procfs_set_cmdline(const char *bytes, size_t size) {
    pthread_mutex_lock(&lock);
    free(cmdline);
    cmdline = malloc(size ? size : 1);
    if (cmdline) { memcpy(cmdline, bytes, size); cmdline_size = size; } else cmdline_size = 0;
    pthread_mutex_unlock(&lock);
}

static int write_meminfo(FILE *out) { return rt_host_write_meminfo(out); }

// Cohérent avec rt_cpuid (cpu.c) : un processeur logique, famille 6,
// modèle 15, révision 2, fpu tsc cx8 cmov mmx fxsr sse sse2, TSC à 1 GHz.
static int write_cpuinfo(FILE *out) {
    uint64_t l2 = rt_host_l2_cache();
    unsigned cpus = rt_guest_cpu_count();
    for (unsigned i = 0; i < cpus; ++i)
        fprintf(out,
                "processor\t: %u\n"
                "vendor_id\t: GenuineIntel\n"
                "cpu family\t: 6\n"
                "model\t\t: 15\n"
                "model name\t: Portal 2 AOT virtual CPU (" RT_HOST_CPU_NAME ")\n"
                "stepping\t: 2\n"
                "cpu MHz\t\t: 1000.000\n"
                "cache size\t: %llu KB\n"
                "physical id\t: 0\n"
                "siblings\t: %u\n"
                "core id\t\t: %u\n"
                "cpu cores\t: %u\n"
                "fpu\t\t: yes\n"
                "fpu_exception\t: yes\n"
                "cpuid level\t: 1\n"
                "wp\t\t: yes\n"
                "flags\t\t: fpu tsc cx8 cmov mmx fxsr sse sse2%s\n"
                "bogomips\t: 2000.00\n"
                "clflush size\t: 64\n"
                "cache_alignment\t: 64\n"
                "address sizes\t: 32 bits physical, 32 bits virtual\n"
                "power management:\n\n",
                i, (unsigned long long)(l2 / 1024), cpus, i, cpus, cpus > 1 ? " ht" : "");
    return 0;
}

static int write_statm(FILE *out) {
    uint64_t bytes;
    if (rt_host_resident(&bytes)) return -1;
    // Pages Linux de 4 Kio ; la taille virtuelle reflète l'espace invité de 4 Gio.
    unsigned long long resident = bytes / 4096;
    unsigned long long size = (UINT64_C(1) << 32) / 4096;
    fprintf(out, "%llu %llu 0 0 0 %llu 0\n", size, resident, resident);
    return 0;
}

static int write_cmdline(FILE *out) {
    pthread_mutex_lock(&lock);
    size_t written = cmdline ? fwrite(cmdline, 1, cmdline_size, out) : 0;
    int ok = cmdline && written == cmdline_size;
    pthread_mutex_unlock(&lock);
    return ok ? 0 : -1;
}

static int write_overcommit(FILE *out) { return fputs("0\n", out) < 0 ? -1 : 0; }

// /proc/<pid>/cmdline d'un autre processus : ses arguments réels.
static int other_pid;
static int write_other_cmdline(FILE *out) { return rt_host_write_process_args(out, other_pid); }

typedef struct { const char *path, *file; int (*writer)(FILE *); } ProcFile;
static const ProcFile files[] = {
    {"/proc/meminfo", "meminfo", write_meminfo},
    {"/proc/cpuinfo", "cpuinfo", write_cpuinfo},
    {"/proc/self/statm", "self_statm", write_statm},
    {"/proc/self/cmdline", "self_cmdline", write_cmdline},
    {"/proc/sys/vm/overcommit_memory", "overcommit_memory", write_overcommit},
};

int rt_is_proc_path(const char *path) {
    return path && !strncmp(path, "/proc", 5) && (!path[5] || path[5] == '/');
}

// Chemin hôte d'un fichier /proc généré, ou NULL (errno) s'il n'est pas émulé.
const char *rt_proc_path(const char *path) {
    char self[64];
    snprintf(self, sizeof(self), "/proc/%d/", (int)getpid());
    char normalized[1024];
    if (!strncmp(path, self, strlen(self)))   // /proc/<notre pid>/x == /proc/self/x
        snprintf(normalized, sizeof(normalized), "/proc/self/%s", path + strlen(self));
    else snprintf(normalized, sizeof(normalized), "%s", path);
    int pid; char tail[32];
    ProcFile other = {0};
    const ProcFile *table = files; size_t table_size = sizeof(files) / sizeof(*files);
    if (sscanf(normalized, "/proc/%d/%31s", &pid, tail) == 2 && !strcmp(tail, "cmdline") && pid > 0) {
        pthread_mutex_lock(&lock); other_pid = pid; pthread_mutex_unlock(&lock);
        other = (ProcFile){normalized, "other_cmdline", write_other_cmdline};
        table = &other; table_size = 1;
    }
    for (size_t i = 0; i < table_size; ++i) {
        const ProcFile *entry = &table[i];
        if (strcmp(normalized, entry->path)) continue;
        pthread_mutex_lock(&lock);
        if (!directory[0]) {
            const char *tmp = getenv("TMPDIR");
            snprintf(directory, sizeof(directory), "%s/portal2-procfs-XXXXXX", tmp && *tmp ? tmp : "/tmp");
            if (!mkdtemp(directory)) { directory[0] = 0; pthread_mutex_unlock(&lock); return NULL; }
        }
        pthread_mutex_unlock(&lock);
        static _Thread_local char result[1100];
        snprintf(result, sizeof(result), "%s/%s", directory, entry->file);
        char temporary[1120];
        snprintf(temporary, sizeof(temporary), "%s.%p", result, (void *)&result);
        FILE *out = fopen(temporary, "wb");
        if (!out) return NULL;
        int failed = entry->writer(out);
        if (fclose(out) || failed || rename(temporary, result)) { unlink(temporary); errno = EIO; return NULL; }
        return result;
    }
    static pthread_mutex_t report_lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&report_lock);
    fprintf(stderr, "[procfs] %s is not emulated (ENOENT)\n", path);
    pthread_mutex_unlock(&report_lock);
    errno = ENOENT;
    return NULL;
}

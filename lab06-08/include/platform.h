#ifndef LAB068_PLATFORM_H
#define LAB068_PLATFORM_H

#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#endif

struct process
{
#ifdef _WIN32
    HANDLE handle;
    DWORD pid;
#else
    pid_t pid;
#endif
};

int platform_init(void);
int platform_close(void);
uint64_t clock_ms(void);
unsigned long own_pid(void);
int watch_parent(const char *parent);
int start_worker(struct process *process, const char *endpoint, const char *identity);
int poll_worker(struct process *process);
int stop_worker(struct process *process);

#endif

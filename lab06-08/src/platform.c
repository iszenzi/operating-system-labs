#include "platform.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32

static HANDLE job;

static int windows_error(const char *operation)
{
    fprintf(stderr, "%s: Win32 %lu\n", operation, (unsigned long)GetLastError());
    return -1;
}

int platform_init(void)
{
    job = CreateJobObjectW(NULL, NULL);
    if (job == NULL)
    {
        return windows_error("CreateJobObjectW");
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
    {
        windows_error("SetInformationJobObject");
        platform_close();
        return -1;
    }
    return 0;
}

int platform_close(void)
{
    if (!CloseHandle(job))
    {
        return windows_error("CloseHandle");
    }
    return 0;
}

uint64_t clock_ms(void)
{
    return GetTickCount64();
}

unsigned long own_pid(void)
{
    return (unsigned long)GetCurrentProcessId();
}

int watch_parent(const char *parent)
{
    (void)parent;
    return 0;
}

int start_worker(struct process *process, const char *endpoint, const char *identity)
{
    STARTUPINFOA startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child;
    char arguments[160];
    int length = snprintf(arguments, sizeof(arguments), "worker.exe %s %s %lu",
                          endpoint, identity, own_pid());
    if (length < 0 || (size_t)length >= sizeof(arguments))
    {
        return -1;
    }
    if (!CreateProcessA(".\\build\\worker.exe", arguments, NULL, NULL, FALSE,
                        CREATE_SUSPENDED, NULL, NULL, &startup, &child))
    {
        return windows_error("CreateProcessA");
    }

    process->handle = child.hProcess;
    process->pid = child.dwProcessId;
    int result = 0;
    if (!AssignProcessToJobObject(job, child.hProcess))
    {
        result = windows_error("AssignProcessToJobObject");
    }
    else if (ResumeThread(child.hThread) == (DWORD)-1)
    {
        result = windows_error("ResumeThread");
    }
    if (!CloseHandle(child.hThread))
    {
        result = windows_error("CloseHandle");
    }
    if (result == -1)
    {
        stop_worker(process);
    }
    return result;
}

static int release_worker(struct process *process)
{
    if (!CloseHandle(process->handle))
    {
        return windows_error("CloseHandle");
    }
    process->handle = NULL;
    process->pid = 0;
    return 0;
}

int poll_worker(struct process *process)
{
    if (process->handle == NULL)
    {
        return 0;
    }
    DWORD state = WaitForSingleObject(process->handle, 0);
    if (state == WAIT_TIMEOUT)
    {
        return 1;
    }
    if (state != WAIT_OBJECT_0)
    {
        return windows_error("WaitForSingleObject");
    }
    return release_worker(process);
}

int stop_worker(struct process *process)
{
    if (poll_worker(process) <= 0)
    {
        return process->handle == NULL ? 0 : -1;
    }
    if (!TerminateProcess(process->handle, EXIT_FAILURE) && poll_worker(process) != 0)
    {
        return windows_error("TerminateProcess");
    }
    if (process->handle == NULL)
    {
        return 0;
    }
    if (WaitForSingleObject(process->handle, 2000) != WAIT_OBJECT_0)
    {
        fprintf(stderr, "Не удалось дождаться завершения узла\n");
        return -1;
    }
    return release_worker(process);
}

#else

#include <signal.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

int platform_init(void)
{
    return 0;
}

int platform_close(void)
{
    return 0;
}

uint64_t clock_ms(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) == -1)
    {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)time.tv_sec * 1000 + (uint64_t)time.tv_nsec / 1000000;
}

unsigned long own_pid(void)
{
    return (unsigned long)getpid();
}

int watch_parent(const char *parent)
{
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) == -1)
    {
        perror("prctl");
        return -1;
    }
    return (unsigned long)getppid() == strtoul(parent, NULL, 10) ? 0 : -1;
}

int start_worker(struct process *process, const char *endpoint, const char *identity)
{
    char parent[32];
    int length = snprintf(parent, sizeof(parent), "%lu", own_pid());
    if (length < 0 || (size_t)length >= sizeof(parent))
    {
        return -1;
    }
    char *args[] = {"./build/worker", (char *)endpoint, (char *)identity, parent, NULL};
    int error = posix_spawn(&process->pid, args[0], NULL, NULL, args, environ);
    if (error != 0)
    {
        fprintf(stderr, "posix_spawn: %s\n", strerror(error));
        process->pid = 0;
        return -1;
    }
    return 0;
}

int poll_worker(struct process *process)
{
    if (process->pid == 0)
    {
        return 0;
    }
    pid_t result;
    do
    {
        result = waitpid(process->pid, NULL, WNOHANG);
    } while (result == -1 && errno == EINTR);
    if (result == -1)
    {
        perror("waitpid");
        return -1;
    }
    if (result == 0)
    {
        return 1;
    }
    process->pid = 0;
    return 0;
}

int stop_worker(struct process *process)
{
    int running = poll_worker(process);
    if (running <= 0)
    {
        return running;
    }
    if (kill(process->pid, SIGKILL) == -1 && errno != ESRCH)
    {
        perror("kill");
        return -1;
    }
    pid_t result;
    do
    {
        result = waitpid(process->pid, NULL, 0);
    } while (result == -1 && errno == EINTR);
    if (result == -1)
    {
        perror("waitpid");
        return -1;
    }
    process->pid = 0;
    return 0;
}

#endif

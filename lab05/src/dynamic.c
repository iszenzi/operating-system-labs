#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
typedef HMODULE Library;
typedef FARPROC Symbol;
static const char *paths[] = {".\\build\\labmath1.dll", ".\\build\\labmath2.dll"};
#else
#include <dlfcn.h>
typedef void *Library;
typedef void *Symbol;
static const char *paths[] = {"./build/liblabmath1.so", "./build/liblabmath2.so"};
#endif

static Library active;
static int current;

static int close_library(Library library)
{
#ifdef _WIN32
    if (!FreeLibrary(library))
    {
        fprintf(stderr, "FreeLibrary: %lu\n", (unsigned long)GetLastError());
        return -1;
    }
#else
    if (dlclose(library) != 0)
    {
        fprintf(stderr, "dlclose: %s\n", dlerror());
        return -1;
    }
#endif
    return 0;
}

static Library open_library(const char *path)
{
#ifdef _WIN32
    Library library = LoadLibraryA(path);
    if (library == NULL)
    {
        fprintf(stderr, "LoadLibraryA (%s): %lu\n", path, (unsigned long)GetLastError());
    }
#else
    Library library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (library == NULL)
    {
        fprintf(stderr, "dlopen (%s): %s\n", path, dlerror());
    }
#endif
    return library;
}

static Symbol find_symbol(Library library, const char *name)
{
#ifdef _WIN32
    Symbol symbol = GetProcAddress(library, name);
    if (symbol == NULL)
    {
        fprintf(stderr, "GetProcAddress (%s): %lu\n", name, (unsigned long)GetLastError());
    }
#else
    dlerror();
    Symbol symbol = dlsym(library, name);
    const char *error = dlerror();
    if (error != NULL)
    {
        fprintf(stderr, "dlsym (%s): %s\n", name, error);
        return NULL;
    }
#endif
    return symbol;
}

static int select_library(int index, IntegralFunction *integral, TranslationFunction *translate)
{
    Library next = open_library(paths[index]);
    if (next == NULL)
    {
        return -1;
    }
    Symbol new_integral = find_symbol(next, "SinIntegral");
    Symbol new_translation = find_symbol(next, "translation");
    if (new_integral == NULL || new_translation == NULL)
    {
        close_library(next);
        return -1;
    }
    if (active != NULL && close_library(active) == -1)
    {
        close_library(next);
        return -1;
    }

    _Static_assert(sizeof(new_integral) == sizeof(*integral), "Несовместимый размер указателя");
    _Static_assert(sizeof(new_translation) == sizeof(*translate), "Несовместимый размер указателя");
    memcpy(integral, &new_integral, sizeof(*integral));
    memcpy(translate, &new_translation, sizeof(*translate));
    active = next;
    current = index;
    return 0;
}

static int switch_library(IntegralFunction *integral, TranslationFunction *translate)
{
    if (select_library(1 - current, integral, translate) == -1)
    {
        return -1;
    }
    fprintf(stderr, "Реализация %d\n", current + 1);
    return 0;
}

int main(void)
{
    IntegralFunction integral;
    TranslationFunction translate;
    if (select_library(0, &integral, &translate) == -1)
    {
        return EXIT_FAILURE;
    }
    int result = run_console(integral, translate, switch_library);
    if (close_library(active) == -1)
    {
        return EXIT_FAILURE;
    }
    return result;
}

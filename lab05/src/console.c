#include "console.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_integral(char *text, float values[3])
{
    for (int i = 0; i < 3; ++i)
    {
        if (!isspace((unsigned char)*text))
        {
            return -1;
        }
        char *end;
        errno = 0;
        values[i] = strtof(text, &end);
        if (end == text || errno == ERANGE || !isfinite(values[i]))
        {
            return -1;
        }
        text = end;
    }
    text += strspn(text, " \t\r\n\v\f");
    return *text == '\0' ? 0 : -1;
}

static int print_integral(char *text, IntegralFunction integral)
{
    float values[3];
    if (parse_integral(text, values) == -1)
    {
        fprintf(stderr, "Ошибка: ожидаются A B e\n");
        return 0;
    }
    float result = integral(values[0], values[1], values[2]);
    if (!isfinite(result))
    {
        fprintf(stderr, "Ошибка: недопустимые аргументы или результат вне диапазона\n");
        return 0;
    }
    return printf("%.9g\n", (double)result);
}

static int print_translation(char *text, TranslationFunction translate)
{
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);
    if (!isspace((unsigned char)*text) || end == text || errno == ERANGE ||
        end[strspn(end, " \t\r\n\v\f")] != '\0')
    {
        fprintf(stderr, "Ошибка: ожидается одно десятичное целое типа long\n");
        return 0;
    }

    char *result = translate(number);
    if (result == NULL)
    {
        perror("Выделение памяти для результата");
        return -1;
    }
    int status = puts(result);
    free(result);
    return status;
}

int run_console(IntegralFunction integral, TranslationFunction translate, SwitchFunction change)
{
    char line[256];
    fprintf(stderr, "Команды: 1 A B e, 2 x%s. Выход: EOF.\n",
            change == NULL ? "" : ", 0");

    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        if (strchr(line, '\n') == NULL && !feof(stdin))
        {
            int ch;
            do
            {
                ch = fgetc(stdin);
            } while (ch != '\n' && ch != EOF);
            fprintf(stderr, "Ошибка: слишком длинная строка\n");
            continue;
        }
        char *text = line + strspn(line, " \t\r\n\v\f");
        if (*text == '\0')
        {
            continue;
        }
        char command = *text++;
        if (command == '0' && text[strspn(text, " \t\r\n\v\f")] == '\0')
        {
            if (change == NULL)
            {
                fprintf(stderr, "Ошибка: переключение доступно только в dynamic\n");
            }
            else
            {
                change(&integral, &translate);
            }
            continue;
        }

        int result;
        if (command == '1')
        {
            result = print_integral(text, integral);
        }
        else if (command == '2')
        {
            result = print_translation(text, translate);
        }
        else
        {
            fprintf(stderr, "Ошибка: неизвестная команда\n");
            continue;
        }
        if (result < 0 || fflush(stdout) == EOF)
        {
            if (ferror(stdout))
            {
                perror("Вывод результата");
            }
            return EXIT_FAILURE;
        }
    }
    if (ferror(stdin))
    {
        perror("Чтение команды");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

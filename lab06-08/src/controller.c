#include "controller.h"
#include "messages.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zmq.h>

static int send_line(void *console, const char *line)
{
    int sent;
    do
    {
        sent = zmq_send(console, line, strlen(line) + 1, 0);
    } while (sent == -1 && zmq_errno() == EINTR);
    if (sent == -1)
    {
        log_zmq("Передача команды");
        return -1;
    }
    return 0;
}

static int run_console(void *console)
{
    char started;
    if (zmq_recv(console, &started, sizeof(started), 0) != 1 || started != '1')
    {
        fprintf(stderr, "Не удалось запустить управляющий узел\n");
        return -1;
    }

    char line[256];
    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        if (strchr(line, '\n') == NULL && !feof(stdin))
        {
            int ch;
            do
            {
                ch = fgetc(stdin);
            } while (ch != '\n' && ch != EOF);
            if (send_line(console, "#overlong") == -1)
            {
                return -1;
            }
            continue;
        }
        char *command = line + strspn(line, " \t\r\n\v\f");
        size_t length = strlen(command);
        while (length > 0 && strchr(" \t\r\n\v\f", command[length - 1]) != NULL)
        {
            command[--length] = '\0';
        }
        if (length == 0)
        {
            continue;
        }
        if (send_line(console, command) == -1)
        {
            return -1;
        }
        if (strcmp(command, "exit") == 0)
        {
            return 0;
        }
    }
    int result = send_line(console, "exit");
    if (ferror(stdin))
    {
        perror("Чтение команды");
        return -1;
    }
    return result;
}

int main(void)
{
    void *context = zmq_ctx_new();
    if (context == NULL)
    {
        log_zmq("zmq_ctx_new");
        return EXIT_FAILURE;
    }
    void *console = open_socket(context, ZMQ_PAIR, 200);
    int result = EXIT_FAILURE;
    if (console != NULL)
    {
        int timeout = 10000;
        if (zmq_bind(console, CONSOLE_CHANNEL) == -1 ||
            zmq_setsockopt(console, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1 ||
            zmq_setsockopt(console, ZMQ_RCVTIMEO, &timeout, sizeof(timeout)) == -1)
        {
            log_zmq("Настройка очереди команд");
        }
        else
        {
            struct server_args args = {.context = context, .result = -1};
            pthread_t server;
            int error = pthread_create(&server, NULL, run_server, &args);
            if (error != 0)
            {
                fprintf(stderr, "pthread_create: %s\n", strerror(error));
            }
            else
            {
                int input_result = run_console(console);
                if (input_result == -1 && zmq_ctx_shutdown(context) == -1)
                {
                    log_zmq("zmq_ctx_shutdown");
                }
                error = pthread_join(server, NULL);
                if (error != 0)
                {
                    fprintf(stderr, "pthread_join: %s\n", strerror(error));
                    return EXIT_FAILURE;
                }
                if (input_result == 0 && args.result == 0)
                {
                    result = EXIT_SUCCESS;
                }
            }
        }
    }
    if (close_socket(console) == -1)
    {
        result = EXIT_FAILURE;
    }
    if (zmq_ctx_term(context) == -1)
    {
        log_zmq("zmq_ctx_term");
        result = EXIT_FAILURE;
    }
    return result;
}

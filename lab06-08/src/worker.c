#include "messages.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zmq.h>

static int run_worker(void *socket)
{
    if (send_message(socket, NULL, (struct message){.kind = READY, .value = own_pid()}) == -1)
    {
        log_zmq("Отправка READY");
        return -1;
    }

    int running = 0;
    uint64_t started = 0;
    uint64_t total = 0;
    for (;;)
    {
        struct message request;
        int read = receive_message(socket, NULL, &request);
        if (read == -1)
        {
            log_zmq("Приём запроса");
            return -1;
        }
        if (read == 0)
        {
            continue;
        }
        struct message reply = {.serial = request.serial, .kind = ACK};
        switch (request.kind)
        {
        case START:
            if (!running)
            {
                started = clock_ms();
                running = 1;
            }
            break;
        case STOP:
            if (running)
            {
                total += clock_ms() - started;
                running = 0;
            }
            break;
        case TIME:
            reply.kind = VALUE;
            reply.value = total;
            if (running)
            {
                reply.value += clock_ms() - started;
            }
            break;
        case PING:
            reply.kind = PONG;
            break;
        case QUIT:
            return 0;
        default:
            continue;
        }
        if (send_message(socket, NULL, reply) == -1)
        {
            log_zmq("Отправка ответа");
            return -1;
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 4 || watch_parent(argv[3]) == -1)
    {
        return EXIT_FAILURE;
    }
    void *context = zmq_ctx_new();
    if (context == NULL)
    {
        log_zmq("zmq_ctx_new");
        return EXIT_FAILURE;
    }
    void *socket = open_socket(context, ZMQ_DEALER, 200);
    int result = EXIT_FAILURE;
    if (socket != NULL)
    {
        if (zmq_setsockopt(socket, ZMQ_ROUTING_ID, argv[2], strlen(argv[2])) == -1 ||
            zmq_connect(socket, argv[1]) == -1)
        {
            log_zmq("Подключение DEALER");
        }
        else if (run_worker(socket) == 0)
        {
            result = EXIT_SUCCESS;
        }
    }
    if (close_socket(socket) == -1)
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

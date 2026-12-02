#include "controller.h"
#include "messages.h"
#include "platform.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zmq.h>

struct node
{
    int id;
    struct process process;
    char route[ROUTE_SIZE];
    uint64_t ping;
    int ready;
    int available;
    struct node *next;
};

struct pending
{
    struct node *node;
    uint64_t serial;
    uint64_t deadline;
    uint32_t reply;
    struct pending *next;
};

struct server
{
    void *router;
    char endpoint[80];
    struct node *nodes;
    struct pending *pending;
    uint64_t serial;
    int failed;
};

static struct node **find_node(struct server *server, int id)
{
    struct node **link = &server->nodes;
    while (*link != NULL && (*link)->id < id)
    {
        link = &(*link)->next;
    }
    return link;
}

static void exec_error(int id, const char *reason)
{
    printf("Error:%d: %s\n", id, reason);
    fflush(stdout);
}

static int handle_reply(struct server *server)
{
    struct message message;
    char route[ROUTE_SIZE];
    int read = receive_message(server->router, route, &message);
    if (read <= 0)
    {
        return read;
    }

    struct node *node = server->nodes;
    while (node != NULL && strcmp(node->route, route) != 0)
    {
        node = node->next;
    }
    if (node == NULL || node->process.pid == 0)
    {
        return 0;
    }
    if (message.kind == READY && message.value == (uint64_t)node->process.pid)
    {
        node->ready = 1;
    }
    else if (message.kind == PONG && node->ping != 0 && node->ping == message.serial)
    {
        node->ping = 0;
        node->available = 1;
    }
    else
    {
        struct pending **link = &server->pending;
        while (*link != NULL)
        {
            struct pending *request = *link;
            if (request->node == node && request->serial == message.serial &&
                request->reply == message.kind)
            {
                if (message.kind == VALUE)
                {
                    printf("Ok:%d: %" PRIu64 "\n", node->id, message.value);
                }
                else
                {
                    printf("Ok:%d\n", node->id);
                }
                fflush(stdout);
                *link = request->next;
                free(request);
                break;
            }
            link = &request->next;
        }
    }
    return 0;
}

static int poll_items(zmq_pollitem_t *items, int count, long timeout)
{
    int result;
    do
    {
        result = zmq_poll(items, count, timeout);
    } while (result == -1 && zmq_errno() == EINTR);
    return result;
}

static void collect_workers(struct server *server)
{
    for (struct node *node = server->nodes; node != NULL; node = node->next)
    {
        int running = poll_worker(&node->process);
        if (running <= 0)
        {
            node->ping = 0;
            node->available = 0;
            node->ready = 0;
        }
        if (running == -1)
        {
            server->failed = 1;
        }
    }
    uint64_t now = clock_ms();
    struct pending **link = &server->pending;
    while (*link != NULL)
    {
        struct pending *request = *link;
        if (!request->node->ready || request->deadline <= now)
        {
            exec_error(request->node->id, "Node is unavailable");
            *link = request->next;
            free(request);
        }
        else
        {
            link = &request->next;
        }
    }
}

static void service_replies(struct server *server)
{
    zmq_pollitem_t item = {server->router, 0, ZMQ_POLLIN, 0};
    int result = poll_items(&item, 1, 20);
    if (result == -1 || (result > 0 && handle_reply(server) == -1))
    {
        log_zmq("Приём ответов");
        server->failed = 1;
    }
    collect_workers(server);
}

static void create_node(struct server *server, int id)
{
    struct node **link = find_node(server, id);
    if (*link != NULL && (*link)->id == id)
    {
        puts("Error: Already exists");
        return;
    }

    struct node *node = calloc(1, sizeof(*node));
    if (node == NULL)
    {
        puts("Error: Out of memory");
        return;
    }
    node->id = id;
    snprintf(node->route, sizeof(node->route), "node-%" PRIu64, ++server->serial);
    if (start_worker(&node->process, server->endpoint, node->route) == -1)
    {
        free(node);
        puts("Error: Could not start node");
        return;
    }
    node->next = *link;
    *link = node;
    uint64_t deadline = clock_ms() + REPLY_TIMEOUT;
    while (!server->failed && !node->ready && node->process.pid != 0 && clock_ms() < deadline)
    {
        service_replies(server);
    }
    if (!node->ready)
    {
        if (stop_worker(&node->process) == 0)
        {
            *link = node->next;
            free(node);
        }
        puts("Error: Node did not respond at startup");
        return;
    }
    printf("Ok: %lu\n", (unsigned long)node->process.pid);
}

static int has_pending(const struct server *server, const struct node *node)
{
    for (const struct pending *request = server->pending; request != NULL; request = request->next)
    {
        if (request->node == node)
        {
            return 1;
        }
    }
    return 0;
}

static void remove_node(struct server *server, int id)
{
    struct node **link = find_node(server, id);
    struct node *node = *link;
    if (node == NULL || node->id != id)
    {
        puts("Error: Not found");
        return;
    }
    while (!server->failed && node->ready && has_pending(server, node))
    {
        service_replies(server);
    }
    if (server->failed || !node->ready ||
        send_message(server->router, node->route, (struct message){.kind = QUIT}) == -1)
    {
        puts("Error: Node is unavailable");
        return;
    }
    uint64_t deadline = clock_ms() + REPLY_TIMEOUT;
    while (!server->failed && node->process.pid != 0 && clock_ms() < deadline)
    {
        service_replies(server);
    }
    if (node->process.pid != 0)
    {
        puts("Error: Node is unavailable");
        return;
    }
    *link = node->next;
    free(node);
    puts("Ok");
}

static void execute(struct server *server, int id, uint32_t kind)
{
    struct node *node = *find_node(server, id);
    if (node == NULL || node->id != id)
    {
        exec_error(id, "Not found");
        return;
    }
    if (!node->ready)
    {
        exec_error(id, "Node is unavailable");
        return;
    }

    struct pending *request = malloc(sizeof(*request));
    if (request == NULL)
    {
        exec_error(id, "Out of memory");
        return;
    }
    request->node = node;
    request->serial = ++server->serial;
    request->deadline = clock_ms() + REPLY_TIMEOUT;
    request->reply = kind == TIME ? VALUE : ACK;
    struct message message = {.kind = kind, .serial = request->serial};
    if (send_message(server->router, node->route, message) == -1)
    {
        free(request);
        exec_error(id, "Node is unavailable");
        return;
    }
    request->next = server->pending;
    server->pending = request;
}

static int waiting_for_ping(const struct server *server)
{
    for (const struct node *node = server->nodes; node != NULL; node = node->next)
    {
        if (node->ping != 0)
        {
            return 1;
        }
    }
    return 0;
}

static void ping_all(struct server *server)
{
    for (struct node *node = server->nodes; node != NULL; node = node->next)
    {
        node->available = 0;
        struct message message = {.kind = PING, .serial = ++server->serial};
        if (node->ready && send_message(server->router, node->route, message) != -1)
        {
            node->ping = message.serial;
        }
    }
    uint64_t deadline = clock_ms() + REPLY_TIMEOUT;
    while (!server->failed && waiting_for_ping(server) && clock_ms() < deadline)
    {
        service_replies(server);
    }
    printf("Ok: ");
    const char *separator = "";
    for (struct node *node = server->nodes; node != NULL; node = node->next)
    {
        node->ping = 0;
        if (!node->available)
        {
            printf("%s%d", separator, node->id);
            separator = ";";
        }
    }
    if (*separator == '\0')
    {
        printf("-1");
    }
    putchar('\n');
}

static int parse_int(const char *text, int *value)
{
    if (text == NULL)
    {
        return -1;
    }
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);
    if (errno == ERANGE || *text == '\0' || *end != '\0' || number < INT_MIN || number > INT_MAX)
    {
        return -1;
    }
    *value = (int)number;
    return 0;
}

static int dispatch_command(struct server *server, char *line)
{
    const char *separator = " \t\r\n\v\f";
    char *command = strtok(line, separator);
    char *id_text = strtok(NULL, separator);
    char *parameter = strtok(NULL, separator);
    char *extra = strtok(NULL, separator);
    int id;

    if (command == NULL)
    {
        return 0;
    }
    if (strcmp(command, "exit") == 0 && id_text == NULL)
    {
        return 1;
    }
    if (strcmp(command, "#overlong") == 0 && id_text == NULL)
    {
        puts("Error: Command is too long");
    }
    else if (strcmp(command, "pingall") == 0 && id_text == NULL)
    {
        ping_all(server);
    }
    else if (strcmp(command, "create") == 0 && parse_int(id_text, &id) == 0 && extra == NULL)
    {
        int parent;
        if (id == -1 || (parameter != NULL && parse_int(parameter, &parent) == -1))
        {
            puts("Error: Invalid node ID or parent");
        }
        else
        {
            create_node(server, id);
        }
    }
    else if (strcmp(command, "remove") == 0 && parse_int(id_text, &id) == 0 && parameter == NULL)
    {
        remove_node(server, id);
    }
    else if (strcmp(command, "exec") == 0 && parse_int(id_text, &id) == 0)
    {
        if (parameter == NULL || extra != NULL)
        {
            exec_error(id, "Expected start, stop or time");
        }
        else if (strcmp(parameter, "start") == 0)
        {
            execute(server, id, START);
        }
        else if (strcmp(parameter, "stop") == 0)
        {
            execute(server, id, STOP);
        }
        else if (strcmp(parameter, "time") == 0)
        {
            execute(server, id, TIME);
        }
        else
        {
            exec_error(id, "Expected start, stop or time");
        }
    }
    else
    {
        puts("Error: Invalid command");
    }
    fflush(stdout);
    return 0;
}

static void server_loop(struct server *server, void *console)
{
    int finished = 0;
    while (!finished && !server->failed)
    {
        zmq_pollitem_t items[] = {
            {server->router, 0, ZMQ_POLLIN, 0},
            {console, 0, ZMQ_POLLIN, 0}
        };
        if (poll_items(items, 2, 20) == -1 ||
            ((items[0].revents & ZMQ_POLLIN) && handle_reply(server) == -1))
        {
            log_zmq("Обработка очереди");
            server->failed = 1;
            break;
        }
        collect_workers(server);
        if (items[1].revents & ZMQ_POLLIN)
        {
            char line[256];
            int length = zmq_recv(console, line, sizeof(line), 0);
            if (length < 0 && zmq_errno() == EINTR)
            {
                continue;
            }
            if (length < 1 || (size_t)length > sizeof(line) || line[length - 1] != '\0')
            {
                log_zmq("Приём команды");
                server->failed = 1;
                break;
            }
            finished = dispatch_command(server, line);
        }
        if (fflush(stdout) == EOF || ferror(stdout))
        {
            perror("Вывод результата");
            server->failed = 1;
        }
    }
    while (server->pending != NULL && !server->failed)
    {
        service_replies(server);
    }
}

static int start_router(struct server *server, void *context)
{
    server->router = open_socket(context, ZMQ_ROUTER, 200);
    if (server->router == NULL)
    {
        return -1;
    }
    int mandatory = 1;
    size_t size = sizeof(server->endpoint);
    if (zmq_setsockopt(server->router, ZMQ_ROUTER_MANDATORY, &mandatory, sizeof(mandatory)) == -1 ||
        zmq_bind(server->router, "tcp://127.0.0.1:*") == -1 ||
        zmq_getsockopt(server->router, ZMQ_LAST_ENDPOINT, server->endpoint, &size) == -1)
    {
        log_zmq("Настройка ROUTER");
        return -1;
    }
    return 0;
}

static void finish_workers(struct server *server)
{
    while (server->pending != NULL)
    {
        struct pending *request = server->pending;
        server->pending = request->next;
        free(request);
    }
    for (struct node *node = server->nodes; node != NULL; node = node->next)
    {
        if (node->ready)
        {
            send_message(server->router, node->route, (struct message){.kind = QUIT});
        }
    }
    uint64_t deadline = clock_ms() + 200;
    while (clock_ms() < deadline && !server->failed)
    {
        int running = 0;
        for (struct node *node = server->nodes; node != NULL; node = node->next)
        {
            if (node->process.pid != 0)
            {
                running = 1;
            }
        }
        if (!running)
        {
            break;
        }
        service_replies(server);
    }
    while (server->nodes != NULL)
    {
        struct node *node = server->nodes;
        server->nodes = node->next;
        if (stop_worker(&node->process) == -1)
        {
            server->failed = 1;
        }
        free(node);
    }
}

void *run_server(void *argument)
{
    struct server_args *args = argument;
    struct server server = {0};
    void *console = open_socket(args->context, ZMQ_PAIR, 200);
    if (console == NULL)
    {
        return NULL;
    }
    if (zmq_connect(console, CONSOLE_CHANNEL) == -1)
    {
        log_zmq("Подключение очереди команд");
        close_socket(console);
        return NULL;
    }
    int platform_ready = platform_init() == 0;
    char started = '0';
    if (platform_ready && start_router(&server, args->context) == 0)
    {
        fprintf(stderr, "[Управляющий PID=%lu] create, exec, pingall, remove, exit\n", own_pid());
        started = '1';
    }
    if (zmq_send(console, &started, sizeof(started), 0) == -1)
    {
        log_zmq("Отправка статуса запуска");
    }
    else if (started == '1')
    {
        server_loop(&server, console);
        finish_workers(&server);
        args->result = server.failed ? -1 : 0;
    }
    if (platform_ready && platform_close() == -1)
    {
        args->result = -1;
    }
    if (close_socket(server.router) == -1)
    {
        args->result = -1;
    }
    if (close_socket(console) == -1)
    {
        args->result = -1;
    }
    return NULL;
}

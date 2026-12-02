#ifndef LAB068_MESSAGES_H
#define LAB068_MESSAGES_H

#include <stdint.h>

#define ROUTE_SIZE 32
#define REPLY_TIMEOUT 2000
#define CONSOLE_CHANNEL "inproc://commands"

enum message_kind
{
    READY = 1,
    START,
    STOP,
    TIME,
    PING,
    QUIT,
    ACK,
    VALUE,
    PONG
};

struct message
{
    uint64_t serial;
    uint64_t value;
    uint32_t kind;
    uint32_t reserved;
};

void log_zmq(const char *operation);
void *open_socket(void *context, int type, int linger);
int close_socket(void *socket);
int send_message(void *socket, const char *route, struct message message);
int receive_message(void *socket, char *route, struct message *message);

#endif

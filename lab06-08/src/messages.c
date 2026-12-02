#include "messages.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zmq.h>

void log_zmq(const char *operation)
{
    fprintf(stderr, "%s: %s\n", operation, zmq_strerror(zmq_errno()));
}

void *open_socket(void *context, int type, int linger)
{
    void *socket = zmq_socket(context, type);
    if (socket == NULL)
    {
        log_zmq("zmq_socket");
        return NULL;
    }
    int timeout = 100;
    if (zmq_setsockopt(socket, ZMQ_LINGER, &linger, sizeof(linger)) == -1 ||
        zmq_setsockopt(socket, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1)
    {
        log_zmq("zmq_setsockopt");
        close_socket(socket);
        return NULL;
    }
    return socket;
}

int close_socket(void *socket)
{
    if (socket != NULL && zmq_close(socket) == -1)
    {
        log_zmq("zmq_close");
        return -1;
    }
    return 0;
}

int send_message(void *socket, const char *route, struct message message)
{
    if (route != NULL && zmq_send(socket, route, strlen(route), ZMQ_SNDMORE | ZMQ_DONTWAIT) == -1)
    {
        return -1;
    }
    return zmq_send(socket, &message, sizeof(message), ZMQ_DONTWAIT);
}

static int receive_frame(void *socket, void *data, size_t size)
{
    int received;
    do
    {
        received = zmq_recv(socket, data, size, 0);
    } while (received == -1 && zmq_errno() == EINTR);
    return received;
}

int receive_message(void *socket, char *route, struct message *message)
{
    int valid = 1;
    if (route != NULL)
    {
        int length = receive_frame(socket, route, ROUTE_SIZE - 1);
        if (length == -1)
        {
            return -1;
        }
        int more = 0;
        size_t size = sizeof(more);
        if (zmq_getsockopt(socket, ZMQ_RCVMORE, &more, &size) == -1)
        {
            return -1;
        }
        if (!more)
        {
            return 0;
        }
        if (length < 1 || length >= ROUTE_SIZE || memchr(route, '\0', (size_t)length) != NULL)
        {
            valid = 0;
        }
        else
        {
            route[length] = '\0';
        }
    }
    int length = receive_frame(socket, message, sizeof(*message));
    if (length == -1)
    {
        return -1;
    }
    if (length != (int)sizeof(*message))
    {
        valid = 0;
    }
    for (;;)
    {
        int more = 0;
        size_t size = sizeof(more);
        if (zmq_getsockopt(socket, ZMQ_RCVMORE, &more, &size) == -1)
        {
            return -1;
        }
        if (!more)
        {
            return valid;
        }
        char discard;
        if (receive_frame(socket, &discard, sizeof(discard)) == -1)
        {
            return -1;
        }
        valid = 0;
    }
}

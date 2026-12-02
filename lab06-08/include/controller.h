#ifndef LAB068_CONTROLLER_H
#define LAB068_CONTROLLER_H

struct server_args
{
    void *context;
    int result;
};

void *run_server(void *argument);

#endif

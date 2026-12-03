#ifndef TRANSPORT_H
#define TRANSPORT_H

#include "protocol.h"

#include <zmq.h>

typedef struct {
    unsigned char data[255];
    size_t size;
} Identity;

void *bind_router(void *context, const char *directory, int id);
void *connect_dealer(void *context, const char *directory, int id, bool verify);
void close_socket(void *socket);
void close_context(void *context);
void remove_endpoint(const char *directory, int id);

bool send_message(void *socket, const Message *message);
int receive_message(void *socket, Message *message);
int receive_router(void *socket, Identity *sender, Message *message);
bool send_router(void *socket, const Identity *receiver, const Message *message);

int poll_items(zmq_pollitem_t *items, int count, int timeout);
bool exchange(void *socket, Message *message, int timeout);

#endif

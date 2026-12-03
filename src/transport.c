#include "transport.h"
#include "common.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

void close_socket(void *socket) {
    if (socket) {
        zmq_close(socket);
    }
}

void close_context(void *context) {
    while (zmq_ctx_term(context) < 0 && errno == EINTR) {
    }
}

static void address(char endpoint[114], const char *directory, int id) {
    snprintf(endpoint, 114, "ipc://%s/node-%d.sock", directory, id);
}

void remove_endpoint(const char *directory, int id) {
    char endpoint[114];
    address(endpoint, directory, id);

    if (unlink(endpoint + sizeof("ipc://") - 1) < 0 && errno != ENOENT) {
        perror("unlink");
    }
}

static void *open_socket(void *context, int type, const char *directory, int id) {
    void *const socket = zmq_socket(context, type);
    if (!socket) {
        return NULL;
    }

    const int zero = 0;
    const int one = 1;
    const int option = type == ZMQ_ROUTER ? ZMQ_ROUTER_MANDATORY : ZMQ_IMMEDIATE;
    char endpoint[114];
    address(endpoint, directory, id);

    if (zmq_setsockopt(socket, ZMQ_LINGER, &zero, sizeof(zero)) < 0 ||
        zmq_setsockopt(socket, option, &one, sizeof(one)) < 0) {
        close_socket(socket);
        return NULL;
    }

    const int result = type == ZMQ_ROUTER ? zmq_bind(socket, endpoint) : zmq_connect(socket, endpoint);
    if (result < 0) {
        close_socket(socket);
        return NULL;
    }
    return socket;
}

void *bind_router(void *context, const char *directory, int id) {
    return open_socket(context, ZMQ_ROUTER, directory, id);
}

void *connect_dealer(void *context, const char *directory, int id, bool verify) {
    void *const dealer = open_socket(context, ZMQ_DEALER, directory, id);
    Message hello = {.target_id = id, .op = HELLO};

    if (dealer && verify && (!exchange(dealer, &hello, LINK_TIMEOUT) || hello.status != OK)) {
        close_socket(dealer);
        return NULL;
    }
    return dealer;
}

bool send_message(void *socket, const Message *message) {
    return zmq_send(socket, message, sizeof(*message), ZMQ_DONTWAIT) >= 0;
}

// 1: message, 0: empty queue, -1: error
int receive_message(void *socket, Message *message) {
    const int count = zmq_recv(socket, message, sizeof(*message), ZMQ_DONTWAIT);
    if (count < 0) {
        return errno == EAGAIN || errno == EINTR ? 0 : -1;
    }

    if (count != (int)sizeof(*message)) {
        errno = EPROTO;
        return -1;
    }

    return 1;
}

int receive_router(void *socket, Identity *sender, Message *message) {
    const int count = zmq_recv(socket, sender->data, sizeof(sender->data), ZMQ_DONTWAIT);
    if (count < 0) {
        return errno == EAGAIN || errno == EINTR ? 0 : -1;
    }

    int more = 0;
    size_t size = sizeof(more);
    if (count == 0 || count > (int)sizeof(sender->data) ||
        zmq_getsockopt(socket, ZMQ_RCVMORE, &more, &size) < 0 || !more) {
        errno = EPROTO;
        return -1;
    }

    sender->size = (size_t)count;
    if (receive_message(socket, message) != 1 ||
        zmq_getsockopt(socket, ZMQ_RCVMORE, &more, &size) < 0 || more) {
        errno = EPROTO;
        return -1;
    }

    return 1;
}

bool send_router(void *socket, const Identity *receiver, const Message *message) {
    if (zmq_send(socket, receiver->data, receiver->size, ZMQ_SNDMORE | ZMQ_DONTWAIT) < 0) {
        // A missing receiver is a lost reply, not a fatal socket error
        return errno == EHOSTUNREACH || errno == EAGAIN || errno == EINTR;
    }

    // A started multipart message must be completed
    return send_message(socket, message);
}

int poll_items(zmq_pollitem_t *items, int count, int timeout) {
    const int result = zmq_poll(items, count, timeout);
    return result < 0 && errno == EINTR ? 0 : result;
}

bool exchange(void *socket, Message *message, int timeout) {
    if (!socket) {
        return false;
    }

    const int64_t deadline = now_ms() + timeout;
    bool sent = false;

    while (!stopping) {
        const int64_t remaining = deadline - now_ms();
        if (remaining <= 0) {
            break;
        }

        zmq_pollitem_t item = {socket, -1, sent ? ZMQ_POLLIN : ZMQ_POLLOUT, 0};
        if (poll_items(&item, 1, (int)remaining) < 0) {
            return false;
        }

        if (!sent && (item.revents & ZMQ_POLLOUT)) {
            sent = send_message(socket, message);
            if (!sent && errno != EAGAIN && errno != EINTR) {
                return false;
            }
        } else if (sent && (item.revents & ZMQ_POLLIN)) {
            Message reply;
            const int received = receive_message(socket, &reply);
            if (received < 0) {
                return false;
            }
            if (received && reply.request_id == message->request_id &&
                reply.target_id == message->target_id && reply.op == message->op &&
                now_ms() < deadline) {
                *message = reply;
                return true;
            }
        }
    }

    return false;
}

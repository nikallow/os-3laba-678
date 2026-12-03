#include "common.h"
#include "transport.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <unistd.h>

typedef struct {
    int id;
    const char *directory;
    void *context;
    void *router;
    void *child_dealers[2];
    Identity parent_identity;
    uint64_t last_request_id;
    bool running;
    int64_t started;
    int64_t accumulated;
} Worker;

static void set_child(Worker *worker, Message *message) {
    const Side side = message->side;
    const int id = message->child_id;
    if ((side != LEFT && side != RIGHT) ||
        (id != NO_NODE && (id == worker->id || (id < worker->id) != (side == LEFT)))) {
        message->status = INVALID;
        return;
    }

    void *next = NULL;
    if (id != NO_NODE) {
        next = connect_dealer(worker->context, worker->directory, id, !message->force);
        if (!next) {
            message->status = UNAVAILABLE;
            return;
        }
    }

    close_socket(worker->child_dealers[side]);
    worker->child_dealers[side] = next;
}

static void execute(Worker *worker, Message *message) {
    switch (message->op) {
    case START:
        if (!worker->running) {
            worker->started = now_ms();
            worker->running = true;
        }
        break;
    case STOP:
        if (worker->running) {
            worker->accumulated += now_ms() - worker->started;
            worker->running = false;
        }
        break;
    case TIME:
        message->value = worker->accumulated;
        if (worker->running) {
            message->value += now_ms() - worker->started;
        }
        break;
    case PING:
        break;
    case SET_CHILD:
        set_child(worker, message);
        break;
    default:
        message->status = INVALID;
        break;
    }
}

static bool handle_request(Worker *worker) {
    Identity sender = {0};
    Message message;
    const int received = receive_router(worker->router, &sender, &message);
    if (received != 1) {
        return received == 0;
    }

    // A prospective parent may check the link without taking over routing
    if (message.op == HELLO) {
        message.status = message.target_id == worker->id ? OK : INVALID;
        return send_router(worker->router, &sender, &message);
    }

    // Discard requests delayed on an old path after a topology change
    if (message.request_id <= worker->last_request_id) {
        return true;
    }
    worker->last_request_id = message.request_id;
    worker->parent_identity = sender;

    if (message.target_id == worker->id) {
        execute(worker, &message);
    } else {
        const Side side = message.target_id < worker->id ? LEFT : RIGHT;
        void *const child = worker->child_dealers[side];
        if (child && send_message(child, &message)) {
            return true;
        }
        message.status = UNAVAILABLE;
    }

    return send_router(worker->router, &sender, &message);
}

static bool forward_reply(const Worker *worker, Side side) {
    Message reply;
    const int received = receive_message(worker->child_dealers[side], &reply);
    if (received != 1) {
        return received == 0;
    }

    return !worker->parent_identity.size ||
           send_router(worker->router, &worker->parent_identity, &reply);
}

static bool run(Worker *worker) {
    while (!stopping) {
        zmq_pollitem_t items[] = {
            {worker->router, -1, ZMQ_POLLIN, 0},
            {worker->child_dealers[LEFT], -1, ZMQ_POLLIN, 0},
            {worker->child_dealers[RIGHT], -1, ZMQ_POLLIN, 0},
        };
        if (poll_items(items, 3, 100) < 0) {
            return false;
        }

        // Read child events before a request can replace their sockets
        if ((items[1].revents & ZMQ_POLLIN) && !forward_reply(worker, LEFT)) {
            return false;
        }
        if ((items[2].revents & ZMQ_POLLIN) && !forward_reply(worker, RIGHT)) {
            return false;
        }
        if ((items[0].revents & ZMQ_POLLIN) && !handle_request(worker)) {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv) {
    Worker worker = {0};
    int parent;
    if (argc != 4 || !parse_int(argv[1], &worker.id) || !parse_int(argv[3], &parent)) {
        return EXIT_FAILURE;
    }
    if (install_signals() < 0 || prctl(PR_SET_PDEATHSIG, SIGKILL) < 0 || getppid() != parent) {
        return EXIT_FAILURE;
    }

    worker.directory = argv[2];
    worker.context = zmq_ctx_new();
    if (!worker.context) {
        perror("zmq_ctx_new");
        return EXIT_FAILURE;
    }

    worker.router = bind_router(worker.context, worker.directory, worker.id);
    const bool success = worker.router && run(&worker);
    if (!success) {
        perror("worker");
    }

    close_socket(worker.child_dealers[LEFT]);
    close_socket(worker.child_dealers[RIGHT]);
    close_socket(worker.router);
    close_context(worker.context);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}

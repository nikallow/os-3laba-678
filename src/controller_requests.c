#include "controller.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Message new_request(Controller *controller, int id, Operation op) {
    return (Message){.request_id = controller->next_request_id++, .target_id = id, .op = op};
}

static void print_reply(int id, Operation op, Status status, int64_t value) {
    if (status != OK) {
        printf("Error:%d: %s\n", id,
               status == UNAVAILABLE ? "Node is unavailable" : "Invalid timer command");
    } else if (op == TIME) {
        printf("Ok:%d: %" PRId64 "\n", id, value);
    } else {
        printf("Ok:%d\n", id);
    }
}

static void submit(Controller *controller, int id, Operation op) {
    const Message message = new_request(controller, id, op);
    Pending *const pending = malloc(sizeof(*pending));
    if (!pending) {
        printf("Error:%d: Out of memory\n", id);
        return;
    }

    if (!controller->root_dealer || !send_message(controller->root_dealer, &message)) {
        free(pending);
        print_reply(id, op, UNAVAILABLE, 0);
        return;
    }

    *pending = (Pending){message.request_id, id, op, now_ms() + REQUEST_TIMEOUT,
                         controller->pending};
    controller->pending = pending;
}

static bool receive_replies(Controller *controller) {
    if (!controller->root_dealer) {
        return true;
    }

    Message reply;
    int received;
    while ((received = receive_message(controller->root_dealer, &reply)) == 1) {
        Pending **link = &controller->pending;
        while (*link && (*link)->request_id != reply.request_id) {
            link = &(*link)->next;
        }

        Pending *const pending = *link;
        if (!pending || now_ms() >= pending->deadline ||
            pending->target_id != reply.target_id || pending->op != reply.op) {
            continue;
        }

        print_reply(reply.target_id, reply.op, reply.status, reply.value);
        *link = pending->next;
        free(pending);
    }

    if (received < 0) {
        perror("receive_message");
        return false;
    }
    return true;
}

static void expire_requests(Controller *controller) {
    const int64_t now = now_ms();
    Pending **link = &controller->pending;

    while (*link) {
        Pending *const pending = *link;
        if (now < pending->deadline) {
            link = &pending->next;
            continue;
        }

        print_reply(pending->target_id, pending->op, UNAVAILABLE, 0);
        *link = pending->next;
        free(pending);
    }
}

bool service_replies(Controller *controller) {
    reap_children(controller);
    if (!receive_replies(controller)) {
        return false;
    }
    expire_requests(controller);
    return true;
}

bool drain_requests(Controller *controller) {
    while (controller->pending && !stopping) {
        if (!service_replies(controller)) {
            return false;
        }

        zmq_pollitem_t item = {controller->root_dealer, -1, ZMQ_POLLIN, 0};
        if (controller->pending && poll_items(&item, 1, 25) < 0) {
            perror("zmq_poll");
            return false;
        }
    }
    return true;
}

void free_requests(Controller *controller) {
    while (controller->pending) {
        Pending *const next = controller->pending->next;
        free(controller->pending);
        controller->pending = next;
    }
}

void execute(Controller *controller, int id, const char *name) {
    if (!find_node(controller->root, id)) {
        printf("Error:%d: Not found\n", id);
        return;
    }

    Operation op;
    if (strcmp(name, "start") == 0) {
        op = START;
    } else if (strcmp(name, "stop") == 0) {
        op = STOP;
    } else if (strcmp(name, "time") == 0) {
        op = TIME;
    } else {
        printf("Error:%d: Invalid timer command\n", id);
        return;
    }

    submit(controller, id, op);
}

bool reachable(Controller *controller, int id) {
    Message message = new_request(controller, id, PING);
    return exchange(controller->root_dealer, &message, REQUEST_TIMEOUT) && message.status == OK;
}

static void ping_tree(Controller *controller, const Node *node, bool parent_available, bool *first) {
    if (!node) {
        return;
    }

    const bool available = parent_available && reachable(controller, node->id);
    ping_tree(controller, node->left, available, first);

    if (!available) {
        printf("%s%d", *first ? "" : ";", node->id);
        *first = false;
    }

    ping_tree(controller, node->right, available, first);
}

void ping_all(Controller *controller) {
    bool first = true;
    printf("Ok: ");
    ping_tree(controller, controller->root, true, &first);
    puts(first ? "-1" : "");
}

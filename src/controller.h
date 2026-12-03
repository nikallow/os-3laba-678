#ifndef CONTROLLER_H
#define CONTROLLER_H

#include "common.h"
#include "transport.h"

#include <sys/types.h>

typedef struct Node {
    int id;
    pid_t pid;
    struct Node *left;
    struct Node *right;
} Node;

typedef struct Pending {
    uint64_t request_id;
    int target_id;
    Operation op;
    int64_t deadline;
    struct Pending *next;
} Pending;

typedef struct {
    char directory[32];
    void *context;
    void *root_dealer;
    Node *root;
    Pending *pending;
    uint64_t next_request_id;
    bool topology_uncertain;
} Controller;

const Node *find_node(const Node *root, int id);
bool create_node(Controller *controller, int id);
bool remove_node(Controller *controller, int id);

bool spawn_node(Controller *controller, Node *node);
void reap_children(Controller *controller);
bool destroy_node(const Controller *controller, Node *node);
bool destroy_tree(const Controller *controller, Node *node);

Message new_request(Controller *controller, int id, Operation op);
void execute(Controller *controller, int id, const char *name);
bool reachable(Controller *controller, int id);
void ping_all(Controller *controller);
bool service_replies(Controller *controller);
bool drain_requests(Controller *controller);
void free_requests(Controller *controller);

#endif

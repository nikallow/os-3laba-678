#include "controller.h"

#include <stdio.h>
#include <stdlib.h>

typedef enum { LINK_UPDATED, LINK_REJECTED, LINK_UNKNOWN } LinkResult;

static Node **find_link(Node **root, int id, Node **parent) {
    *parent = NULL;
    while (*root && (*root)->id != id) {
        *parent = *root;
        root = id < (*root)->id ? &(*root)->left : &(*root)->right;
    }

    return root;
}

const Node *find_node(const Node *root, int id) {
    while (root && root->id != id) {
        root = id < root->id ? root->left : root->right;
    }

    return root;
}

static bool set_root(Controller *controller, const Node *node) {
    void *next = NULL;
    if (node) {
        next = connect_dealer(controller->context, controller->directory, node->id, true);
        if (!next) {
            return false;
        }
    }

    close_socket(controller->root_dealer);
    controller->root_dealer = next;
    return true;
}

static LinkResult set_child(Controller *controller, const Node *parent, Side side, const Node *child, bool force) {
    Message message = new_request(controller, parent->id, SET_CHILD);
    message.side = side;
    message.child_id = child ? child->id : NO_NODE;
    message.force = force;

    if (!exchange(controller->root_dealer, &message, REQUEST_TIMEOUT)) {
        return LINK_UNKNOWN;
    }

    return message.status == OK ? LINK_UPDATED : LINK_REJECTED;
}

static void restore_child(Controller *controller, const Node *parent, Side side, const Node *old) {
    if (set_child(controller, parent, side, old, true) != LINK_UPDATED) {
        // Do not kill a healthy parent or make further changes to an uncertain tree
        controller->topology_uncertain = true;
        fprintf(stderr, "Cannot confirm rollback of node %d\n", parent->id);
    }
}

static bool change_child(Controller *controller, const Node *parent, Side side, const Node *old, const Node *next) {
    const LinkResult result = set_child(controller, parent, side, next, false);

    if (result == LINK_UNKNOWN) {
        restore_child(controller, parent, side, old);
    }

    return result == LINK_UPDATED;
}

static bool replace_link(Controller *controller, const Node *parent, const Node *old, const Node *next) {
    if (!parent) {
        return set_root(controller, next);
    }

    const int id = old ? old->id : next->id;
    const Side side = id < parent->id ? LEFT : RIGHT;
    return change_child(controller, parent, side, old, next);
}

bool create_node(Controller *controller, int id) {
    Node *parent;
    Node **const link = find_link(&controller->root, id, &parent);

    if (*link) {
        puts("Error: Already exists");
        return true;
    }
    if (parent && !reachable(controller, parent->id)) {
        puts("Error: Parent is unavailable");
        return true;
    }

    Node *const node = calloc(1, sizeof(*node));
    if (!node) {
        puts("Error: Out of memory");
        return true;
    }
    node->id = id;

    if (!spawn_node(controller, node) || !replace_link(controller, parent, NULL, node)) {
        const bool stopped = destroy_node(controller, node);
        puts("Error: Cannot create node");
        return stopped;
    }

    *link = node;
    printf("Ok: %ld\n", (long)node->pid);
    return true;
}

bool remove_node(Controller *controller, int id) {
    Node *parent;
    Node **const link = find_link(&controller->root, id, &parent);
    Node *const node = *link;

    if (!node) {
        puts("Error: Not found");
        return true;
    }
    if (!reachable(controller, node->id)) {
        puts("Error: Node is unavailable");
        return true;
    }

    Node *const next = node->right ? node->right : node->left;
    Node *minimum = NULL;

    // Join both subtrees by attaching the left one to the minimum on the right
    if (node->left && node->right) {
        minimum = node->right;
        while (minimum->left) {
            minimum = minimum->left;
        }

        if (!change_child(controller, minimum, LEFT, NULL, node->left)) {
            puts("Error: Cannot reconfigure topology");
            return true;
        }
    }

    if (!replace_link(controller, parent, node, next)) {
        if (minimum) {
            restore_child(controller, minimum, LEFT, NULL);
        }
        puts("Error: Cannot reconfigure topology");
        return true;
    }

    if (minimum) {
        minimum->left = node->left;
    }
    *link = next;

    const bool stopped = destroy_node(controller, node);
    puts(stopped ? "Ok" : "Error: Cannot stop node");
    return stopped;
}

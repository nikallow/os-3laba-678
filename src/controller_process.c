#include "controller.h"

#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

bool spawn_node(Controller *controller, Node *node) {
    char id[32], parent[32];
    snprintf(id, sizeof(id), "%d", node->id);
    snprintf(parent, sizeof(parent), "%ld", (long)getpid());

    char *const args[] = {"./worker", id, controller->directory, parent, NULL};
    const int error = posix_spawn(&node->pid, args[0], NULL, NULL, args, environ);
    if (error) {
        node->pid = 0;
        fprintf(stderr, "posix_spawn: %s\n", strerror(error));
        return false;
    }

    return true;
}

static void mark_reaped(Node *node, pid_t pid) {
    if (!node) {
        return;
    }
    if (node->pid == pid) {
        node->pid = 0;
        return;
    }

    mark_reaped(node->left, pid);
    mark_reaped(node->right, pid);
}

void reap_children(Controller *controller) {
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
        mark_reaped(controller->root, pid);
    }
}

static bool stop_node(Node *node) {
    if (node->pid == 0) {
        return true;
    }

    if (kill(node->pid, SIGTERM) < 0 && errno != ESRCH) {
        perror("kill SIGTERM");
        return false;
    }

    const int64_t deadline = now_ms() + 300;
    pid_t result;
    do {
        result = waitpid(node->pid, NULL, WNOHANG);
        if (result == 0) {
            poll_items(NULL, 0, 10);
        }
    } while ((result == 0 || (result < 0 && errno == EINTR)) && now_ms() < deadline);

    if (result == 0 || (result < 0 && errno == EINTR)) {
        if (kill(node->pid, SIGKILL) < 0 && errno != ESRCH) {
            perror("kill SIGKILL");
            return false;
        }
        do {
            result = waitpid(node->pid, NULL, 0);
        } while (result < 0 && errno == EINTR);
    }

    if (result < 0 && errno != ECHILD) {
        perror("waitpid");
        return false;
    }

    node->pid = 0;
    return true;
}

bool destroy_node(const Controller *controller, Node *node) {
    const bool stopped = stop_node(node);
    remove_endpoint(controller->directory, node->id);
    free(node);
    return stopped;
}

bool destroy_tree(const Controller *controller, Node *node) {
    if (!node) {
        return true;
    }

    const bool left = destroy_tree(controller, node->left);
    const bool right = destroy_tree(controller, node->right);
    const bool stopped = destroy_node(controller, node);
    return left && right && stopped;
}

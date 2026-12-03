#include "controller.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool command(Controller *controller, char *line) {
    char *save;
    const char *const name = strtok_r(line, " \t\r", &save);
    if (!name) {
        return true;
    }

    const char *const arg = strtok_r(NULL, " \t\r", &save);
    const char *const extra = strtok_r(NULL, " \t\r", &save);
    const char *const end = strtok_r(NULL, " \t\r", &save);
    int id;

    if (strcmp(name, "exec") == 0 && arg && extra && !end && parse_int(arg, &id)) {
        execute(controller, id, extra);
        return true;
    }

    // The tree must not change while ordinary requests are pending
    if (!drain_requests(controller)) {
        return false;
    }
    if (stopping) {
        return true;
    }

    if (strcmp(name, "pingall") == 0 && !arg) {
        ping_all(controller);
        return true;
    }

    if (strcmp(name, "create") == 0 && arg && !end && parse_int(arg, &id)) {
        if (id == NO_NODE) {
            puts("Error: Invalid node ID");
        } else if (controller->topology_uncertain) {
            puts("Error: Topology is inconsistent");
        } else {
            return create_node(controller, id);
        }
    } else if (strcmp(name, "remove") == 0 && arg && !extra && parse_int(arg, &id)) {
        if (controller->topology_uncertain) {
            puts("Error: Topology is inconsistent");
        } else {
            return remove_node(controller, id);
        }
    } else {
        puts("Error: Invalid command");
    }

    return true;
}

static bool process_line(Controller *controller, char *line, size_t length, bool overflow) {
    if (overflow) {
        puts("Error: Command is too long or contains NUL");
        return true;
    }

    line[length] = '\0';
    return command(controller, line);
}

static bool run(Controller *controller) {
    char line[256];
    size_t length = 0;
    bool overflow = false;

    while (!stopping) {
        if (!service_replies(controller)) {
            return false;
        }

        zmq_pollitem_t items[] = {
            {NULL, STDIN_FILENO, ZMQ_POLLIN, 0},
            {controller->root_dealer, -1, ZMQ_POLLIN, 0},
        };
        if (poll_items(items, 2, 50) < 0) {
            perror("zmq_poll");
            return false;
        }
        if (!(items[0].revents & (ZMQ_POLLIN | ZMQ_POLLERR))) {
            continue;
        }

        char buffer[1024];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("read");
            return false;
        }

        if (count == 0) {
            return process_line(controller, line, length, overflow) && drain_requests(controller);
        }

        for (ssize_t i = 0; i < count && !stopping; ++i) {
            if (buffer[i] == '\n') {
                if (!process_line(controller, line, length, overflow)) {
                    return false;
                }
                length = 0;
                overflow = false;
            } else if (buffer[i] == '\0' || length == sizeof(line) - 1) {
                overflow = true;
            } else if (!overflow) {
                line[length++] = buffer[i];
            }
        }
    }
    return true;
}

int main(void) {
    Controller controller = {.directory = "/tmp/os-lab-XXXXXX", .next_request_id = 1};
    setvbuf(stdout, NULL, _IOLBF, 0);

    if (install_signals() < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }
    if (!mkdtemp(controller.directory)) {
        perror("mkdtemp");
        return EXIT_FAILURE;
    }

    controller.context = zmq_ctx_new();
    if (!controller.context) {
        perror("zmq_ctx_new");
        rmdir(controller.directory);
        return EXIT_FAILURE;
    }

    bool success = run(&controller);

    free_requests(&controller);
    close_socket(controller.root_dealer);
    if (!destroy_tree(&controller, controller.root)) {
        success = false;
    }
    close_context(controller.context);
    if (rmdir(controller.directory) < 0) {
        perror("rmdir");
        success = false;
    }

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#define NO_NODE (-1)
#define LINK_TIMEOUT 500
#define REQUEST_TIMEOUT 1500

typedef enum { HELLO, SET_CHILD, START, STOP, TIME, PING } Operation;
typedef enum { OK, UNAVAILABLE, INVALID } Status;
typedef enum { LEFT, RIGHT } Side;

// Both executables use the same local C ABI
typedef struct {
    uint64_t request_id;
    int64_t value;
    int target_id;
    int child_id;
    Operation op;
    Status status;
    Side side;
    bool force;
} Message;

#endif

#include "common.h"

RuntimeState::RuntimeState() :
    _postCodeQueue(sizeof(SegmentData), POST_MAX_QUEUE_SIZE, FIFO)
{}

bool RuntimeState::begin() {
    initialized = true;

    return true;
}
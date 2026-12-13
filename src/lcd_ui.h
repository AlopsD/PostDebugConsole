#pragma once

#include "codes.h"

// Initialize the LCD UI (LCD over Wire1, buttons, error DB). Called once from
// core 0 setup(). `fwVersion` is the __FW_VERSION__ string shown on BOOT.
void lcdUiBegin(const char* fwVersion);

// Push a newly received POST code into the circular history. Core 0 only.
void lcdUiPush(const SegmentData& segData);

// Poll buttons, advance the UI state machine and refresh the LCD. Call from
// core 0 loop() every iteration.
void lcdUiPoll();

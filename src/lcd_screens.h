#pragma once

// Pure, host-testable screen formatting for the 20x4 HD44780 LCD.
// No Arduino.h here on purpose: only C headers, so this can be compiled and
// exercised on a PC with plain g++.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef APP_NAME
#define APP_NAME "DurangoPOST"
#endif

#define LCD_COLS 20
#define LCD_ROWS 4
// Description text uses 19 columns; the 20th column carries the scroll arrows.
#define LCD_DESC_COLS 19

// Hex-format a POST code: uppercase, zero-padded to at least `minDigits`,
// never more than 16 digits. `out` must hold at least 17 bytes.
void formatCode(uint64_t code, char out[17], uint8_t minDigits);

// Word-wrap `text` into lines of at most `width` columns. Words longer than
// `width` are cut at the limit. Returns the number of lines produced (bounded
// by `maxLines`). Empty text yields a single line: "Sem descricao.".
uint8_t wrapText(const char* text, uint8_t width, char lines[][20], uint8_t maxLines);

// Model table accessors (index 0..3, clamped).
const char* getModelName(uint8_t index);
const char* getModelAbbrev(uint8_t index);

// Frame builders: fill `frame[4][21]` with exactly 20 visible characters per
// row (space-padded) plus a NUL terminator.

// Boot screen. `fwVersion` is the firmware version string (from __FW_VERSION__).
void buildBootFrame(char frame[4][21], const char* fwVersion, uint16_t codeCount,
                    bool csvError, uint8_t modelIndex);

// Monitor active, no history yet.
void buildWaitingFrame(char frame[4][21], uint8_t modelIndex);

// Monitor with a known code.
void buildMonitorKnownFrame(char frame[4][21], const char* flavor, uint64_t code,
                            uint16_t pos, uint16_t total,
                            const char* type, const char* name, const char* modelAbbrev);

// Monitor with an unknown code.
void buildMonitorUnknownFrame(char frame[4][21], const char* flavor, uint64_t code,
                              uint16_t pos, uint16_t total);

// Description screen. `lines` holds pre-wrapped text (19 chars per row, from
// wrapText); `totalLines` is its length; `scrollTop` is the first visible row.
void buildDescriptionFrame(char frame[4][21], const char* flavor, uint64_t code,
                           const char lines[][20], uint8_t totalLines, uint8_t scrollTop);

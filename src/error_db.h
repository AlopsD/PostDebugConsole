#pragma once

#include <stdint.h>
#include "codes.h"

#define ERROR_CSV_PATH "/errors.csv"

// Fixed-size field buffers. The CSV is streamed line-by-line (never loaded
// whole into RAM); these sizes bound a single row/field.
#define ERROR_TYPE_MAX 16
#define ERROR_NAME_MAX 16
#define ERROR_DESC_MAX 512

typedef struct {
    char type[ERROR_TYPE_MAX];
    char name[ERROR_NAME_MAX];
    char desc[ERROR_DESC_MAX]; // description for the selected model (FAT fallback applied)
} ErrorInfo;

// Mount LittleFS and count data rows for the "Base: N codigos" screen.
// Returns true on success. On failure (LittleFS or missing file) the failed
// flag is set so the UI can show "ERRO CSV".
bool errorDbBegin();

// Number of data rows counted at init (0 if the CSV failed to load).
uint16_t errorDbCount();

// True if the CSV could not be loaded.
bool errorDbFailed();

// Look up a POST code for a given model (0..3). Streams the CSV line by line
// with a fixed buffer; an over-long line is discarded with a serial warning.
// Returns true and fills `out` if found. An empty model description falls back
// to the FAT column.
bool lookupError(CodeFlavor f, uint64_t code, uint8_t model, ErrorInfo& out);

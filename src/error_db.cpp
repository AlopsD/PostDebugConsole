#include "error_db.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <stdlib.h>
#include <string.h>

#define CSV_LINE_MAX 2048

// File-scope working buffers (core0 only, no reentrancy needed) so the
// streaming parse stays off the stack.
static char s_field[ERROR_DESC_MAX];
static char s_descFAT[ERROR_DESC_MAX];
static char s_descModel[ERROR_DESC_MAX];

static bool s_began = false;
static bool s_failed = false;
static uint16_t s_count = 0;

// Read one CSV line into `line` (at most maxLen-1 chars + NUL). Skips CR.
// Returns true if a line was read, false on EOF. A line longer than the buffer
// is consumed (rest discarded) and reported via `*tooLong`.
static bool csvReadLine(File& f, char* line, size_t maxLen, bool* tooLong) {
    *tooLong = false;
    size_t len = 0;
    bool any = false;

    while (f.available()) {
        int c = f.read();
        if (c < 0) {
            break;
        }
        if (c == '\n') {
            any = true;
            break;
        }
        if (c == '\r') {
            continue;
        }
        any = true;
        if (len + 1 < maxLen) {
            line[len++] = (char)c;
        } else {
            *tooLong = true;
        }
    }
    line[len] = '\0';
    return any;
}

// Extract the next CSV field starting at *cursor. Handles double-quoted fields
// ("" = escaped quote). Advances *cursor past the field and its delimiter.
// Returns false when no field remains.
static bool csvNextField(const char* line, size_t* cursor, char* out, size_t outMax) {
    size_t i = *cursor;
    if (line[i] == '\0') {
        return false;
    }

    size_t o = 0;
    bool quoted = (line[i] == '"');
    if (quoted) {
        i++; // skip opening quote
    }

    while (line[i] != '\0') {
        char c = line[i];
        if (quoted && c == '"') {
            if (line[i + 1] == '"') {
                if (o + 1 < outMax) {
                    out[o++] = '"';
                }
                i += 2;
                continue;
            }
            // closing quote
            i++;
            break;
        }
        if (!quoted && c == ';') {
            break;
        }
        if (o + 1 < outMax) {
            out[o++] = c;
        }
        i++;
    }
    out[o] = '\0';

    if (line[i] == ';') {
        i++;
    }
    *cursor = i;
    return true;
}

static const char* flavorToName(CodeFlavor f) {
    switch (f) {
        case CODE_FLAVOR_CPU: return "CPU";
        case CODE_FLAVOR_SP:  return "SP";
        case CODE_FLAVOR_SMC: return "SMC";
        case CODE_FLAVOR_OS:  return "OS";
        default:              return "";
    }
}

static bool isKnownFlavorName(const char* s) {
    return strcmp(s, "CPU") == 0 || strcmp(s, "SP") == 0
        || strcmp(s, "SMC") == 0 || strcmp(s, "OS") == 0;
}

bool errorDbBegin() {
    if (s_began) {
        return !s_failed;
    }
    s_began = true;

    if (!LittleFS.begin()) {
        Serial.println("[CSV] LittleFS mount failed");
        s_failed = true;
        return false;
    }

    File f = LittleFS.open(ERROR_CSV_PATH, "r");
    if (!f) {
        Serial.println("[CSV] errors.csv not found");
        s_failed = true;
        return false;
    }

    char line[CSV_LINE_MAX];
    s_count = 0;
    while (f.available()) {
        bool tooLong = false;
        if (!csvReadLine(f, line, sizeof(line), &tooLong)) {
            break; // EOF
        }
        if (tooLong) {
            Serial.println("[CSV] linha muito longa (>2047 bytes), descartada");
            continue;
        }
        if (line[0] == '\0' || line[0] == '#') {
            continue; // blank or comment
        }

        size_t cur = 0;
        char flavor[8];
        if (!csvNextField(line, &cur, flavor, sizeof(flavor))) {
            continue;
        }
        if (isKnownFlavorName(flavor)) {
            s_count++;
        }
    }
    f.close();

    Serial.printf("[CSV] %u codigos carregados\r\n", s_count);
    return true;
}

uint16_t errorDbCount() {
    return s_count;
}

bool errorDbFailed() {
    return s_failed;
}

bool lookupError(CodeFlavor f, uint64_t code, uint8_t model, ErrorInfo& out) {
    if (!s_began || s_failed) {
        return false;
    }

    const char* targetFlavor = flavorToName(f);
    if (targetFlavor[0] == '\0') {
        return false;
    }
    model &= 3;

    File file = LittleFS.open(ERROR_CSV_PATH, "r");
    if (!file) {
        return false;
    }

    char line[CSV_LINE_MAX];
    bool found = false;

    while (file.available() && !found) {
        bool tooLong = false;
        if (!csvReadLine(file, line, sizeof(line), &tooLong)) {
            break; // EOF
        }
        if (tooLong) {
            Serial.println("[CSV] linha muito longa (>2047 bytes), descartada");
            continue;
        }
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }

        size_t cur = 0;
        char flavor[8];
        char codeStr[17];
        char type[ERROR_TYPE_MAX];
        char name[ERROR_NAME_MAX];

        if (!csvNextField(line, &cur, flavor, sizeof(flavor))) {
            continue;
        }
        if (strcmp(flavor, "FLAVOR") == 0) {
            continue; // header line
        }
        if (strcmp(flavor, targetFlavor) != 0) {
            continue;
        }
        if (!csvNextField(line, &cur, codeStr, sizeof(codeStr))) {
            continue;
        }
        if (strtoull(codeStr, NULL, 16) != code) {
            continue;
        }
        if (!csvNextField(line, &cur, type, sizeof(type))) {
            continue;
        }
        if (!csvNextField(line, &cur, name, sizeof(name))) {
            continue;
        }

        // Desc columns 4..7: FAT, ONS, ONX, SER. Keep FAT (fallback) and the
        // requested model's column.
        s_descFAT[0] = '\0';
        s_descModel[0] = '\0';
        for (int i = 0; i < 4; i++) {
            if (!csvNextField(line, &cur, s_field, sizeof(s_field))) {
                break;
            }
            if (i == 0) {
                strcpy(s_descFAT, s_field);
            }
            if (i == (int)model) {
                strcpy(s_descModel, s_field);
            }
        }
        if (model != 0 && s_descModel[0] == '\0') {
            strcpy(s_descModel, s_descFAT);
        }

        strcpy(out.type, type);
        strcpy(out.name, name);
        strcpy(out.desc, s_descModel);
        found = true;
    }

    file.close();
    return found;
}

#include "lcd_screens.h"

void formatCode(uint64_t code, char out[17], uint8_t minDigits) {
    char tmp[17];
    snprintf(tmp, sizeof(tmp), "%llX", (unsigned long long)code);

    uint8_t len = (uint8_t)strlen(tmp);
    if (minDigits > 16) {
        minDigits = 16;
    }

    if (len < minDigits) {
        uint8_t pad = minDigits - len;
        memset(out, '0', pad);
        strcpy(out + pad, tmp);
    } else {
        strcpy(out, tmp);
    }
}

// Map non-ASCII bytes to '?' and control characters (incl. \r, \t) to space.
static char sanitizeChar(char c) {
    unsigned char uc = (unsigned char)c;
    if (uc >= 0x80) {
        return '?';
    }
    if (uc < 0x20 || uc == 0x7F) {
        return ' ';
    }
    return c;
}

uint8_t wrapText(const char* text, uint8_t width, char lines[][20], uint8_t maxLines) {
    // Rows are 20 bytes: at most 19 visible chars + NUL.
    if (width > 19) {
        width = 19;
    }

    if (text == NULL || text[0] == '\0') {
        strcpy(lines[0], "Sem descricao.");
        return 1;
    }

    uint8_t lineCount = 0;
    char line[20];
    size_t col = 0;
    line[0] = '\0';

    const char* p = text;
    while (*p != '\0' && lineCount < maxLines) {
        // Skip word separators.
        while (*p == ' ') {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        // Locate the next word (run of non-space characters).
        const char* wstart = p;
        while (*p != '\0' && *p != ' ') {
            p++;
        }
        size_t wlen = (size_t)(p - wstart);

        // Wrap to a fresh line if the whole word can't fit on the current one.
        if (col > 0 && (col + 1 + wlen) > width) {
            strcpy(lines[lineCount], line);
            lineCount++;
            line[0] = '\0';
            col = 0;
            if (lineCount >= maxLines) {
                break;
            }
        }

        // Place the word, splitting a word wider than the line across lines
        // (no characters lost).
        const char* wsrc = wstart;
        size_t remaining = wlen;
        while (remaining > 0 && lineCount < maxLines) {
            if (col > 0) {
                line[col++] = ' '; // separator before a word starting mid-line
                line[col] = '\0';
            }
            size_t avail = width - col;
            size_t chunk = remaining < avail ? remaining : avail;
            for (size_t i = 0; i < chunk; i++) {
                line[col++] = sanitizeChar(wsrc[i]);
            }
            line[col] = '\0';
            wsrc += chunk;
            remaining -= chunk;

            if (remaining > 0) {
                // Word continues on the next line (no leading separator).
                strcpy(lines[lineCount], line);
                lineCount++;
                line[0] = '\0';
                col = 0;
            }
        }
    }

    if (col > 0 && lineCount < maxLines) {
        strcpy(lines[lineCount], line);
        lineCount++;
    }

    if (lineCount == 0) {
        strcpy(lines[0], "Sem descricao.");
        return 1;
    }
    return lineCount;
}

static const char* const MODEL_NAMES[4] = {
    "Xbox One FAT",
    "Xbox One S",
    "Xbox One X",
    "Xbox Series",
};

static const char* const MODEL_ABBREV[4] = {
    "FAT", "ONS", "ONX", "SER",
};

const char* getModelName(uint8_t index) {
    return MODEL_NAMES[index & 3u];
}

const char* getModelAbbrev(uint8_t index) {
    return MODEL_ABBREV[index & 3u];
}

// Copy up to 20 chars from `src` into `line`, space-padding to 20 and
// NUL-terminating at index 20.
static void fillLine(char line[21], const char* src) {
    uint8_t i = 0;
    while (src[i] != '\0' && i < 20) {
        line[i] = src[i];
        i++;
    }
    while (i < 20) {
        line[i] = ' ';
        i++;
    }
    line[20] = '\0';
}

// Copy up to 19 chars into `line`, space-padding to 19; column 20 (index 19)
// defaults to a space and is left for the caller to override with '^'/'v'.
static void fillText19(char line[21], const char* src) {
    uint8_t i = 0;
    while (src[i] != '\0' && i < 19) {
        line[i] = src[i];
        i++;
    }
    while (i < 19) {
        line[i] = ' ';
        i++;
    }
    line[19] = ' ';
    line[20] = '\0';
}

void buildBootFrame(char frame[4][21], const char* fwVersion, uint16_t codeCount,
                    bool csvError, uint8_t modelIndex) {
    char tmp[64];

    snprintf(tmp, sizeof(tmp), "%-11.11s %8.8s", APP_NAME, fwVersion);
    fillLine(frame[0], tmp);

    if (csvError) {
        fillLine(frame[1], "Base: ERRO CSV");
    } else {
        snprintf(tmp, sizeof(tmp), "Base: %u codigos", (unsigned int)codeCount);
        fillLine(frame[1], tmp);
    }

    snprintf(tmp, sizeof(tmp), "< %-16.16s >", getModelName(modelIndex));
    fillLine(frame[2], tmp);

    fillLine(frame[3], "[T1] Iniciar Monitor");
}

void buildWaitingFrame(char frame[4][21], uint8_t modelIndex) {
    char tmp[64];

    snprintf(tmp, sizeof(tmp), "%-17.17s%3.3s", "MONITOR ATIVO", getModelAbbrev(modelIndex));
    fillLine(frame[0], tmp);
    fillLine(frame[1], "Aguardando dados do");
    fillLine(frame[2], "barramento...");
    fillLine(frame[3], "[T1] Alterar placa");
}

// Shared L0 for the monitor screens: "<flavor> <code> [pos/total]"; a code with
// more than 8 hex digits drops the zero-padding and the [pos/total] suffix.
static void fillMonitorL0(char line[21], const char* flavor, uint64_t code,
                          uint16_t pos, uint16_t total) {
    char tmp[64];
    char fullCode[17];

    snprintf(fullCode, sizeof(fullCode), "%llX", (unsigned long long)code);
    if (strlen(fullCode) > 8) {
        snprintf(tmp, sizeof(tmp), "%-3.3s %s", flavor, fullCode);
    } else {
        char codeStr[17];
        formatCode(code, codeStr, 8);
        snprintf(tmp, sizeof(tmp), "%-3.3s %s [%02u/%02u]", flavor, codeStr,
                 (unsigned int)pos, (unsigned int)total);
    }
    fillLine(line, tmp);
}

void buildMonitorKnownFrame(char frame[4][21], const char* flavor, uint64_t code,
                            uint16_t pos, uint16_t total,
                            const char* type, const char* name, const char* modelAbbrev) {
    char tmp[64];

    fillMonitorL0(frame[0], flavor, code, pos, total);

    snprintf(tmp, sizeof(tmp), "TIPO: %-10.10s %-3.3s", type, modelAbbrev);
    fillLine(frame[1], tmp);

    snprintf(tmp, sizeof(tmp), "NOME: %-14.14s", name);
    fillLine(frame[2], tmp);

    fillLine(frame[3], "[T1] Ver Descricao");
}

void buildMonitorUnknownFrame(char frame[4][21], const char* flavor, uint64_t code,
                              uint16_t pos, uint16_t total) {
    fillMonitorL0(frame[0], flavor, code, pos, total);

    fillLine(frame[1], "TIPO: DESCONHECIDO");
    fillLine(frame[2], "NOME: NAO MAPEADO");
    fillLine(frame[3], "[T1] Sem descricao");
}

void buildDescriptionFrame(char frame[4][21], const char* flavor, uint64_t code,
                           const char lines[][20], uint8_t totalLines, uint8_t scrollTop) {
    char tmp[64];
    char fullCode[17];

    snprintf(fullCode, sizeof(fullCode), "%llX", (unsigned long long)code);
    if (strlen(fullCode) > 8) {
        snprintf(tmp, sizeof(tmp), "%-3.3s %s", flavor, fullCode);
    } else {
        char codeStr[17];
        formatCode(code, codeStr, 8);
        snprintf(tmp, sizeof(tmp), "%-3.3s %s [T1]<-", flavor, codeStr);
    }
    fillLine(frame[0], tmp);

    for (uint8_t i = 0; i < 3; i++) {
        uint8_t idx = scrollTop + i;
        if (idx < totalLines) {
            fillText19(frame[1 + i], lines[idx]);
        } else {
            fillText19(frame[1 + i], "");
        }
    }

    if (scrollTop > 0) {
        frame[1][19] = '^';
    }
    if (scrollTop + 3 < totalLines) {
        frame[3][19] = 'v';
    }
}

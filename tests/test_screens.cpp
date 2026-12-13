// Host-side unit test for lcd_screens. Compile with plain g++, no PlatformIO:
//   g++ -std=c++11 -Wall -Wextra -I../src ../src/lcd_screens.cpp test_screens.cpp -o test_screens
#include <stdio.h>
#include <stdint.h>

#include "../src/lcd_screens.h"

static void printRuler(void) {
    printf("         1         2\n");
    printf("12345678901234567890\n");
}

static void printFrame(const char* title, char frame[4][21]) {
    printf("\n%s\n", title);
    printRuler();
    for (int r = 0; r < 4; r++) {
        printf("%s|\n", frame[r]);
    }
}

int main(void) {
    char frame[4][21];

    printf("=== lcd_screens unit tests ===\n");

    // 1. BOOT, normal
    buildBootFrame(frame, "v0.3.0", 12345, false, 0);
    printFrame("1. BOOT (model 0, 12345 codes)", frame);

    // 2. BOOT, CSV error
    buildBootFrame(frame, "v0.3.0", 0, true, 2);
    printFrame("2. BOOT (CSV error, model 2)", frame);

    // 3. WAITING
    buildWaitingFrame(frame, 1);
    printFrame("3. WAITING (model 1)", frame);

    // 4. MONITOR known, short code
    buildMonitorKnownFrame(frame, "CPU", 0x0000AAAAULL, 3, 12, "Power", "Reset", "FAT");
    printFrame("4. MONITOR known, short code", frame);

    // 5. MONITOR known, 16-digit code
    buildMonitorKnownFrame(frame, "SMC", 0x123456789ABCDEF0ULL, 1, 5, "Bridge", "SomeName", "ONX");
    printFrame("5. MONITOR known, 16-digit code", frame);

    // 6. MONITOR unknown
    buildMonitorUnknownFrame(frame, "OS", 0x0000BEEFULL, 2, 9);
    printFrame("6. MONITOR unknown", frame);

    // 7/8. DESCRIPTION with wrapped long text, two scroll positions
    {
        char lines[32][20];
        const char* desc = "Erro de inicializacao do processador durante o boot do sistema.";
        uint8_t n = wrapText(desc, 19, lines, 32);
        printf("\n[wrapText] '%s' -> %u lines\n", desc, (unsigned)n);

        buildDescriptionFrame(frame, "CPU", 0x0000AAAAULL, lines, n, 0);
        printFrame("7. DESC short code, scrollTop=0", frame);

        buildDescriptionFrame(frame, "CPU", 0x0000AAAAULL, lines, n, 2);
        printFrame("8. DESC short code, scrollTop=2", frame);
    }

    // 9. DESCRIPTION with a word longer than 19 letters
    {
        char lines[32][20];
        const char* desc = "Palavra supercalifragilisticexpialidocious muito longa aqui.";
        uint8_t n = wrapText(desc, 19, lines, 32);
        printf("\n[wrapText] word>19 letters -> %u lines\n", (unsigned)n);
        for (uint8_t i = 0; i < n; i++) {
            printf("  line %u: '%s'\n", (unsigned)i, lines[i]);
        }
        buildDescriptionFrame(frame, "SP", 0x00000001ULL, lines, n, 0);
        printFrame("9. DESC word>19 letters split", frame);
    }

    // 10. DESCRIPTION, empty description
    {
        char lines[32][20];
        const char* desc = "";
        uint8_t n = wrapText(desc, 19, lines, 32);
        buildDescriptionFrame(frame, "SMC", 0x0000AAAAULL, lines, n, 0);
        printFrame("10. DESC empty -> 'Sem descricao.'", frame);
    }

    // 11. formatCode direct checks
    {
        char out[17];
        formatCode(0x0000AAAAULL, out, 8);
        printf("\n[formatCode] 0x0000AAAA min=8  -> '%s'\n", out);
        formatCode(0x123456789ABCDEF0ULL, out, 8);
        printf("[formatCode] 16 digits   min=8  -> '%s'\n", out);
        formatCode(0x1ULL, out, 4);
        printf("[formatCode] 0x1         min=4  -> '%s'\n", out);
    }

    // 12. wrapText: a single 45-letter word (split across lines, none lost)
    {
        char lines[32][20];
        const char* desc = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRS";
        uint8_t n = wrapText(desc, 19, lines, 32);
        printf("\n[wrapText] 45-letter word -> %u lines\n", (unsigned)n);
        for (uint8_t i = 0; i < n; i++) {
            printf("  line %u: '%s'\n", (unsigned)i, lines[i]);
        }
    }

    // 13. wrapText: a long word in the middle of normal text
    {
        char lines[32][20];
        const char* desc = "inicio supercalifragilisticexpialidocious meio e fim";
        uint8_t n = wrapText(desc, 19, lines, 32);
        printf("\n[wrapText] long word mid-text -> %u lines\n", (unsigned)n);
        for (uint8_t i = 0; i < n; i++) {
            printf("  line %u: '%s'\n", (unsigned)i, lines[i]);
        }
    }

    return 0;
}

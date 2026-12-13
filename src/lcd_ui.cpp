#include "lcd_ui.h"

#include <Arduino.h>
#include <Wire.h>

#include "error_db.h"
#include "lcd_screens.h"
#include "platform.h"

// ============================================================================
// Minimal HD44780 (20x4) driver over a PCF8574 backpack on Wire1.
//
// The hd44780 library's hd44780_I2Cexp i/o class hardcodes the global `Wire`
// object (ioinit() calls Wire.begin() and every transfer uses Wire.*), so it
// cannot drive a backpack on Wire1. The Xbox MAX6958 emulation owns Wire
// (I2C0) on core 1, so the LCD must live on Wire1 (I2C1). Hence this small
// 4-bit, write-only (RW grounded) driver.
//
// Pin mapping (standard YwRobot/DFRobot/SainSmart "LCM1602"-style backpack):
//   P0 = RS, P1 = RW (tied low), P2 = EN, P3 = backlight, P4..P7 = D4..D7
// ============================================================================

#define LCD_RS 0x01
#define LCD_RW 0x02
#define LCD_EN 0x04
#define LCD_BL 0x08
#define LCD_DATA_SHIFT 4 // D4..D7 on bits 4..7

static const uint8_t LCD_ROW_OFFSET[4] = {0x00, 0x40, 0x14, 0x54};

static uint8_t s_lcdAddr = 0;

static void lcdWriteNibble(uint8_t nibble, uint8_t rs) {
    if (s_lcdAddr == 0) {
        return;
    }
    uint8_t port = LCD_BL | (rs ? LCD_RS : 0) | ((nibble & 0x0F) << LCD_DATA_SHIFT);
    Wire1.beginTransmission(s_lcdAddr);
    Wire1.write(port | LCD_EN); // EN high
    Wire1.write(port);          // EN low (latch)
    Wire1.endTransmission();
    delayMicroseconds(50);
}

static void lcdWriteByte(uint8_t value, uint8_t rs) {
    lcdWriteNibble(value >> 4, rs);
    lcdWriteNibble(value & 0x0F, rs);
}

static void lcdCommand(uint8_t cmd) {
    lcdWriteByte(cmd, 0);
    if (cmd == 0x01 || cmd == 0x02) {
        delayMicroseconds(2000); // clear/home need ~1.5ms
    }
}

static void lcdSetCursor(uint8_t row, uint8_t col) {
    lcdCommand(0x80 | (LCD_ROW_OFFSET[row] + col));
}

// Scan Wire1 for the backpack (0x20..0x27 and 0x38..0x3f, like the hd44780
// library's LocateDevice), retrying a few times. Returns 0 if none answers.
static uint8_t lcdFindAddress() {
    for (uint8_t attempt = 0; attempt < 3; attempt++) {
        for (uint8_t a = 0x20; a <= 0x27; a++) {
            Wire1.beginTransmission(a);
            if (Wire1.endTransmission() == 0) {
                Serial.printf("LCD found at 0x%02X\r\n", a);
                return a;
            }
        }
        for (uint8_t a = 0x38; a <= 0x3F; a++) {
            Wire1.beginTransmission(a);
            if (Wire1.endTransmission() == 0) {
                Serial.printf("LCD found at 0x%02X\r\n", a);
                return a;
            }
        }
        if (attempt < 2) {
            delay(100);
        }
    }
    Serial.println("LCD not found (check SDA/SCL pull-ups to 3V3)");
    return 0;
}

static void lcdInit() {
    if (s_lcdAddr == 0) {
        return; // no LCD; driver stays idle, the UI keeps running
    }
    // Force a known expander state, then wait for the LCD to power up.
    Wire1.beginTransmission(s_lcdAddr);
    Wire1.write((uint8_t)0x00);
    Wire1.endTransmission();
    delay(50);

    // Sync into 8-bit mode, then switch to 4-bit mode.
    lcdWriteNibble(0x03, 0);
    delayMicroseconds(4500);
    lcdWriteNibble(0x03, 0);
    delayMicroseconds(150);
    lcdWriteNibble(0x03, 0);
    delayMicroseconds(150);
    lcdWriteNibble(0x02, 0);
    delayMicroseconds(150);

    lcdCommand(0x28); // function set: 4-bit, 2 lines, 5x8 dots
    lcdCommand(0x08); // display off
    lcdCommand(0x01); // clear
    lcdCommand(0x06); // entry mode: increment, no shift
    lcdCommand(0x0C); // display on, cursor off, blink off
}

// Write only the rows that differ from the previous frame.
static char s_prevFrame[4][21];
static bool s_frameValid = false;
static uint32_t s_lastFrameWrite = 0;

static void lcdWriteFrameDiff(const char frame[4][21]) {
    for (uint8_t r = 0; r < 4; r++) {
        if (!s_frameValid || memcmp(frame[r], s_prevFrame[r], 20) != 0) {
            lcdSetCursor(r, 0);
            for (uint8_t c = 0; c < 20; c++) {
                lcdWriteByte((uint8_t)frame[r][c], 1);
            }
            memcpy(s_prevFrame[r], frame[r], 20);
        }
    }
    s_frameValid = true;
    s_lastFrameWrite = millis();
}

// ============================================================================
// Buttons
// ============================================================================

#define BTN_DEBOUNCE_MS 40
#define BTN_REPEAT_MS 180

typedef struct {
    bool t1;
    bool t2;
    bool t3;
} Buttons;

static uint8_t s_btnPrevRaw[3] = {HIGH, HIGH, HIGH};
static uint32_t s_btnStableSince[3] = {0, 0, 0};
static uint8_t s_btnStable[3] = {HIGH, HIGH, HIGH};
static uint8_t s_t1PrevStable = HIGH;
static uint32_t s_t2LastFire = 0;
static uint32_t s_t3LastFire = 0;

static void buttonsBegin() {
    pinMode(PIN_BTN_1, INPUT_PULLUP);
    pinMode(PIN_BTN_2, INPUT_PULLUP);
    pinMode(PIN_BTN_3, INPUT_PULLUP);
    // PIN_BTN_4 reserved, unused
}

static Buttons pollButtons() {
    Buttons b = {false, false, false};
    const uint8_t pins[3] = {PIN_BTN_1, PIN_BTN_2, PIN_BTN_3};

    for (uint8_t i = 0; i < 3; i++) {
        uint8_t raw = digitalRead(pins[i]);
        if (raw != s_btnPrevRaw[i]) {
            s_btnPrevRaw[i] = raw;
            s_btnStableSince[i] = millis();
        }
        if (millis() - s_btnStableSince[i] >= BTN_DEBOUNCE_MS) {
            s_btnStable[i] = raw;
        }
    }

    // T1: fire once on the (debounced) falling edge.
    if (s_btnStable[0] == LOW && s_t1PrevStable == HIGH) {
        b.t1 = true;
    }
    s_t1PrevStable = s_btnStable[0];

    // T2/T3: repeat while held, without delay().
    if (s_btnStable[1] == LOW && (millis() - s_t2LastFire) >= BTN_REPEAT_MS) {
        b.t2 = true;
        s_t2LastFire = millis();
    }
    if (s_btnStable[2] == LOW && (millis() - s_t3LastFire) >= BTN_REPEAT_MS) {
        b.t3 = true;
        s_t3LastFire = millis();
    }

    return b;
}

// ============================================================================
// UI state
// ============================================================================

enum UiState {
    UI_BOOT,
    UI_MONITOR,
    UI_DESC,
};

#define UI_HISTORY_SIZE 32
#define LCD_MAX_DESC_LINES 32

static const char* s_fwVersion = "";
static UiState s_state = UI_BOOT;
static uint8_t s_model = 0;

// Circular POST-code history.
static SegmentData s_history[UI_HISTORY_SIZE];
static uint8_t s_head = 0;       // next write position
static uint8_t s_count = 0;      // valid entries (0..UI_HISTORY_SIZE)
static uint8_t s_viewOffset = 0; // 0 = newest, s_count-1 = oldest

// Description screen state.
static uint64_t s_descCode = 0;
static CodeFlavor s_descFlavor = CODE_FLAVOR_CPU;
static char s_descLines[LCD_MAX_DESC_LINES][20];
static uint8_t s_descLineCount = 0;
static uint8_t s_descScrollTop = 0;

static bool s_dirty = false;

// Lookup cache: avoids re-reading the CSV when the key (flavor, code, model)
// is unchanged. `valid` means the entry holds a resolved result; `found` says
// whether that resolution was a hit (vs. an unknown code).
typedef struct {
    CodeFlavor flavor;
    uint64_t code;
    uint8_t model;
    ErrorInfo info;
    bool valid;
    bool found;
} LookupCache;

static LookupCache s_cache;

static bool lookupCached(CodeFlavor flavor, uint64_t code, uint8_t model, const ErrorInfo** out) {
    if (s_cache.valid && s_cache.flavor == flavor && s_cache.code == code && s_cache.model == model) {
        if (s_cache.found) {
            *out = &s_cache.info;
            return true;
        }
        return false;
    }

    s_cache.valid = true;
    s_cache.found = false;
    s_cache.flavor = flavor;
    s_cache.code = code;
    s_cache.model = model;
    if (lookupError(flavor, code, model, s_cache.info)) {
        s_cache.found = true;
        *out = &s_cache.info;
        return true;
    }
    return false;
}

static SegmentData* getHistoryEntry(uint8_t offset) {
    // UI_HISTORY_SIZE is 32 (power of two): the & masks the wrap cleanly.
    uint8_t idx = (s_head - 1 - offset) & (UI_HISTORY_SIZE - 1);
    return &s_history[idx];
}

void lcdUiBegin(const char* fwVersion) {
    s_fwVersion = fwVersion ? fwVersion : "";

    // Load the error DB first so the BOOT screen can show the code count.
    errorDbBegin();

    Wire1.setSDA(PIN_SDA_DISP);
    Wire1.setSCL(PIN_SCL_DISP);
    Wire1.begin();
    Wire1.setClock(100000);

    s_lcdAddr = lcdFindAddress();
    lcdInit();

    buttonsBegin();

    s_state = UI_BOOT;
    s_dirty = true;
}

void lcdUiPush(const SegmentData& segData) {
    s_history[s_head] = segData;
    s_head = (s_head + 1) & (UI_HISTORY_SIZE - 1);
    if (s_count < UI_HISTORY_SIZE) {
        s_count++;
    }

    if (s_state == UI_BOOT) {
        // A code arriving while on BOOT jumps straight into the monitor.
        s_state = UI_MONITOR;
        s_viewOffset = 0;
    } else if (s_state == UI_DESC || s_viewOffset > 0) {
        // Keep pointing at the same code; it just shifted one slot older.
        if (s_viewOffset < s_count - 1) {
            s_viewOffset++;
        }
    } else {
        // UI_MONITOR showing the newest: keep following the newest.
        s_viewOffset = 0;
    }

    s_dirty = true;
}

static void handleBoot(const Buttons& b) {
    if (b.t2) {
        s_model = (s_model + 3) & 3; // previous model (circular)
        s_cache.valid = false;
        s_dirty = true;
    }
    if (b.t3) {
        s_model = (s_model + 1) & 3; // next model (circular)
        s_cache.valid = false;
        s_dirty = true;
    }
    if (b.t1) {
        s_state = UI_MONITOR;
        s_viewOffset = 0;
        s_dirty = true;
    }
}

static void handleMonitor(const Buttons& b) {
    if (s_count == 0) {
        // No history yet: T1 goes back to BOOT.
        if (b.t1) {
            s_state = UI_BOOT;
            s_dirty = true;
        }
        return;
    }

    if (b.t2 && s_viewOffset < s_count - 1) {
        s_viewOffset++; // older
        s_dirty = true;
    }
    if (b.t3 && s_viewOffset > 0) {
        s_viewOffset--; // newer
        s_dirty = true;
    }
    if (b.t1) {
        SegmentData* e = getHistoryEntry(s_viewOffset);
        const ErrorInfo* info = NULL;
        if (lookupCached(e->flavor, e->code, s_model, &info)) {
            s_descCode = e->code;
            s_descFlavor = e->flavor;
            s_descLineCount = wrapText(info->desc, LCD_DESC_COLS, s_descLines, LCD_MAX_DESC_LINES);
            s_descScrollTop = 0;
            s_state = UI_DESC;
            s_dirty = true;
        }
        // unknown code: T1 does nothing
    }
}

static void handleDesc(const Buttons& b) {
    if (b.t1) {
        s_state = UI_MONITOR;
        s_dirty = true;
        return;
    }
    if (b.t2 && s_descScrollTop > 0) {
        s_descScrollTop--; // scroll up
        s_dirty = true;
    }
    if (b.t3 && s_descScrollTop + 3 < s_descLineCount) {
        s_descScrollTop++; // scroll down
        s_dirty = true;
    }
}

static void renderMonitor(char frame[4][21]) {
    if (s_count == 0) {
        buildWaitingFrame(frame, s_model);
        return;
    }

    SegmentData* e = getHistoryEntry(s_viewOffset);
    uint16_t pos = s_viewOffset + 1;
    uint16_t total = s_count;

    const ErrorInfo* info = NULL;
    if (lookupCached(e->flavor, e->code, s_model, &info)) {
        buildMonitorKnownFrame(frame, getStringForCodeFlavor(e->flavor), e->code,
                               pos, total, info->type, info->name, getModelAbbrev(s_model));
    } else {
        buildMonitorUnknownFrame(frame, getStringForCodeFlavor(e->flavor), e->code, pos, total);
    }
}

static void renderFrame() {
    char frame[4][21];
    switch (s_state) {
        case UI_BOOT:
            buildBootFrame(frame, s_fwVersion, errorDbCount(), errorDbFailed(), s_model);
            break;
        case UI_MONITOR:
            renderMonitor(frame);
            break;
        case UI_DESC:
            buildDescriptionFrame(frame, getStringForCodeFlavor(s_descFlavor), s_descCode,
                                  s_descLines, s_descLineCount, s_descScrollTop);
            break;
    }
    lcdWriteFrameDiff(frame);
}

void lcdUiPoll() {
    Buttons b = pollButtons();

    switch (s_state) {
        case UI_BOOT:
            handleBoot(b);
            break;
        case UI_MONITOR:
            handleMonitor(b);
            break;
        case UI_DESC:
            handleDesc(b);
            break;
    }

    // Force a full rewrite after 5s of inactivity to recover from LCD
    // corruption or loss of sync.
    if (!s_dirty && (millis() - s_lastFrameWrite) >= 5000) {
        s_frameValid = false;
        s_dirty = true;
    }

    if (s_dirty) {
        renderFrame();
        s_dirty = false;
    }
}

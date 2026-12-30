#pragma once
#include <MultiControl.h>
#include <atomic>
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "This sProto pin map requires an ESP32-S3."
#endif
// Use the standalone MIDI16 UART parser without starting M16's audio driver.
#define IS_ESP32() 1
#define IS_ESP8266() 0
#define IS_RP2040() 0
#include <MIDI16.h>
#undef IS_ESP32
#undef IS_ESP8266
#undef IS_RP2040

namespace SProto {
MIDI16 midi(42, 47);
MultiControl pots[] = {{5, 1}, {6, 1}, {7, 1}};
MultiControl button(8, 2);
MultiControl pads[] = {{1, 0}, {2, 0}, {3, 0}, {4, 0}};
constexpr uint8_t pitches[] = {60, 62, 64, 67};
constexpr uint8_t velocity = 100;
constexpr uint8_t brightness = 32;
constexpr int encoderStep = 32; // 10-bit ADC counts per detent
constexpr uint32_t clickWindow = 320;
constexpr uint32_t holdToggleMs = 800; // Confirm on release so a late Shift turn wins.
const char* names[] = {"knob1", "knob2", "knob3", "knob4", "enc", "vol"};
int values[] = {0, 0, 0, 512, 0, 512};
int previous[3] = {};
bool pickup[6] = {};
bool shifted = false;
bool latched = false;
bool pressed = false;
bool turned = false;
int origin[3] = {};
int encoderAnchor = 0;
std::atomic<int> patchLed{0};
bool clickFlash = false;
uint32_t flashStart = 0;

// Each bit represents one MIDI channel. Only released keys are deferred.
bool holdEnabled = false;
uint16_t sustained[128] = {};
bool releasing = false;

bool releaseNote(uint8_t channel, uint8_t pitch) {
    if (!Pd.sendMidi(0x80 | channel, pitch, 0)) return false;
    sustained[pitch] &= ~(1u << channel);
    return true;
}

bool sendEvent(uint8_t status, uint8_t pitch, uint8_t value) {
    uint8_t type = status & 0xf0;
    if (type != 0x80 && type != 0x90) return Pd.sendMidi(status, pitch, value);
    if (pitch >= 128) return false;
    uint8_t channel = status & 15;
    uint16_t mask = 1u << channel;
    if (type == 0x80 || value == 0) {
        if (holdEnabled) {
            sustained[pitch] |= mask;
            return true;
        }
    } else if (sustained[pitch] & mask) {
        // End the sustained voice before retriggering the same key.
        if (!releaseNote(channel, pitch)) return false;
    }
    return Pd.sendMidi(status, pitch, value);
}

void releaseSustained() {
    // Leave unqueued releases pending if the audio task has a full queue.
    for (int pitch = 0; pitch < 128; ++pitch) {
        if (!sustained[pitch]) continue;
        for (int ch = 0; ch < 16; ++ch) {
            if ((sustained[pitch] & (1u << ch)) && !releaseNote(ch, pitch)) return;
        }
    }
    releasing = false;
}

void updateLed(uint32_t now) {
    static int last = -1;
    if (clickFlash && now - flashStart >= 85) clickFlash = false;
    // Keep the latest patch color underneath button and mode indications.
    int index = patchLed.load();
    if (shifted && holdEnabled) index = 4; // cyan
    else if (shifted) index = 5;           // blue
    else if (holdEnabled) index = 3;       // green
    if (clickFlash) index = 7;             // white
    if (index == last) return;
    last = index;
    // Organelle codes: off, red, yellow, green, cyan, blue, magenta, white.
    constexpr uint8_t masks[] = {0, 4, 6, 2, 3, 1, 5, 7};
    uint8_t mask = masks[index & 7];
    rgbLedWrite(48, mask & 4 ? brightness : 0, mask & 2 ? brightness : 0,
                mask & 1 ? brightness : 0);
}

std::atomic<int> leftLevel{0}, rightLevel{0};

void begin() {
    midi.setMidiThruMode(MIDI_THRU_OFF);
    // MIDI16 installs the UART lazily. Reserve its internal buffers and
    // locks before Pd loads the graph. Ignore input during calibration.
    (void)midi.read();
    for (auto& pad : pads) {
        pad.setRetriggerThreshold(0);
        pad.calibrateTouch(50);
    }
    Pd.onFloat([](const char* source, float value) {
        if (!strcmp(source, "led")) patchLed.store((int)value & 7);
        else if (!strcmp(source, "espd-meter-L")) leftLevel.store((int)value);
        else if (!strcmp(source, "espd-meter-R")) rightLevel.store((int)value);
    });
    Pd.subscribe("espd-meter-L");
    Pd.subscribe("espd-meter-R");
    Pd.subscribe("led"); // Catch loadbang before the first loop iteration.
}

void setValue(int slot, int value) {
    values[slot] = value;
    Pd.sendFloat(names[slot], value / 1023.0f);
}

void sendInitialValues() {
    for (int pass = 0; pass < 24; ++pass) {
        for (int i = 0; i < 3; ++i) {
            int v = pots[i].readPot();
            if (v >= 0) previous[i] = v;
        }
        delay(1);
    }
    for (int i = 0; i < 3; ++i) setValue(i, previous[i]);
    setValue(3, values[3]);
    setValue(5, values[5]);
    Pd.sendFloat("hold", 0);
}

void readButton(uint32_t now) {
    static uint32_t downAt, releasedAt, pulseAt;
    static bool waiting, pulse;
    bool down = button.isPressed();
    if (pulse && now - pulseAt >= 40) {
        Pd.sendFloat("encbut", 0);
        pulse = false;
    }
    if (waiting && !pressed && now - releasedAt >= clickWindow) {
        Pd.sendFloat("encbut", 1);
        pulseAt = now;
        pulse = true;
        waiting = false;
    }
    if (down && !pressed) {
        clickFlash = true;
        flashStart = now;
        downAt = now;
        turned = false;
        for (int i = 0; i < 3; ++i) origin[i] = previous[i];
    }
    if (!down && pressed) {
        if (!turned && now - downAt >= holdToggleMs) {
            waiting = false;
            holdEnabled = !holdEnabled;
            releasing = !holdEnabled;
            Pd.sendFloat("hold", holdEnabled ? 1 : 0);
            Serial.println(holdEnabled ? "Hold on" : "Hold off");
        } else if (turned || now - downAt >= clickWindow) {
            waiting = false;
        } else if (waiting) {
            latched = !latched;
            waiting = false;
            Serial.println(latched ? "Shift on" : "Shift off");
        } else {
            releasedAt = now;
            waiting = true;
        }
    }
    pressed = down;
    if (shifted != (pressed || latched)) {
        shifted = pressed || latched;
        encoderAnchor = previous[1];
        for (int i = 0; i < 3; ++i) pickup[i + (shifted ? 3 : 0)] = true;
    }
}

void readPot(int i) {
    int next = pots[i].readPot();
    if (next < 0) return;
    int last = previous[i];
    if (pressed && abs(next - origin[i]) >= 12) turned = true;
    previous[i] = next;
    if (shifted && i == 1) {
        // Discard the initial absolute position. Limit bursts after a fast sweep.
        for (int n = 0; n < 4 && abs(next - encoderAnchor) >= encoderStep; ++n) {
            bool right = next > encoderAnchor;
            encoderAnchor += right ? encoderStep : -encoderStep;
            Pd.sendFloat("enc", right ? 1 : 0);
        }
        return;
    }
    int slot = i + (shifted ? 3 : 0);
    int target = values[slot];
    if (pickup[slot]) {
        if (abs(next - target) > 12 && (next < target) == (last < target)) return;
        pickup[slot] = false;
    }
    if (abs(next - target) >= 4 || (next != target && (next == 0 || next >= 1022)))
        setValue(slot, next);
}

void readMidi() {
    // Keep an event for retry if the audio queue filled during a MIDI burst.
    static uint8_t pending[3] = {};
    if (pending[0]) {
        if (!sendEvent(pending[0], pending[1], pending[2])) return;
        pending[0] = 0;
    }
    for (int n = 0; n < 12; ++n) {
        uint8_t type = midi.read();
        if (!type) break;
        if (type >= 0xf8) {
            Pd.sendMidi(type);
            continue;
        }
        if (type >= 0xf0) continue;
        uint8_t a = midi.getData1(), b = midi.getData2();
        uint8_t status = type | midi.getChannel();
        if (type != MIDI16::controlChange) {
            if (!sendEvent(status, a, b)) {
                pending[0] = status;
                pending[1] = a;
                pending[2] = b;
                return;
            }
            continue;
        }
        Pd.sendMidi(status, a, b);
        if (a >= 21 && a <= 24) {
            setValue(a - 21, b * 1023 / 127);
            pickup[a - 21] = true;
        } else if (a == 25) Pd.sendFloat("aux", b >= 64);
        else if (a == 26) Pd.sendFloat("exp", b / 127.0f);
        else if (a == 64) Pd.sendFloat("fs", b >= 64);
    }
}

void poll() {
    static bool active[4] = {};
    static uint32_t lastPoll;
    readMidi();
    uint32_t now = millis();
    if (now - lastPoll < 3) return;
    lastPoll = now;
    readButton(now);
    updateLed(now);
    if (releasing) releaseSustained();
    for (int i = 0; i < 3; ++i) readPot(i);
    for (int i = 0; i < 4; ++i) {
        bool down = pads[i].isTouched();
        if (down != active[i] && sendEvent(0x90, pitches[i], down ? velocity : 0)) {
            active[i] = down;
            Serial.printf("Pad %d %s: MIDI %d velocity %d\n", i + 1,
                          down ? "on" : "off", pitches[i], down ? velocity : 0);
        }
    }
}
} // namespace SProto

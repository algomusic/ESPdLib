// AutoOrganelleTemplate plays the exported data/main.pd from OrganelleSProto directly on the sProto.
// Requires the ESPdLib build hook, MultiControl and MIDI16.h from M16.
// Leave pads untouched during calibration. Pads play C, D, E and G.
// A/B/C control Organelle dial A, dial B and dial C. Shift-A adjusts Organelle dial D.
// Shift-B adjusts Organelle encoder, Shift-C adjusts volume. Button click is Organelle encoder click.
// Long-Hold button for Organelle note 'hold' simulation.

#include <ESPdLib.h>
#include <ESPdLibCodecs.h>
#include "ESPdAuto.h"
#include "sProtoControls.h"

constexpr bool USE_WAVESHARE_PINOUT = false;
constexpr bool USE_ES8311_CODEC = false;
constexpr bool USE_ES7210_MIC = false;
constexpr bool USE_TCA9555_AMP = false;

constexpr int I2S_BCLK_PIN = USE_WAVESHARE_PINOUT ? 13 : 38;
constexpr int I2S_WS_PIN = USE_WAVESHARE_PINOUT ? 14 : 39;
constexpr int I2S_DOUT_PIN = USE_WAVESHARE_PINOUT ? 16 : 40;
constexpr int I2S_DIN_PIN = USE_WAVESHARE_PINOUT ? 15 : -1;
constexpr int I2S_MCLK_PIN = USE_WAVESHARE_PINOUT ? 12 : -1;
// Leave empty to prefer a new data/main.pd export, then KS-Strings.pd.
// Set to "AnalogStyle.pd" or another exact filename to override selection.
constexpr char PATCH_NAME[] = "";

int selectPatch() {
    const auto& bundle = espd_auto::bundle;
    int fallback = -1;
    for (size_t i = 0; i < bundle.count; ++i) {
        const char* name = bundle.files[i].name;
        if (PATCH_NAME[0]) {
            if (!strcmp(name, PATCH_NAME)) return i;
        } else {
            if (!strcmp(name, "main.pd")) return i;
            if (!strcmp(name, "KS-Strings.pd") || bundle.count == 1) fallback = i;
        }
    }
    return fallback;
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("AutoOrganelleTemplate");
    const int index = selectPatch();
    if (index < 0) {
        Serial.println("Set PATCH_NAME to one of the following files or add data/main.pd");
        for (size_t i = 0; i < espd_auto::bundle.count; ++i)
            Serial.println(espd_auto::bundle.files[i].name);
        while (true) delay(1000);
    }
    const char* patch = espd_auto::bundle.files[index].name;

    ESPdLib::Config config;
    config.embeddedPatches = &espd_auto::bundle;
    config.bclkPin = I2S_BCLK_PIN;
    config.wsPin = I2S_WS_PIN;
    config.doutPin = I2S_DOUT_PIN;
    config.dinPin = I2S_DIN_PIN;
    config.mclkPin = I2S_MCLK_PIN;
    config.sampleRate = (USE_ES8311_CODEC || USE_ES7210_MIC) ? 44100 : espd_auto::sampleRates[index];
    Serial.printf("Selected %s at %d Hz\n", patch, config.sampleRate);
    config.patchLoadPsramMinAllocSize = 0;
    config.patchLoadStack = 32 * 1024;
    config.audioTaskStack = 16384;
    config.audioTaskCore = 0;
    config.audioIdleIntervalMs = 250;
    config.usePSRAM = psramFound();
    config.useES8311Codec = USE_ES8311_CODEC;
    config.useES7210Mic = USE_ES7210_MIC;
    config.useTCA9555Amp = USE_TCA9555_AMP;
    config.i2cSclPin = 10;
    config.i2cSdaPin = 11;
    config.es8311VolumeDb = -9;

    if (!Pd.begin(config)) {
        Serial.println("ESPdLib init failed!");
        while (1) delay(1000);
    }

    SProto::begin();
    for (auto& pot : SProto::pots) pot.readPot();
    Pd.onPrint([](const char* msg) { Serial.printf("[Pd] %s", msg); });

    if (!Pd.openPatch(patch)) {
        Serial.printf("Failed to open %s\n", patch);
        while (1) delay(1000);
    }

    SProto::sendInitialValues();
    Serial.println("Ready. Send t for C4 or ? for levels");
    Pd.printMemoryStats();
}

void loop() {
    SProto::poll();
    // Type t in Serial Monitor to hear a one-second C4 without touching a pad.
    static uint32_t testNoteAt = 0;
    int command = Serial.available() ? Serial.read() : -1;
    if (command == '?' || (testNoteAt && millis() - testNoteAt >= 1000)) {
        Serial.printf("Pd output L/R %d/%d (100 = full scale), CPU %.1f%%, overruns %lu\n",
                      SProto::leftLevel.load(), SProto::rightLevel.load(),
                      Pd.getAverageCpuLoad() * 100, (unsigned long)Pd.getAudioOverruns());
    }
    if (command == 't' && !testNoteAt) {
        if (Pd.sendMidi(0x90, 60, 100)) {
            testNoteAt = millis();
            Serial.println("Audio test: C4 on");
        }
    }
    if (testNoteAt && millis() - testNoteAt >= 1000) {
        if (Pd.sendMidi(0x80, 60, 0)) {
            testNoteAt = 0;
            Serial.println("Audio test: C4 off");
        }
    }
    delay(1);
}

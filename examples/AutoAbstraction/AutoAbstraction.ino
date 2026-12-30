/*
 * AutoAbstraction - ESPdLib firmware patch example
 *
 * With the ESPdLib build hook installed, use Arduino Upload to bundle
 * data/abstraction-demo.pd and data/square.pd. No LittleFS upload is needed.
 *
 * The main patch sends a 440 Hz sine wave through [square]. Pd loads
 * square.pd from the same firmware directory, amplifies the signal and
 * clips it to produce a square-like wave on both channels.
 *
 * Hardware:
 *   - ESP32 board
 *   - I2S DAC (e.g., MAX98357A or PCM5102)
 *   - Optional ES8311 DAC, ES7210 microphones and TCA9555 amplifier, used on
 *     the Waveshare ESP32-S3-AUDIO-Board
 *   - or internal DAC on original ESP32 (set config.useInternalDAC = true)
 */

#include <ESPdLib.h>
#include <ESPdLibCodecs.h>
#include "ESPdAuto.h"

constexpr bool USE_WAVESHARE_PINOUT = false;
constexpr bool USE_ES8311_CODEC = false;
constexpr bool USE_ES7210_MIC = false;
constexpr bool USE_TCA9555_AMP = false;

constexpr int I2S_BCLK_PIN = USE_WAVESHARE_PINOUT ? 13 : 38;
constexpr int I2S_WS_PIN = USE_WAVESHARE_PINOUT ? 14 : 39;
constexpr int I2S_DOUT_PIN = USE_WAVESHARE_PINOUT ? 16 : 40;
constexpr int I2S_DIN_PIN = USE_WAVESHARE_PINOUT ? 15 : -1;
constexpr int I2S_MCLK_PIN = USE_WAVESHARE_PINOUT ? 12 : -1;
constexpr int AUDIO_SAMPLE_RATE = (USE_ES8311_CODEC || USE_ES7210_MIC) ? 44100 : 48000;

void setup() {
    Serial.begin(115200);
    delay(1000);

    ESPdLib::Config config;
    config.embeddedPatches = &espd_auto::bundle;
    config.patchLoadStack = 64 * 1024; // Temporary stack for nested patches
    config.bclkPin = I2S_BCLK_PIN;
    config.wsPin = I2S_WS_PIN;
    config.doutPin = I2S_DOUT_PIN;
    config.dinPin = I2S_DIN_PIN;
    config.mclkPin = I2S_MCLK_PIN;
    config.sampleRate = AUDIO_SAMPLE_RATE;
    config.useES8311Codec = USE_ES8311_CODEC;
    config.useES7210Mic = USE_ES7210_MIC;
    config.useTCA9555Amp = USE_TCA9555_AMP;
    config.i2cSclPin = 10;
    config.i2cSdaPin = 11;
    config.es8311VolumeDb = -9;
    // config.useInternalDAC = true;   // Uncomment to route output to GPIO25 (L) / GPIO26 (R) on OG ESP32

    if (!Pd.begin(config)) {
        Serial.println("ESPdLib init failed!");
        while (1) delay(1000);
    }

    Pd.listPatches();
    Pd.onPrint([](const char* message) { Serial.print(message); });

    // Open only the parent. Pd resolves [square] from the same bundle.
    if (!Pd.patchExists("square.pd")) {
        Serial.println("Missing data/square.pd. Restore the file and upload again.");
        while (true) delay(1000);
    }
    if (!Pd.openPatch("abstraction-demo.pd")) {
        Serial.println("Failed to open abstraction-demo.pd");
        while (true) delay(1000);
    }

    Serial.println("Playing 440 Hz tone shaped by the [square] abstraction");
}

void loop() {
    delay(1000); // do nothing, audio processing is done in the background
}

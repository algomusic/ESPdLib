// ESP32-S3 sProto. Replace contents of data/organelle/ with files from one Organelle patch folder
// containing main.pd and its abstractions.
// Organelle patch will be converted to sProto ESPdLib patch, flashed to ESP32, and saved in ESPdLib-version folder.
// Leave all pads untouched during calibration. Serial Monitor: 115200 baud.
// See Serial Monitor for messages about the patch status.
#include <ESPdLib.h>
#include <SPI.h>
#include <SD.h>
#include "ESPdAuto.h"
#include "sProtoControls.h"

void setup() {
    Serial.begin(115200);
    // Give USB CDC a chance to connect, without requiring a host on stage.
    uint32_t started = millis();
    while (!Serial && millis() - started < 1500) delay(10);
    Serial.println("Organelle on sProto");
    Serial.print(espd_auto::conversionWarnings);
    if (espd_auto::usesSD) {
        Serial.println("Mounting SD card for external patch files");
        Serial.flush();
        // sProto SPI bus: clock, MISO, MOSI, chip select. Never format the card.
        SPI.begin(13, 14, 12, 11);
        if (SD.begin(11, SPI, 10000000, "/sd", 8, false)) {
            Serial.println("SD mounted. Pd assets: /sd/Organelle");
        } else {
            Serial.println("SD unavailable. External files will not load.");
        }
    }
    ESPdLib::Config config;
    config.embeddedPatches = &espd_auto::bundle;
    config.bclkPin = 38;
    config.wsPin = 39;
    config.doutPin = 40;
    // Keep I2C disabled. These are the reserved sProto pins.
    config.i2cSdaPin = 18;
    config.i2cSclPin = 21;
    config.numInputChannels = 0;
    config.numOutputChannels = 2;
    config.patchLoadStack = 32 * 1024;
    config.usePSRAM = psramFound();
    config.psramMinAllocSize = 512;
    // Prefer PSRAM even for tiny Pd allocations while the patch opens.
    config.patchLoadPsramMinAllocSize = 0;
    config.sampleRate = espd_auto::sampleRate;
    config.audioIdleIntervalMs = 250;
    config.audioTaskStack = 16384;
    config.audioTaskCore = 0; // Keep loop() available for touch and MIDI.
    if (!Pd.begin(config)) {
        Serial.println("ESPdLib initialization failed");
        while (true) delay(1000);
    }
    Pd.onPrint([](const char* message) {
        if (strstr(message, "couldn't create") || strstr(message, "connection failed") ||
            strstr(message, "no such object") || strstr(message, "read failed"))
            Serial.print("[Pd warning] ");
        Serial.print(message);
    });
    SProto::begin();
    // Reserve ADC driver resources before Pd allocates its object graph.
    for (auto& pot : SProto::pots) pot.readPot();
    Serial.println("Opening main.pd");
    Serial.flush();
    if (!Pd.openPatch("main.pd")) {
        Serial.println("Could not open converted main.pd");
        while (true) delay(1000);
    }
    Serial.println("Opened main.pd");
    Pd.printMemoryStats();
    SProto::sendInitialValues();
    Serial.println("Ready. Send t for C4 or ? for levels");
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

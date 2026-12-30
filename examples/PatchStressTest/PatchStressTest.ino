// Upload data/ to LittleFS. Regenerate with scripts/generate_stress_patches.py.
// Select one workload at a time. Start small. Overload can reset the board.
#include <ESPdLib.h>

constexpr int PSRAM_THRESHOLD = 128; // Compare 512, 256, 128, 64, 32
constexpr bool ENABLE_PSRAM = true;
constexpr uint32_t PATCH_STACK = 64 * 1024;
static void* current = nullptr;

void setup() {
    Serial.begin(115200);
    ESPdLib::Config config; // Set BCLK, WS and DOUT for your board
    config.patchLoadStack = PATCH_STACK;
    config.usePSRAM = ENABLE_PSRAM;
    config.psramMinAllocSize = PSRAM_THRESHOLD;
    if (!Pd.begin(config)) return;
    Pd.onPrint([](const char* message) { Serial.print(message); });
    Serial.println("Send depth1/2/4/8/16, voices8/16/32/64, dsp8/16/32/64,");
    Serial.println("array1024/4096/16384 or repeat (10 depth2 cycles).");
    Pd.printMemoryStats();
}

void loop() {
    if (!Pd.isRunning() || !Serial.available()) {
        delay(10);
        return;
    }
    String command = Serial.readStringUntil('\n');
    command.trim();
    if (!command.length()) return;
    bool repeat = command == "repeat";
    String name = repeat ? String("depth2.pd") : command + ".pd";
    if (!Pd.patchExists(name.c_str())) {
        Serial.println("Missing patch. Check the command and LittleFS data.");
        return;
    }
    for (int i = 0; i < (repeat ? 10 : 1); ++i) {
        Serial.printf("%s cycle %d, before open\n", name.c_str(), i + 1);
        Pd.printMemoryStats();
        current = Pd.openPatch(name.c_str());
        if (!current) {
            Pd.printMemoryStats();
            return;
        }
        delay(100); // Allow idle task to reclaim the loader stack
        Pd.printMemoryStats();
        Pd.resetAudioStats();
        delay(2000);
        Serial.printf("CPU average %.3f peak %.3f overruns %u drops %u\n",
                      Pd.getAverageCpuLoad(), Pd.getPeakCpuLoad(),
                      (unsigned)Pd.getAudioOverruns(), (unsigned)Pd.getDroppedMessages());
        if (!Pd.closePatch(current)) {
            Serial.println("Close failed. Reset before continuing.");
            while (true) delay(1000);
        }
        current = nullptr;
        delay(100);
        Serial.println("After close");
        Pd.printMemoryStats();
    }
}

#include "vm.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/stat.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

static bool file_exists_raw(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    std::srand((unsigned)std::time(nullptr));

#ifdef __SWITCH__
    romfsInit();

    std::string data_dir = "sdmc:/switch/spoiler_alert";
    if (file_exists_raw("romfs:/data/data.win")) {
        data_dir = "romfs:/data";
    } else if (file_exists_raw("romfs:/data.win")) {
        data_dir = "romfs:";
    }
    std::string save_dir = "sdmc:/switch/spoiler_alert/save";

    Engine engine;
    if (!engine.init(data_dir, save_dir)) {
        // Show clear on-screen error message if data.win is missing
        consoleInit(nullptr);
        std::printf("\n  Spoiler Alert NX\n");
        std::printf("  ERROR: Could not load data.win!\n\n");
        std::printf("  Please copy data.win and *.ogg from your Steam install to:\n");
        std::printf("    sdmc:/switch/spoiler_alert/\n\n");
        std::printf("  Press + (Plus) to exit.\n");
        consoleUpdate(nullptr);

        PadState pad;
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
            svcSleepThread(16'000'000ULL);
        }
        consoleExit(nullptr);
        romfsExit();
        return 1;
    }

    const u64 freq = armGetSystemTickFreq();
    while (appletMainLoop() && engine.running) {
        u64 t0 = armGetSystemTick();
        engine.step_frame();
        if (!engine.running) break;
        engine.render_frame();

        // Pace to room_speed (30 FPS = 33.33ms per frame)
        u64 target_ticks = freq / (u64)(engine.room_speed > 0 ? engine.room_speed : 30);
        u64 elapsed = armGetSystemTick() - t0;
        if (elapsed < target_ticks) {
            u64 sleep_ns = ((target_ticks - elapsed) * 1'000'000'000ULL) / freq;
            svcSleepThread(sleep_ns);
        }
    }

    engine.shutdown();
    romfsExit();
    return 0;
#else
    // Headless verification build (PC / Linux)
    std::string data_dir = (argc > 1) ? argv[1] : ".";
    std::string save_dir = (argc > 2) ? argv[2] : "./save_test";
    Engine engine;
    if (!engine.init(data_dir, save_dir)) {
        std::fprintf(stderr, "Failed to load data.win from %s\n", data_dir.c_str());
        return 1;
    }
    std::printf("Loaded %s (rooms=%zu, objs=%zu, codes=%zu)\n",
        engine.wad.display_name.c_str(), engine.wad.rooms.size(),
        engine.wad.objects.size(), engine.wad.codes.size());
    for (int f = 0; f < 120 && engine.running; f++) {
        engine.step_frame();
        engine.render_frame();
    }
    std::printf("Simulated 120 frames cleanly! Current room=%d (%s), active instances=%zu\n",
        engine.current_room, engine.wad.rooms[engine.current_room].name.c_str(), engine.instances.size());
    engine.shutdown();
    return 0;
#endif
}

#include <windows.h>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <stdexcept>

using u8 = unsigned char;
using u32 = unsigned int;
static_assert(sizeof(void*) == 4, "B420 stack frame needs 32-bit pointers");
static constexpr u32 RadialGestureMode = 1;
static struct { u32 radialGestureEnabled = 1; } RuntimeConfig;
@@ENABLED@@
static int playerObject, otherPlayerObject, managerObject;
static void* localPlayer = &playerObject;
static void* manager = &managerObject;
static u32 gestureCount, lastAsset;
static unsigned checks;

using PtrMethod = void* (*)(void*);
static void* getPlayer(void*) { return localPlayer; }
template<class T> T method(void*, u32) { return reinterpret_cast<T>(&getPlayer); }
template<class T> T engine(u32 address) {
    return reinterpret_cast<T>(address == 0xa08f60 ? reinterpret_cast<u32>(&manager) : address);
}

@@ROW@@
@@MATCH@@
@@COMMAND@@
@@REQUEST@@

static void GestureOnDispatch(const RadialFollowRow* row) {
    if (row->player != reinterpret_cast<u32>(localPlayer)) return;
    if (u32 asset = GestureMessageAsset(row)) {
        lastAsset = asset;
        ++gestureCount;
    }
}

@@DECODE@@

static void RadialFollowRecord(u32 kind, const u8* frame, u32) {
    GestureDispatchRaw(kind, frame);
}

@@ENTRY@@

template<class T> static void put(u8* object, unsigned offset, T value) {
    std::memcpy(object + offset, &value, sizeof(T));
}

struct Frame {
    alignas(void*) u8 args[32] = {};
    alignas(void*) u8 text[28] = {};

    Frame(u32 caller, const char* message, u32 number = 1, u32 channel = 0,
          void* sender = &playerObject) {
        put(args, 4, caller);
        put(args, 8, number);
        put(args, 12, message ? text : nullptr);
        put(args, 16, sender);
        put(args, 20, channel);
        if (!message) return;
        const u32 length = static_cast<u32>(std::strlen(message));
        if (length < 16) std::memcpy(text + 4, message, length + 1);
        else put(text, 4, message);
        put(text, 20, length);
        put(text, 24, length < 16 ? 15u : length);
    }
};

static void check(bool actual, const char* why) {
    ++checks;
    if (!actual) throw std::runtime_error(why);
}

static void runCases() {
    const u32 wheelSpot = 0x7b10f3;
    for (auto message : {"spotted", "infantry_spotted", "tank_spotted", "sniper_spotted",
                         "target_radio_name_exceeds_the_original_gesture_decoder_string_size_limit"}) {
        Frame event(wheelSpot, message);
        u32 before = gestureCount;
        RadialPrimaryEntryRecord(event.args);
        check(gestureCount == before + 1 && lastAsset == 4, "wheel spot signals one pointing gesture");
        GestureDispatchRaw(2, event.args);
        check(gestureCount == before + 1, "native downstream call does not signal a second gesture");
    }

    const u32 before = gestureCount;
    Frame otherPlayer(wheelSpot, "infantry_spotted", 1, 0, &otherPlayerObject);
    RadialPrimaryEntryRecord(otherPlayer.args);
    check(gestureCount == before, "other player's spot is ignored");
    Frame wrongNumber(wheelSpot, "infantry_spotted", 2);
    RadialPrimaryEntryRecord(wrongNumber.args);
    check(gestureCount == before, "unrelated command number is ignored");
    Frame wrongChannel(wheelSpot, "infantry_spotted", 1, 1);
    RadialPrimaryEntryRecord(wrongChannel.args);
    check(gestureCount == before, "unrelated channel is ignored");

    Frame unrelatedCaller(wheelSpot + 1, "infantry_spotted");
    RadialPrimaryEntryRecord(unrelatedCaller.args);
    GestureDispatchRaw(2, unrelatedCaller.args);
    check(gestureCount == before, "target-specific radio name alone is not a wheel spot");
    Frame legacySpot(wheelSpot + 1, "spotted");
    RadialPrimaryEntryRecord(legacySpot.args);
    check(gestureCount == before + 1 && lastAsset == 4, "legacy plain spot still signals a gesture");
    Frame following(wheelSpot + 1, "PLAYER_TACTICS_followme", 10);
    GestureDispatchRaw(2, following.args);
    check(gestureCount == before + 2 && lastAsset == 1, "legacy follow command is unchanged");

    RuntimeConfig.radialGestureEnabled = 0;
    Frame disabled(wheelSpot, "infantry_spotted");
    RadialPrimaryEntryRecord(disabled.args);
    check(gestureCount == before + 2, "disabled gesture ignores the wheel command");
}

extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int) {
    std::ofstream report("radial-gesture-spot-fixture.txt");
    try {
        runCases();
        report << checks << "\n\n";
    } catch (const std::exception& failure) {
        report << checks << '\n' << failure.what() << '\n';
    }
}

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <atomic>
#include "../dimension-state-machine.hpp"

using ALboolean = char;
using ALchar = char;
using ALenum = int;
using ALint = int;
using ALsizei = int;
using ALuint = unsigned int;
using ALfloat = float;
struct ALCcontext;
struct ALCdevice;

constexpr ALenum AL_FALSE_VALUE = 0;
constexpr ALenum AL_TRUE_VALUE = 1;
constexpr ALenum AL_SOURCE_RELATIVE_VALUE = 0x0202;
constexpr ALenum AL_POSITION_VALUE = 0x1004;
constexpr ALenum AL_GAIN_VALUE = 0x100A;
constexpr ALenum AL_BUFFER_VALUE = 0x1009;
constexpr ALenum AL_REFERENCE_DISTANCE_VALUE = 0x1020;
constexpr ALenum AL_ROLLOFF_FACTOR_VALUE = 0x1021;
constexpr ALenum AL_MAX_DISTANCE_VALUE = 0x1023;
constexpr ALenum AL_BUFFERS_QUEUED_VALUE = 0x1015;
constexpr ALenum AL_CHANNELS_VALUE = 0x2003;
constexpr ALenum AL_DIRECT_CHANNELS_SOFT_VALUE = 0x1033;
constexpr ALenum AL_PANNING_ENABLED_SOFT_VALUE = 0x19EC;
constexpr ALenum AL_STEREO_ANGLES_VALUE = 0x1030;
constexpr ALenum AL_SOURCE_SPATIALIZE_SOFT_VALUE = 0x1214;
constexpr ALenum AL_AUTO_SOFT_VALUE = 0x0002;

using PFN_alSourcei = void (__cdecl *)(ALuint, ALenum, ALint);
using PFN_alSourcef = void (__cdecl *)(ALuint, ALenum, ALfloat);
using PFN_alSource3f = void (__cdecl *)(ALuint, ALenum, ALfloat, ALfloat, ALfloat);
using PFN_alSourcefv = void (__cdecl *)(ALuint, ALenum, const ALfloat *);
using PFN_alSourceiv = void (__cdecl *)(ALuint, ALenum, const ALint *);
using PFN_alSourceQueueBuffers = void (__cdecl *)(ALuint, ALsizei, const ALuint *);
using PFN_alSourceUnqueueBuffers = void (__cdecl *)(ALuint, ALsizei, ALuint *);
using PFN_alGenSources = void (__cdecl *)(ALsizei, ALuint *);
using PFN_alDeleteSources = void (__cdecl *)(ALsizei, const ALuint *);
using PFN_alGetSourcei = void (__cdecl *)(ALuint, ALenum, ALint *);
using PFN_alGetSourcef = void (__cdecl *)(ALuint, ALenum, ALfloat *);
using PFN_alGetSourcefv = void (__cdecl *)(ALuint, ALenum, ALfloat *);
using PFN_alGetBufferi = void (__cdecl *)(ALuint, ALenum, ALint *);
using PFN_alGetProcAddress = void * (__cdecl *)(const ALchar *);
using PFN_alcGetProcAddress = void * (__cdecl *)(ALCdevice *, const ALchar *);
using PFN_alcGetCurrentContext = ALCcontext * (__cdecl *)(void);
using PFN_alcDestroyContext = void (__cdecl *)(ALCcontext *);

struct BaseApi {
    HMODULE module{};
    PFN_alSourcei sourcei{};
    PFN_alSourcef sourcef{};
    PFN_alSource3f source3f{};
    PFN_alSourcefv sourcefv{};
    PFN_alSourceiv sourceiv{};
    PFN_alSourceQueueBuffers queueBuffers{};
    PFN_alSourceUnqueueBuffers unqueueBuffers{};
    PFN_alGenSources genSources{};
    PFN_alDeleteSources deleteSources{};
    PFN_alGetSourcei getSourcei{};
    PFN_alGetSourcef getSourcef{};
    PFN_alGetSourcefv getSourcefv{};
    PFN_alGetBufferi getBufferi{};
    PFN_alGetProcAddress getProcAddress{};
    PFN_alcGetProcAddress alcGetProcAddress{};
    PFN_alcGetCurrentContext getCurrentContext{};
    PFN_alcDestroyContext destroyContext{};
    ALCdevice *(__cdecl *contextsDevice)(ALCcontext *){};
    void (__cdecl *alcGetInteger)(ALCdevice *, ALenum, ALsizei, ALint *){};
};

INIT_ONCE gBaseOnce = INIT_ONCE_STATIC_INIT;
BaseApi gBase{};
std::mutex gStateMutex;
PVOID volatile gForwarders[177]{};

struct SourceKey {
    ALCcontext *context{};
    ALuint source{};
    bool operator==(const SourceKey &other) const noexcept {
        return context == other.context && source == other.source;
    }
};

struct SourceKeyHash {
    size_t operator()(const SourceKey &key) const noexcept {
        const auto context = reinterpret_cast<uintptr_t>(key.context);
        return static_cast<size_t>((context >> 4U) ^ (context << 7U) ^ key.source);
    }
};

enum class Dimension { Unknown, Local, World };
std::atomic<uint64_t> gNextGeneration{};
thread_local dimension_bridge::Pending gBridgePending{};
thread_local uintptr_t gPendingGainReturn{};
void *gBridgeHelper{};
uintptr_t gGainReturn{};
alignas(16) const unsigned gBridgeMxcsr=0x1f80;
struct SourceState {
    uint64_t generation{};
    uintptr_t owner{};
    Dimension dimension{Dimension::Unknown};
    ALuint buffer{};
    bool bufferStereo{};
    std::vector<ALuint> queuedBuffers;
    std::vector<ALuint> stereoQueuedBuffers;
    ALboolean relative{AL_FALSE_VALUE};
    ALfloat position[3]{};
    ALfloat referenceDistance{1.0f};
    ALfloat rolloffFactor{1.0f};
    ALfloat maxDistance{FLT_MAX};
    ALfloat gain{1.0f};
    ALint spatializeMode{AL_AUTO_SOFT_VALUE};
    ALboolean directChannels{AL_FALSE_VALUE};
    ALboolean panningEnabled{AL_FALSE_VALUE};
    ALfloat stereoAngles[2]{-0.5235988f, 0.5235988f};
    bool forced{};
};

std::unordered_map<SourceKey, SourceState, SourceKeyHash> gSources;

bool IsCandidate(const SourceState &state) noexcept {
    if(!state.bufferStereo && state.stereoQueuedBuffers.empty()) return false;
    if(state.dimension == Dimension::Local) return false;
    if(state.relative != AL_FALSE_VALUE || state.directChannels != AL_FALSE_VALUE
        || state.spatializeMode == AL_FALSE_VALUE)
        return false;

    const bool hasDistanceSettings = state.referenceDistance != 1.0f
        || state.rolloffFactor != 1.0f || state.maxDistance != FLT_MAX;
    const bool hasWorldPosition = state.position[0] != 0.0f
        || state.position[1] != 0.0f || state.position[2] != 0.0f;
    return state.dimension == Dimension::World || hasDistanceSettings || hasWorldPosition;
}

bool ModulePath(HMODULE module, wchar_t (&path)[MAX_PATH]) noexcept {
    wchar_t raw[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(module, raw, MAX_PATH);
    if(!n || n >= MAX_PATH) return false;
    n = GetFullPathNameW(raw, MAX_PATH, path, nullptr);
    return n && n < MAX_PATH;
}

bool ForeignBackend(const wchar_t *expected) noexcept {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if(snapshot == INVALID_HANDLE_VALUE) return true;
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    BOOL more = Module32FirstW(snapshot, &entry);
    bool conflict = !more;
    while(more) {
        if(_wcsicmp(entry.szModule, L"BF2OpenAL_EAXBase.dll") == 0) {
            wchar_t path[MAX_PATH]{};
            if(!ModulePath(entry.hModule, path) || _wcsicmp(path, expected) != 0) {
                conflict = true;
                break;
            }
        }
        more = Module32NextW(snapshot, &entry);
        if(!more && GetLastError() != ERROR_NO_MORE_FILES) conflict = true;
    }
    CloseHandle(snapshot);
    return conflict;
}

BOOL CALLBACK LoadBase(PINIT_ONCE, PVOID, PVOID *) {
    HMODULE self{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
            | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&LoadBase), &self))
        return FALSE;

    wchar_t path[MAX_PATH]{};
    if(!ModulePath(self, path)) return FALSE;
    wchar_t *slash = wcsrchr(path, L'\\');
    if(!slash) return FALSE;
    if(static_cast<size_t>(slash - path) + 1 + wcslen(L"BF2OpenAL_EAXBase.dll") >= MAX_PATH)
        return FALSE;
    wcscpy_s(slash + 1, MAX_PATH - static_cast<size_t>(slash + 1 - path),
        L"BF2OpenAL_EAXBase.dll");

    if(ForeignBackend(path)) return FALSE;
    HMODULE base = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!base) return FALSE;
    wchar_t actual[MAX_PATH]{};
    if(!ModulePath(base, actual) || _wcsicmp(actual, path) != 0 || ForeignBackend(path)) {
        FreeLibrary(base);
        return FALSE;
    }

    BaseApi api{};
    api.module = base;
#define LOAD_API(member, name) api.member = reinterpret_cast<decltype(api.member)>(GetProcAddress(base, name))
    LOAD_API(sourcei, "alSourcei");
    LOAD_API(sourcef, "alSourcef");
    LOAD_API(source3f, "alSource3f");
    LOAD_API(sourcefv, "alSourcefv");
    LOAD_API(sourceiv, "alSourceiv");
    LOAD_API(queueBuffers, "alSourceQueueBuffers");
    LOAD_API(unqueueBuffers, "alSourceUnqueueBuffers");
    LOAD_API(genSources, "alGenSources");
    LOAD_API(deleteSources, "alDeleteSources");
    LOAD_API(getSourcei, "alGetSourcei");
    LOAD_API(getSourcef, "alGetSourcef");
    LOAD_API(getSourcefv, "alGetSourcefv");
    LOAD_API(getBufferi, "alGetBufferi");
    LOAD_API(getProcAddress, "alGetProcAddress");
    LOAD_API(alcGetProcAddress, "alcGetProcAddress");
    LOAD_API(getCurrentContext, "alcGetCurrentContext");
    LOAD_API(destroyContext, "alcDestroyContext");
    LOAD_API(contextsDevice, "alcGetContextsDevice");
    LOAD_API(alcGetInteger, "alcGetIntegerv");
#undef LOAD_API

    if(!api.sourcei || !api.sourcef || !api.source3f || !api.sourcefv
        || !api.sourceiv || !api.queueBuffers || !api.unqueueBuffers
        || !api.genSources || !api.deleteSources || !api.getSourcei
        || !api.getSourcef || !api.getSourcefv || !api.getBufferi
        || !api.getProcAddress || !api.alcGetProcAddress
        || !api.getCurrentContext || !api.destroyContext || !api.contextsDevice || !api.alcGetInteger)
    {
        FreeLibrary(base);
        return FALSE;
    }

    gBase = api;
    return TRUE;
}

BaseApi *GetBase() noexcept {
    return InitOnceExecuteOnce(&gBaseOnce, LoadBase, nullptr, nullptr) ? &gBase : nullptr;
}

extern "C" FARPROC __cdecl ResolveForwarder(unsigned int ordinal) {
    if(ordinal == 0 || ordinal >= _countof(gForwarders)) return nullptr;
    PVOID cached = InterlockedCompareExchangePointer(&gForwarders[ordinal], nullptr, nullptr);
    if(cached) return reinterpret_cast<FARPROC>(cached);
    BaseApi *api = GetBase();
    if(!api) return nullptr;
    const FARPROC target = GetProcAddress(api->module, MAKEINTRESOURCEA(ordinal));
    if(!target) return nullptr;
    const PVOID previous = InterlockedCompareExchangePointer(
        &gForwarders[ordinal], reinterpret_cast<PVOID>(target), nullptr);
    return reinterpret_cast<FARPROC>(previous ? previous : reinterpret_cast<PVOID>(target));
}

SourceKey MakeKey(ALuint source) noexcept {
    BaseApi *api = GetBase();
    return {api ? api->getCurrentContext() : nullptr, source};
}

bool BufferIsStereo(ALuint buffer) noexcept {
    BaseApi *api = GetBase();
    if(!api || buffer == 0) return false;
    ALint channels{};
    api->getBufferi(buffer, AL_CHANNELS_VALUE, &channels);
    return channels == 2;
}

SourceState ReadSourceState(ALuint source) noexcept {
    SourceState state{};
    BaseApi *api = GetBase();
    if(!api) return state;
    ALint value{};
    api->getSourcei(source, AL_SOURCE_RELATIVE_VALUE, &value);
    state.relative = static_cast<ALboolean>(value != 0);
    api->getSourcefv(source, AL_POSITION_VALUE, state.position);
    api->getSourcef(source, AL_REFERENCE_DISTANCE_VALUE, &state.referenceDistance);
    api->getSourcef(source, AL_ROLLOFF_FACTOR_VALUE, &state.rolloffFactor);
    api->getSourcef(source, AL_MAX_DISTANCE_VALUE, &state.maxDistance);
    api->getSourcef(source, AL_GAIN_VALUE, &state.gain);
    api->getSourcei(source, AL_SOURCE_SPATIALIZE_SOFT_VALUE, &state.spatializeMode);
    api->getSourcei(source, AL_DIRECT_CHANNELS_SOFT_VALUE, &value);
    state.directChannels = static_cast<ALboolean>(value != 0);
    api->getSourcei(source, AL_PANNING_ENABLED_SOFT_VALUE, &value);
    state.panningEnabled = static_cast<ALboolean>(value != 0);
    api->getSourcefv(source, AL_STEREO_ANGLES_VALUE, state.stereoAngles);
    api->getSourcei(source, AL_BUFFER_VALUE, &value);
    state.buffer = static_cast<ALuint>(value);
    state.bufferStereo = BufferIsStereo(state.buffer);
    state.forced = IsCandidate(state);
    return state;
}

SourceState SnapshotSource(const SourceKey &key) {
    {
        std::lock_guard<std::mutex> lock(gStateMutex);
        const auto it = gSources.find(key);
        if(it != gSources.end()) return it->second;
    }
    SourceState initial = ReadSourceState(key.source);
    std::lock_guard<std::mutex> lock(gStateMutex);
    const auto inserted = gSources.emplace(key, initial);
    return inserted.first->second;
}

template<typename Mutator>
SourceState UpdateSource(ALuint source, Mutator &&mutator, bool *wasForced = nullptr) {
    const SourceKey key = MakeKey(source);
    std::lock_guard<std::mutex> lock(gStateMutex);
    SourceState &state = gSources[key];
    if(wasForced) *wasForced = state.forced;
    mutator(state);
    state.forced = IsCandidate(state);
    return state;
}

enum class LocalRoute { None, Mono, Stereo };

LocalRoute SelectLocalRoute(const SourceState &state) noexcept {
    BaseApi *api = GetBase();
    if(!api || state.dimension != Dimension::Local) return LocalRoute::None;
    ALint hrtf{};
    auto *device = api->contextsDevice(api->getCurrentContext());
    if(device) api->alcGetInteger(device, 0x1992, 1, &hrtf);
    if(hrtf != 1) return LocalRoute::None;
    ALuint input = state.buffer;
    if(!input && !state.queuedBuffers.empty()) input = state.queuedBuffers.front();
    if(!input) return LocalRoute::None;
    ALint channels{};
    api->getBufferi(input, AL_CHANNELS_VALUE, &channels);
    if(channels == 1) return LocalRoute::Mono;
    if(channels == 2) return LocalRoute::Stereo;
    return LocalRoute::None;
}

void ApplyOverrides(ALuint source, const SourceState &state) noexcept {
    BaseApi *api = GetBase();
    if(!api) return;
    const LocalRoute route = SelectLocalRoute(state);
    const ALint spatialize = route != LocalRoute::None ? AL_FALSE_VALUE
        : state.forced ? AL_TRUE_VALUE : state.spatializeMode;
    const ALfloat centeredAngles[2] = {0.0f, 0.0f};
    const ALfloat *angles = state.forced ? centeredAngles : state.stereoAngles;
    // Centered mono panning is about +3 dB per dry output channel.
    // This scalar balances that dry level; the EAX wet contribution still changes.
    const ALfloat gain = state.gain * (state.forced ? 0.5f
        : route == LocalRoute::Mono ? 0.70710678f : 1.0f);
    api->sourcei(source, AL_SOURCE_SPATIALIZE_SOFT_VALUE, spatialize);
    api->sourcei(source, AL_PANNING_ENABLED_SOFT_VALUE,
        route == LocalRoute::Mono ? AL_TRUE_VALUE : state.panningEnabled);
    api->sourcei(source, AL_DIRECT_CHANNELS_SOFT_VALUE,
        route != LocalRoute::None ? AL_TRUE_VALUE : state.directChannels);
    api->sourcefv(source, AL_STEREO_ANGLES_VALUE, angles);
    api->sourcef(source, AL_GAIN_VALUE, gain);
}

void SetQueuedStereo(ALuint source, const std::vector<ALuint> &buffers) {
    std::vector<ALuint> stereo;
    stereo.reserve(buffers.size());
    for(const ALuint buffer : buffers)
        if(BufferIsStereo(buffer)) stereo.push_back(buffer);
    bool wasForced{};
    const SourceState state = UpdateSource(source, [&buffers, &stereo](SourceState &current) {
        current.queuedBuffers = buffers;
        current.stereoQueuedBuffers = stereo;
    }, &wasForced);
    ApplyOverrides(source, state);
}

// Research-only explicit submission API. This is NOT a BF2 hook/publisher.
// The caller supplies the actual AL call's context and current source generation.
uint64_t __cdecl ResearchGeneration(ALCcontext *context, ALuint source) {
    auto *api = GetBase();
    if(!api || context != api->getCurrentContext()) return 0;
    std::lock_guard<std::mutex> lock(gStateMutex);
    auto it = gSources.find({context, source});
    return it == gSources.end() ? 0 : it->second.generation;
}
ALboolean __cdecl ResearchDimension(ALCcontext *context, ALuint source, uint64_t generation,
    uintptr_t owner, int dimension) {
    auto *api = GetBase();
    if(!api || !context || context != api->getCurrentContext() || !generation
        || dimension < 0 || dimension > 2 || (dimension && !owner)) return 0;
    SourceState state;
    {
        std::lock_guard<std::mutex> lock(gStateMutex);
        auto it = gSources.find({context, source});
        if(it == gSources.end() || it->second.generation != generation
            || (it->second.owner && dimension && it->second.owner != owner)) return 0;
        it->second.dimension = static_cast<Dimension>(dimension);
        if(dimension) it->second.owner = owner;
        it->second.forced = IsCandidate(it->second);
        state = it->second;
    }
    ApplyOverrides(source, state);
    return 1;
}

// Research-only configuration, before any MockUpdate/bridge execution.
// No module patching, installation retry, or game-process discovery occurs here.
ALboolean __cdecl ResearchConfigureBridge(void *helper, uintptr_t gainReturn) {
    if(!helper || !gainReturn) return 0;
    gBridgeHelper = helper; gGainReturn = gainReturn; gBridgePending = {};
    return 1;
}
extern "C" void __cdecl BridgePublish(uintptr_t owner, ALuint source,
    unsigned lowAL, uintptr_t frame) noexcept {
    gBridgePending = {owner, frame, source, gNextGeneration.load(std::memory_order_acquire),
        lowAL ? dimension_bridge::Dimension::Three : dimension_bridge::Dimension::Two,
        owner != 0 && source != 0 && frame != 0};
}
// Called by the PIC code in the isolated patched BF2Audio image. No module
// address is ever dereferenced after this synchronous publication.
extern "C" void __cdecl NativePublishV1(uintptr_t owner, ALuint source,
    unsigned lowAL, uintptr_t frame, uintptr_t gainReturn) noexcept {
    BridgePublish(owner, source, lowAL, frame);
    gPendingGainReturn = gainReturn;
}
extern "C" __declspec(naked) void ResearchBridgeThunk() {
    __asm {
        call dword ptr [gBridgeHelper]
        pushfd
        pushad
        mov ebp, esp
        sub esp, 527
        and esp, -16
        fxsave [esp]
        mov edi, esp
        fninit
        ldmxcsr gBridgeMxcsr
        mov esi, [ebp+4]
        movzx eax, byte ptr [ebp+28]
        push dword ptr [ebp+8]
        push eax
        push dword ptr [esi+30h]
        push esi
        call BridgePublish
        add esp, 16
        fxrstor [edi]
        mov esp, ebp
        popad
        popfd
        ret
    }
}

extern "C" void __cdecl proxy_alSourcei(ALuint source, ALenum param, ALint value);
extern "C" void __cdecl proxy_alSourcef(ALuint source, ALenum param, ALfloat value);
extern "C" void __cdecl proxy_alSource3f(ALuint source, ALenum param, ALfloat x, ALfloat y, ALfloat z);
extern "C" void __cdecl proxy_alSourcefv(ALuint source, ALenum param, const ALfloat *values);
extern "C" void __cdecl proxy_alSourceiv(ALuint source, ALenum param, const ALint *values);
extern "C" void __cdecl proxy_alSourceQueueBuffers(ALuint source, ALsizei count, const ALuint *buffers);
extern "C" void __cdecl proxy_alSourceUnqueueBuffers(ALuint source, ALsizei count, ALuint *buffers);
extern "C" void __cdecl proxy_alGenSources(ALsizei count, ALuint *sources);
extern "C" void __cdecl proxy_alDeleteSources(ALsizei count, const ALuint *sources);
extern "C" void __cdecl proxy_alGetSourcei(ALuint source, ALenum param, ALint *value);
extern "C" void __cdecl proxy_alGetSourcef(ALuint source, ALenum param, ALfloat *value);
extern "C" void __cdecl proxy_alGetSourcefv(ALuint source, ALenum param, ALfloat *values);
extern "C" void * __cdecl proxy_alGetProcAddress(const ALchar *name);
extern "C" void * __cdecl proxy_alcGetProcAddress(ALCdevice *device, const ALchar *name);
extern "C" void __cdecl proxy_alcDestroyContext(ALCcontext *context);

void *FindWrapper(const ALchar *name) noexcept {
    if(!name) return nullptr;
    if(std::strcmp(name, "BF2NativePublishV1") == 0) return reinterpret_cast<void *>(NativePublishV1);
    if(std::strcmp(name, "BF2ResearchConfigureBridge") == 0) return reinterpret_cast<void *>(ResearchConfigureBridge);
    if(std::strcmp(name, "BF2ResearchBridgeThunk") == 0) return reinterpret_cast<void *>(ResearchBridgeThunk);
    if(std::strcmp(name, "BF2ResearchGeneration") == 0) return reinterpret_cast<void *>(ResearchGeneration);
    if(std::strcmp(name, "BF2ResearchDimension") == 0) return reinterpret_cast<void *>(ResearchDimension);
#define MATCH_PROC(procName, wrapper) if(std::strcmp(name, procName) == 0) return reinterpret_cast<void *>(wrapper)
    MATCH_PROC("alSourcei", proxy_alSourcei);
    MATCH_PROC("alSourcef", proxy_alSourcef);
    MATCH_PROC("alSource3f", proxy_alSource3f);
    MATCH_PROC("alSourcefv", proxy_alSourcefv);
    MATCH_PROC("alSourceiv", proxy_alSourceiv);
    MATCH_PROC("alSourceQueueBuffers", proxy_alSourceQueueBuffers);
    MATCH_PROC("alSourceUnqueueBuffers", proxy_alSourceUnqueueBuffers);
    MATCH_PROC("alGenSources", proxy_alGenSources);
    MATCH_PROC("alDeleteSources", proxy_alDeleteSources);
    MATCH_PROC("alGetSourcei", proxy_alGetSourcei);
    MATCH_PROC("alGetSourcef", proxy_alGetSourcef);
    MATCH_PROC("alGetSourcefv", proxy_alGetSourcefv);
    MATCH_PROC("alGetProcAddress", proxy_alGetProcAddress);
    MATCH_PROC("alcGetProcAddress", proxy_alcGetProcAddress);
    MATCH_PROC("alcDestroyContext", proxy_alcDestroyContext);
#undef MATCH_PROC
    return nullptr;
}

extern "C" void __cdecl proxy_alGenSources(ALsizei count, ALuint *sources) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->genSources(count, sources);
    if(count <= 0 || !sources) return;
    try {
        const ALCcontext *context = api->getCurrentContext();
        std::lock_guard<std::mutex> lock(gStateMutex);
        for(ALsizei i = 0; i < count; ++i) {
            if(sources[i] == 0) continue;
            auto state = ReadSourceState(sources[i]);
            state.generation = ++gNextGeneration;
            gSources[{const_cast<ALCcontext *>(context), sources[i]}] = state;
        }
    } catch(...) {
        /* If tracking allocation fails, OpenAL behavior remains available. */
    }
}

extern "C" void __cdecl proxy_alDeleteSources(ALsizei count, const ALuint *sources) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->deleteSources(count, sources);
    if(count <= 0 || !sources) return;
    try {
        const SourceKey contextKey{api->getCurrentContext(), 0};
        std::lock_guard<std::mutex> lock(gStateMutex);
        for(ALsizei i = 0; i < count; ++i) gSources.erase({contextKey.context, sources[i]});
    } catch(...) {}
}

extern "C" void __cdecl proxy_alSourcei(ALuint source, ALenum param, ALint value) {
    BaseApi *api = GetBase();
    if(!api) return;
    if(param != AL_SOURCE_RELATIVE_VALUE && param != AL_SOURCE_SPATIALIZE_SOFT_VALUE
        && param != AL_DIRECT_CHANNELS_SOFT_VALUE
        && param != AL_PANNING_ENABLED_SOFT_VALUE && param != AL_BUFFER_VALUE) {
        api->sourcei(source, param, value);
        return;
    }
    api->sourcei(source, param, value);
    try {
        const bool isBuffer = param == AL_BUFFER_VALUE;
        const bool bufferStereo = isBuffer && BufferIsStereo(static_cast<ALuint>(value));
        bool wasForced{};
        const SourceState state = UpdateSource(source, [param, value, isBuffer, bufferStereo](SourceState &current) {
            switch(param) {
            case AL_SOURCE_RELATIVE_VALUE: current.relative = static_cast<ALboolean>(value != 0); break;
            case AL_SOURCE_SPATIALIZE_SOFT_VALUE: current.spatializeMode = value; break;
            case AL_DIRECT_CHANNELS_SOFT_VALUE: current.directChannels = static_cast<ALboolean>(value != 0); break;
            case AL_PANNING_ENABLED_SOFT_VALUE: current.panningEnabled = static_cast<ALboolean>(value != 0); break;
            case AL_BUFFER_VALUE:
                if(value == 0) {
                    current.dimension = Dimension::Unknown; current.owner = 0;
                    current.generation = ++gNextGeneration;
                }
                current.buffer = static_cast<ALuint>(value);
                current.bufferStereo = bufferStereo;
                current.queuedBuffers.clear(); current.stereoQueuedBuffers.clear();
                break;
            default: break;
            }
        }, &wasForced);
        ApplyOverrides(source, state);
    } catch(...) {}
}

extern "C" void __cdecl impl_alSourcef(ALuint source, ALenum param, ALfloat value,
    uintptr_t callerReturn, uintptr_t callerFrame) {
    BaseApi *api = GetBase();
    if(!api) return;
    const auto targetReturn = gPendingGainReturn ? gPendingGainReturn : gGainReturn;
    if(param == AL_GAIN_VALUE && targetReturn && callerReturn == targetReturn) {
        const auto pending = gBridgePending;
        gBridgePending = {};
        gPendingGainReturn = 0;
        {
            std::lock_guard<std::mutex> lock(gStateMutex);
            auto it = gSources.find({api->getCurrentContext(), source});
            if(it != gSources.end() && it->second.generation) {
                auto &s = it->second;
                s.dimension = Dimension::Unknown;
                if(pending.valid && pending.source == source && pending.frame == callerFrame
                    && pending.publishedAt >= s.generation
                    && (!s.owner || s.owner == pending.owner)) {
                    s.owner = pending.owner;
                    s.dimension = pending.dimension == dimension_bridge::Dimension::Three
                        ? Dimension::World : Dimension::Local;
                }
                s.gain = value;
                s.forced = IsCandidate(s);
                // Keep validation and application under the same tracking lock.
                // No vector snapshot/allocation on this native bridge path;
                // these calls go directly to the backend, never our wrappers.
                ApplyOverrides(source, s);
                return;
            }
        }
    }
    if(param == AL_GAIN_VALUE) {
        const SourceState before = SnapshotSource(MakeKey(source));
        api->sourcef(source, param, value * (before.forced ? 0.5f
            : SelectLocalRoute(before) == LocalRoute::Mono ? 0.70710678f : 1.0f));
    } else {
        if(param != AL_REFERENCE_DISTANCE_VALUE && param != AL_ROLLOFF_FACTOR_VALUE
            && param != AL_MAX_DISTANCE_VALUE) {
            api->sourcef(source, param, value);
            return;
        }
        api->sourcef(source, param, value);
    }
    try {
        bool wasForced{};
        const SourceState state = UpdateSource(source, [param, value](SourceState &current) {
            switch(param) {
            case AL_GAIN_VALUE: current.gain = value; break;
            case AL_REFERENCE_DISTANCE_VALUE: current.referenceDistance = value; break;
            case AL_ROLLOFF_FACTOR_VALUE: current.rolloffFactor = value; break;
            case AL_MAX_DISTANCE_VALUE: current.maxDistance = value; break;
            default: break;
            }
        }, &wasForced);
        if(param != AL_GAIN_VALUE && wasForced != state.forced) ApplyOverrides(source, state);
    } catch(...) {}
}

extern "C" __declspec(naked) void proxy_alSourcef(ALuint, ALenum, ALfloat) {
    __asm {
        mov eax, [esp]
        push ebp
        push eax
        push dword ptr [esp+20]
        push dword ptr [esp+20]
        push dword ptr [esp+20]
        call impl_alSourcef
        add esp, 20
        ret
    }
}

extern "C" void __cdecl proxy_alSource3f(ALuint source, ALenum param, ALfloat x, ALfloat y, ALfloat z) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->source3f(source, param, x, y, z);
    if(param != AL_POSITION_VALUE) return;
    try {
        bool wasForced{};
        const SourceState state = UpdateSource(source, [x, y, z](SourceState &current) {
            current.position[0] = x; current.position[1] = y; current.position[2] = z;
        }, &wasForced);
        if(wasForced != state.forced) ApplyOverrides(source, state);
    } catch(...) {}
}

extern "C" void __cdecl proxy_alSourcefv(ALuint source, ALenum param, const ALfloat *values) {
    BaseApi *api = GetBase();
    if(!api) return;
    const bool tracked = param == AL_POSITION_VALUE || param == AL_GAIN_VALUE
        || param == AL_REFERENCE_DISTANCE_VALUE || param == AL_ROLLOFF_FACTOR_VALUE
        || param == AL_MAX_DISTANCE_VALUE || param == AL_STEREO_ANGLES_VALUE;
    if(!tracked || !values) {
        api->sourcefv(source, param, values);
        return;
    }
    SourceState before{};
    if(param == AL_GAIN_VALUE || param == AL_STEREO_ANGLES_VALUE)
        before = SnapshotSource(MakeKey(source));
    ALfloat adjusted[2]{};
    const ALfloat *passed = values;
    if(param == AL_GAIN_VALUE) {
        adjusted[0] = values[0] * (before.forced ? 0.5f
            : SelectLocalRoute(before) == LocalRoute::Mono ? 0.70710678f : 1.0f);
        passed = adjusted;
    } else if(param == AL_STEREO_ANGLES_VALUE && before.forced) {
        passed = adjusted;
    }
    api->sourcefv(source, param, passed);
    try {
        bool wasForced{};
        const SourceState state = UpdateSource(source, [param, values](SourceState &current) {
            switch(param) {
            case AL_POSITION_VALUE:
                std::copy_n(values, 3, current.position);
                break;
            case AL_GAIN_VALUE: current.gain = values[0]; break;
            case AL_REFERENCE_DISTANCE_VALUE: current.referenceDistance = values[0]; break;
            case AL_ROLLOFF_FACTOR_VALUE: current.rolloffFactor = values[0]; break;
            case AL_MAX_DISTANCE_VALUE: current.maxDistance = values[0]; break;
            case AL_STEREO_ANGLES_VALUE:
                current.stereoAngles[0] = values[0]; current.stereoAngles[1] = values[1];
                break;
            default: break;
            }
        }, &wasForced);
        if(param != AL_GAIN_VALUE && param != AL_STEREO_ANGLES_VALUE
            && wasForced != state.forced)
            ApplyOverrides(source, state);
    } catch(...) {}
}

extern "C" void __cdecl proxy_alSourceiv(ALuint source, ALenum param, const ALint *values) {
    BaseApi *api = GetBase();
    if(!api) return;
    if(param != AL_SOURCE_RELATIVE_VALUE && param != AL_SOURCE_SPATIALIZE_SOFT_VALUE
        && param != AL_DIRECT_CHANNELS_SOFT_VALUE
        && param != AL_PANNING_ENABLED_SOFT_VALUE && param != AL_BUFFER_VALUE) {
        api->sourceiv(source, param, values);
        return;
    }
    if(!values) { api->sourceiv(source, param, values); return; }
    api->sourceiv(source, param, values);
    try {
        const bool isBuffer = param == AL_BUFFER_VALUE;
        const bool bufferStereo = isBuffer && BufferIsStereo(static_cast<ALuint>(values[0]));
        bool wasForced{};
        const SourceState state = UpdateSource(source, [param, values, isBuffer, bufferStereo](SourceState &current) {
            switch(param) {
            case AL_SOURCE_RELATIVE_VALUE: current.relative = static_cast<ALboolean>(values[0] != 0); break;
            case AL_SOURCE_SPATIALIZE_SOFT_VALUE: current.spatializeMode = values[0]; break;
            case AL_DIRECT_CHANNELS_SOFT_VALUE: current.directChannels = static_cast<ALboolean>(values[0] != 0); break;
            case AL_PANNING_ENABLED_SOFT_VALUE: current.panningEnabled = static_cast<ALboolean>(values[0] != 0); break;
            case AL_BUFFER_VALUE:
                if(values[0] == 0) {
                    current.dimension = Dimension::Unknown; current.owner = 0;
                    current.generation = ++gNextGeneration;
                }
                current.buffer = static_cast<ALuint>(values[0]);
                current.bufferStereo = bufferStereo;
                current.queuedBuffers.clear(); current.stereoQueuedBuffers.clear();
                break;
            default: break;
            }
        }, &wasForced);
        ApplyOverrides(source, state);
    } catch(...) {}
}

extern "C" void __cdecl proxy_alSourceQueueBuffers(ALuint source, ALsizei count, const ALuint *buffers) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->queueBuffers(source, count, buffers);
    if(count <= 0 || !buffers) return;
    try {
        SourceState snapshot = SnapshotSource(MakeKey(source));
        snapshot.queuedBuffers.insert(snapshot.queuedBuffers.end(), buffers, buffers + count);
        SetQueuedStereo(source, snapshot.queuedBuffers);
    } catch(...) {}
}

extern "C" void __cdecl proxy_alSourceUnqueueBuffers(ALuint source, ALsizei count, ALuint *buffers) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->unqueueBuffers(source, count, buffers);
    if(count <= 0 || !buffers) return;
    try {
        SourceState snapshot = SnapshotSource(MakeKey(source));
        for(ALsizei i = 0; i < count; ++i) {
            const auto it = std::find(snapshot.queuedBuffers.begin(), snapshot.queuedBuffers.end(), buffers[i]);
            if(it != snapshot.queuedBuffers.end()) snapshot.queuedBuffers.erase(it);
        }
        SetQueuedStereo(source, snapshot.queuedBuffers);
    } catch(...) {}
}

extern "C" void __cdecl proxy_alGetSourcei(ALuint source, ALenum param, ALint *value) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->getSourcei(source, param, value);
    if(!value || (param != AL_SOURCE_SPATIALIZE_SOFT_VALUE
        && param != AL_DIRECT_CHANNELS_SOFT_VALUE
        && param != AL_PANNING_ENABLED_SOFT_VALUE)) return;
    try {
        auto s = SnapshotSource(MakeKey(source));
        *value = param == AL_SOURCE_SPATIALIZE_SOFT_VALUE ? s.spatializeMode
            : param == AL_DIRECT_CHANNELS_SOFT_VALUE ? s.directChannels : s.panningEnabled;
    } catch(...) {}
}

extern "C" void __cdecl proxy_alGetSourcef(ALuint source, ALenum param, ALfloat *value) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->getSourcef(source, param, value);
    if(!value || param != AL_GAIN_VALUE) return;
    try { *value = SnapshotSource(MakeKey(source)).gain; } catch(...) {}
}

extern "C" void __cdecl proxy_alGetSourcefv(ALuint source, ALenum param, ALfloat *values) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->getSourcefv(source, param, values);
    if(!values) return;
    try {
        const SourceState state = SnapshotSource(MakeKey(source));
        if(param == AL_GAIN_VALUE) values[0] = state.gain;
        else if(param == AL_STEREO_ANGLES_VALUE)
            std::copy_n(state.stereoAngles, 2, values);
    } catch(...) {}
}

extern "C" void * __cdecl proxy_alGetProcAddress(const ALchar *name) {
    BaseApi *api = GetBase();
    if(!api) return nullptr;
    if(void *wrapper = FindWrapper(name)) return wrapper;
    return api->getProcAddress(name);
}

extern "C" void * __cdecl proxy_alcGetProcAddress(ALCdevice *device, const ALchar *name) {
    BaseApi *api = GetBase();
    if(!api) return nullptr;
    if(void *wrapper = FindWrapper(name)) return wrapper;
    return api->alcGetProcAddress(device, name);
}

extern "C" void __cdecl proxy_alcDestroyContext(ALCcontext *context) {
    BaseApi *api = GetBase();
    if(!api) return;
    api->destroyContext(context);
    try {
        std::lock_guard<std::mutex> lock(gStateMutex);
        for(auto it = gSources.begin(); it != gSources.end();) {
            if(it->first.context == context) it = gSources.erase(it);
            else ++it;
        }
    } catch(...) {}
}

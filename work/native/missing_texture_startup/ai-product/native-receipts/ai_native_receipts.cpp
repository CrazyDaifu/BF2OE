#include "ai_native_receipts.hpp"
#if !defined(_MSC_VER) || !defined(_M_IX86)
#error Native receipt adapters require the Microsoft x86 compiler.
#endif
#include <intrin.h>

namespace bf2oe_ai_receipts {
namespace {
typedef unsigned char (__cdecl* InitFn)(void* engineRegistry);
typedef void (__cdecl* DeinitFn)();
struct Storage {
    NativeReceiptCallbacks callbacks;
    NativeReceiptOperations operations;
    Word imageBase, initModule, deinitModule;
    InitFn init;
    DeinitFn deinit;
    OriginalAiCleanup cleanup;
    bool configured;
};
// Deliberately POD: this code is copied into the permanent main image and has
// no C++ dynamic-initializer runner. The engine owner thread is the only writer.
static Storage state = {};
bool exact_name(LPCSTR actual, const char* wanted) noexcept {
    if (reinterpret_cast<ULONG_PTR>(actual) <= 0xffffu) return false;
    for (unsigned i = 0; i != 16; ++i) {
        if (actual[i] != wanted[i]) return false;
        if (!wanted[i]) return true;
    }
    return false;
}
__declspec(noreturn) void fault(Word stage, Word module, Word error) noexcept {
    if (state.callbacks.fault)
        state.callbacks.fault(state.callbacks.context, stage, module, error);
    // Returning would permit native destruction while workers own objects.
    // Do NOT turn this into `return false` or an exception swallowed by the
    // stock 54CD80 SEH handler. FAST_FAIL_FATAL_APP_EXIT is noncontinuable.
    __fastfail(7);
}
unsigned char __cdecl observed_init(void* engineRegistry) noexcept {
    const DWORD incomingError = state.operations.lastError();
    const Word module = state.initModule;
    InitFn original = state.init;
    if (!module || !original || state.callbacks.bound_module(state.callbacks.context) != module)
        fault(InitIdentity, module, ERROR_INVALID_STATE);
    // The actual native cdecl init is called ONCE, with its original manager.
    // Its AL result is preserved; no CRT replay, worker start or ready claim.
    state.operations.setError(incomingError);
    const unsigned char result = original(engineRegistry);
    const DWORD error = state.operations.lastError();
    const Word receipt = state.callbacks.init_result(state.callbacks.context, module, result != 0);
    if (receipt != bf2oe_ai_session::Ok) fault(InitReceipt, module, receipt);
    state.operations.setError(error);
    return result;
}
void __cdecl observed_deinit() noexcept {
    const DWORD incomingError = state.operations.lastError();
    const Word module = state.deinitModule;
    DeinitFn original = state.deinit;
    if (!module || !original || state.callbacks.bound_module(state.callbacks.context) != module)
        fault(DeinitIdentity, module, ERROR_INVALID_STATE);
    // Defense for direct uses of the shared 54CD80 helper. The normal AI owner
    // already checked this BEFORE its object destructor at 80F4D0. This call is
    // intentionally idempotent, never proof that an unknown upstream caller was
    // safe. Unrecognized active teardown cannot fall through into DLL deinit.
    const Word verdict = state.callbacks.before_cleanup(state.callbacks.context, module);
    if (verdict != bf2oe_ai_session::Ok) fault(CleanupAdmission, module, verdict);
    state.operations.setError(incomingError);
    original();
}
}

bool configure_native_receipts(const NativeReceiptCallbacks& callbacks,
    const NativeReceiptOperations& operations, Word imageBase) noexcept {
    if (state.configured || imageBase != 0x00400000u ||
        callbacks.bytes != sizeof(NativeReceiptCallbacks) || callbacks.version != 1 ||
        !callbacks.bound_module || !callbacks.init_result || !callbacks.before_cleanup ||
        !callbacks.module_absent || !callbacks.fault || !operations.freeLibrary ||
        !operations.moduleFromAddress || !operations.lastError || !operations.setError) return false;
    state.callbacks = callbacks;
    state.operations = operations;
    state.imageBase = imageBase;
    state.configured = true;
    return true;
}
bool configure_native_receipts_cleanup(OriginalAiCleanup trampoline) noexcept {
    if (!state.configured || state.cleanup || !trampoline) return false;
    state.cleanup = trampoline;
    return true;
}
bool native_receipts_ready() noexcept { return state.configured && state.cleanup; }
void reset_native_receipts_cleanup_before_publish() noexcept { state.cleanup = nullptr; }

FARPROC observe_procedure(HMODULE module, LPCSTR name, FARPROC actual,
                         const void* caller) noexcept {
    if (!state.configured || !actual || !module) return actual;
    const Word base = static_cast<Word>(reinterpret_cast<ULONG_PTR>(module));
    if (state.callbacks.bound_module(state.callbacks.context) != base) return actual;
    const bool initName = exact_name(name, "initDll");
    const bool deinitName = exact_name(name, "deinitDll");
    if (!initName && !deinitName) return actual;
    const ULONG_PTR expectedCaller = state.imageBase + (initName ? 0x14cee7u : 0x14cdc2u);
    if (reinterpret_cast<ULONG_PTR>(caller) != expectedCaller)
        fault(UnexpectedNativeExportCaller, base, ERROR_INVALID_STATE);
    if (deinitName) {
        if (reinterpret_cast<ULONG_PTR>(actual) != base + 0x24630u)
            fault(DeinitIdentity, base, ERROR_INVALID_DLL);
        state.deinitModule = base;
        state.deinit = reinterpret_cast<DeinitFn>(actual);
        return reinterpret_cast<FARPROC>(&observed_deinit);
    }
    if (reinterpret_cast<ULONG_PTR>(actual) != base + 0x241d0u)
        fault(InitIdentity, base, ERROR_INVALID_DLL);
    state.initModule = base;
    state.init = reinterpret_cast<InitFn>(actual);
    return reinterpret_cast<FARPROC>(&observed_init);
}

BOOL observe_free_library(HMODULE module, const void* caller) noexcept {
    const DWORD incomingError = state.operations.lastError();
    const Word base = static_cast<Word>(reinterpret_cast<ULONG_PTR>(module));
    const ULONG_PTR returnAddress = reinterpret_cast<ULONG_PTR>(caller);
    const bool boundModule = state.configured && base &&
        state.callbacks.bound_module(state.callbacks.context) == base;
    const bool nativeOwner = returnAddress == state.imageBase + 0x14cdd2u || // deinit -> native FreeLibrary
                             returnAddress == state.imageBase + 0x14cf02u; // failed native init
    if (boundModule && !nativeOwner)
        fault(UnexpectedNativeReleaseCaller, base, ERROR_INVALID_STATE);
    if (boundModule) {
        // Also cover missing-deinit-export / direct shared-helper cleanup. Do
        // not rely on GetProcAddress having returned our deinit wrapper. The
        // failed-init path has ModuleBound and no admitted session/debt.
        const Word verdict = state.callbacks.before_cleanup(state.callbacks.context, base);
        if (verdict != bf2oe_ai_session::Ok) fault(CleanupAdmission, base, verdict);
    }
    // Extra session-reference release uses its saved direct FreeLibrary and
    // never comes through this observer / never produces a native receipt.
    state.operations.setError(incomingError);
    const BOOL result = state.operations.freeLibrary(module);
    const DWORD nativeError = state.operations.lastError();
    if (boundModule) {
        if (!result) fault(NativeReleaseFailed, base, nativeError);
        HMODULE observed = nullptr;
        state.operations.setError(ERROR_SUCCESS);
        const BOOL found = state.operations.moduleFromAddress(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(base)), &observed);
        const DWORD queryError = state.operations.lastError();
        // FreeLibrary success alone is not an unload proof. A remaining mapping
        // retains the bound generation; never erase it or invent a new nonce.
        if (found || observed) fault(NativeStillLoaded, base, queryError);
        if (queryError != ERROR_MOD_NOT_FOUND) fault(NativeAbsenceUnproven, base, queryError);
        const Word receipt = state.callbacks.module_absent(state.callbacks.context, base);
        if (receipt != bf2oe_ai_session::Ok) fault(NativeAbsenceReceipt, base, receipt);
        state.initModule = 0;
        state.init = nullptr;
        state.deinitModule = 0;
        state.deinit = nullptr;
    }
    state.operations.setError(nativeError);
    return result;
}
}

extern "C" unsigned char __fastcall BF2OE_AiNativeCleanupShim(void* owner, void*) {
    using namespace bf2oe_ai_receipts;
    if (!state.configured || !state.cleanup) fault(BadCleanupTrampoline, 0, ERROR_INVALID_STATE);
    // Exact 80F4D0 owner representation: owner+8 -> { HMODULE, AI object }.
    // Stock dereferences these fields immediately; no guessed vtable ABI here.
    const DWORD incomingError = state.operations.lastError();
    const Word* storage = *reinterpret_cast<const Word* const*>(
        static_cast<const unsigned char*>(owner) + 8);
    const Word module = storage[0];
    const Word verdict = state.callbacks.before_cleanup(state.callbacks.context, module);
    if (verdict != bf2oe_ai_session::Ok) fault(CleanupAdmission, module, verdict);
    // Executes relocated 56 8B F1 8B 46 08, then 80F4D6. Neither destruction nor
    // deinit/FreeLibrary is skipped. The native bool and thiscall ABI survive.
    state.operations.setError(incomingError);
    return state.cleanup(owner);
}

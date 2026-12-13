#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include "../core/ai_session_abi.hpp"
namespace bf2oe_ai_product {
// All strings are process-lifetime host storage. commandLine is mutable for
// CreateProcessW. launcher is the packaged interpreter, never a shell command.
struct LaunchConfig { const WCHAR* launcher; WCHAR* commandLine; const WCHAR* directory;
    const WCHAR* eventPipe; const WCHAR* commandPipe;
    void (__cdecl* log)(const char* stage,bf2oe_ai_session::Word error);
    void (__cdecl* clearRoute)(bf2oe_ai_session::Word module);
    void (__cdecl* faultNotice)(bf2oe_ai_session::Word stage,bf2oe_ai_session::Word module,bf2oe_ai_session::Word error);
};
typedef FARPROC (WINAPI* Resolve)(HMODULE,LPCSTR);
bool prepare_runtime(HMODULE main,HMODULE kernel,Resolve resolve,const LaunchConfig& launch) noexcept;
bool start_controller() noexcept;
}
extern "C" bf2oe_ai_session::Word BF2OEAiSessionBindVerified(
    bf2oe_ai_session::Word version,bf2oe_ai_session::Word base,bf2oe_ai_session::Word bytes,
    bf2oe_ai_session::Word anchor,bf2oe_ai_session::ModuleToken* out) noexcept;
extern "C" bf2oe_ai_session::Word BF2OEAiSessionSnapshot(bf2oe_ai_session::Word version,
    bf2oe_ai_session::Word bytes,bf2oe_ai_session::Snapshot* out) noexcept;

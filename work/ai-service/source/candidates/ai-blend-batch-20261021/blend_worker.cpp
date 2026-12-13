// Isolated EXE2907 native-byte replay. This program never opens the game process.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <stdexcept>
#include <string>
#include <io.h>
#include <fcntl.h>
#include "kernel_bytes.h"

using U = uint32_t;
static constexpr U MAGIC = 0x424c4e44;
struct Item { U value[8]; };
struct Node { U id, cw, factor; bool hasbase; U base[7]; std::vector<Item> items; };
struct Output { U id, value[7], thread; };
static_assert(sizeof(Output) == 36, "wire layout");
static bool valid_cw(U v) { return v <= 0xffff && (v & 0x3f) == 0x3f &&
    (v & 0xe0c0) == 0x40 && (v & 0x300) != 0x100; }

struct Kernels {
    unsigned char* page = nullptr;
    HMODULE crt = nullptr;
    Kernels() {
        crt = LoadLibraryExW(L"G:\\BF2\\MSVCR71.dll", nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!crt) throw std::runtime_error("cannot load verified-path MSVCR71.dll");
        const auto acos_fn = GetProcAddress(crt, "_CIacos");
        if (!acos_fn) throw std::runtime_error("MSVCR71 _CIacos missing");
        page = static_cast<unsigned char*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!page) throw std::runtime_error("kernel allocation failed");
        std::memcpy(page, slerp_bytes, sizeof slerp_bytes);
        std::memcpy(page + 0x200, clamp_bytes, sizeof clamp_bytes);
        std::memcpy(page + 0x300, constant_bytes, sizeof constant_bytes);
        std::memcpy(page + 0x400, lerp_bytes, sizeof lerp_bytes);
        std::memcpy(page + 0x500, final_lerp_bytes, sizeof final_lerp_bytes);
        const U pointer_slot = reinterpret_cast<U>(page + 0x318);
        const U function = reinterpret_cast<U>(acos_fn);
        page[0x240] = 0xff; page[0x241] = 0x25;
        std::memcpy(page + 0x242, &pointer_slot, 4);
        std::memcpy(page + 0x318, &function, 4);
        for (const auto& p : constant_patches) {
            const U address = reinterpret_cast<U>(page + p.destination);
            std::memcpy(page + p.offset, &address, 4);
        }
        for (const auto& p : call_patches) {
            const U displacement = p.destination - p.offset - 4;
            std::memcpy(page + p.offset, &displacement, 4);
        }
        DWORD old = 0;
        if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) ||
            !FlushInstructionCache(GetCurrentProcess(), page, 0x1000))
            throw std::runtime_error("kernel executable protection failed");
    }
    ~Kernels() { if (page) VirtualFree(page, 0, MEM_RELEASE); if (crt) FreeLibrary(crt); }
};

__declspec(naked) static void __cdecl slerp(U*, const U*, const U*, U, void*) {
    __asm {
        push ebp
        mov ebp, esp
        push dword ptr [ebp+20]
        push dword ptr [ebp+16]
        push dword ptr [ebp+12]
        mov ecx, [ebp+8]
        call dword ptr [ebp+24]
        pop ebp
        ret
    }
}
__declspec(naked) static void __cdecl frame_call(void*, void*, const void*) {
    __asm {
        push ebp
        push ebx
        mov eax, [esp+12]
        mov ebp, [esp+16]
        mov ebx, [esp+20]
        call eax
        pop ebx
        pop ebp
        ret
    }
}
__declspec(noinline) static bool below_one(U bits) {
    const U one = 0x3f800000;
    unsigned short status = 0;
    __asm {
        fld bits
        fcomp one
        fnstsw status
    }
    return (status & 0x4500) == 0x100;
}
static void position(U* out, const U* old, const U* sample, U weight,
                     const U* base, bool final, unsigned char* kernels) {
    unsigned char storage[0x180] = {};
    auto* f = storage + 0x120;
    std::memcpy(f - 0x0c, old, 12);
    if (!final) {
        std::memcpy(f - 0x38, sample, 12);
        std::memcpy(f - 0x14, &weight, 4);
        frame_call(kernels + 0x400, f, nullptr);
    } else {
        std::memcpy(f - 0x10, &weight, 4);
        frame_call(kernels + 0x500, f, base + 2);
    }
    std::memcpy(out, f - 0x0c, 12);
}
__declspec(noinline) static Output execute(const Node& node, unsigned char* kernels) {
    unsigned char environment[108];
    unsigned short cw = static_cast<unsigned short>(node.cw), final_cw = 0, status = 0;
    Output out = {}; out.id = node.id; out.thread = GetCurrentThreadId();
    __asm {
        fnsave environment
        fldcw cw
    }
    std::memcpy(out.value, node.items[0].value, 28);
    for (size_t i = 1; i < node.items.size(); ++i) {
        const auto& item = node.items[i];
        if (below_one(item.value[7])) {
            U q[4], p[3];
            slerp(q, out.value, item.value, item.value[7], kernels);
            position(p, out.value + 4, item.value + 4, item.value[7], nullptr, false, kernels);
            std::memcpy(out.value, q, 16); std::memcpy(out.value + 4, p, 12);
        } else std::memcpy(out.value, item.value, 28);
    }
    if (below_one(node.factor)) {
        U q[4], p[3];
        slerp(q, node.base, out.value, node.factor, kernels);
        position(p, out.value + 4, nullptr, node.factor, node.base + 4, true, kernels);
        std::memcpy(out.value, q, 16); std::memcpy(out.value + 4, p, 12);
    }
    __asm {
        fnstcw final_cw
        fnstsw status
        frstor environment
    }
    if (final_cw != cw || (status & 0x3800) != 0)
        throw std::runtime_error("node x87 control/stack preservation failed");
    return out;
}

class Pool {
    std::mutex mutex;
    std::condition_variable work, complete;
    std::vector<std::thread> threads;
    unsigned generation = 0, finished = 0, active = 1;
    bool stop = false;
    const std::vector<Node>* nodes = nullptr;
    std::vector<Output>* results = nullptr;
    unsigned char* code;
    std::string error;
    void loop(unsigned ordinal) {
        unsigned seen = 0;
        for (;;) {
            std::unique_lock<std::mutex> lock(mutex);
            work.wait(lock, [&] { return stop || generation != seen; });
            if (stop) return;
            seen = generation;
            const auto* input = nodes; auto* output = results; const auto count = active;
            lock.unlock();
            try {
                if (ordinal < count) for (size_t i = ordinal; i < input->size(); i += count)
                    (*output)[i] = execute((*input)[i], code);
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> guard(mutex); error = e.what();
            }
            lock.lock(); ++finished; complete.notify_one();
        }
    }
public:
    explicit Pool(unsigned char* p) : code(p) {
        for (unsigned i = 0; i < 4; ++i) threads.emplace_back([this, i] { loop(i); });
    }
    ~Pool() {
        { std::lock_guard<std::mutex> lock(mutex); stop = true; }
        work.notify_all(); for (auto& t : threads) t.join();
    }
    void run(const std::vector<Node>& in, std::vector<Output>& out, unsigned count) {
        std::unique_lock<std::mutex> lock(mutex);
        nodes = &in; results = &out; active = count; finished = 0; error.clear(); ++generation;
        work.notify_all(); complete.wait(lock, [&] { return finished == 4; });
        if (!error.empty()) throw std::runtime_error(error);
    }
};
static void read_words(U* out, size_t count) {
    if (std::fread(out, 4, count, stdin) != count) throw std::runtime_error("truncated request");
}
int main() {
    _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
    try {
        Kernels kernels; Pool pool(kernels.page);
        for (;;) {
            U header[4]; const size_t got = std::fread(header, 4, 4, stdin);
            if (!got && std::feof(stdin)) break;
            if (got != 4 || header[0] != MAGIC || header[1] != 1 ||
                (header[2] != 1 && header[2] != 2 && header[2] != 4) || header[3] > 512)
                throw std::runtime_error("invalid request header");
            std::vector<Node> nodes; nodes.reserve(header[3]);
            for (U i = 0; i < header[3]; ++i) {
                U h[5]; read_words(h, 5);
                if (!valid_cw(h[1]) || h[2] < 1 || h[2] > 32 || h[3] > 1)
                    throw std::runtime_error("invalid node shape/control word");
                Node n; n.id = h[0]; n.cw = h[1]; n.factor = h[4]; n.hasbase = h[3] != 0;
                read_words(n.base, 7); n.items.resize(h[2]);
                for (auto& item : n.items) read_words(item.value, 8);
                if (below_one(n.factor) && !n.hasbase) throw std::runtime_error("final blend requires base");
                nodes.push_back(std::move(n));
            }
            std::vector<Output> results(nodes.size()); pool.run(nodes, results, header[2]);
            if (std::fwrite(header, 4, 4, stdout) != 4 ||
                std::fwrite(results.data(), sizeof(Output), results.size(), stdout) != results.size() ||
                std::fflush(stdout) != 0) throw std::runtime_error("response write failed");
        }
    } catch (const std::exception& e) { std::fprintf(stderr, "blend_worker: %s\n", e.what()); return 2; }
    return 0;
}

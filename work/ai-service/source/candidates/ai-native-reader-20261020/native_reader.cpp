#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using U = uint32_t;
using Q = uint64_t;
static std::string escape(const std::string& s) {
    std::ostringstream o; o << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o << '\\' << c;
        else if (c < 32) o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << unsigned(c);
        else o << c;
    }
    o << '"'; return o.str();
}
static Q number(const char* s) {
    std::string text(s); if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) throw std::runtime_error("invalid decimal argument");
    size_t used = 0; Q value = std::stoull(text, &used); if (used != text.size()) throw std::runtime_error("invalid decimal argument"); return value;
}
static U narrow(Q x) { if (x > UINT32_MAX) throw std::runtime_error("argument outside x86 range"); return static_cast<U>(x); }
static Q qpc() { LARGE_INTEGER x{}; if (!QueryPerformanceCounter(&x)) throw std::runtime_error("QueryPerformanceCounter failed"); return static_cast<Q>(x.QuadPart); }
struct Target {
    HANDLE handle = nullptr; U exe, size, ai; Q creation;
    Target(U pid, Q created, U executable, U executableSize, U aidll) : exe(executable), size(executableSize), ai(aidll), creation(created) {
        if (!pid || exe < 0x10000 || ai < 0x10000 || !size || Q(exe)+size > UINT32_MAX || Q(exe)+0x4AC534 > UINT32_MAX || Q(ai)+0x160F10 > UINT32_MAX) throw std::runtime_error("invalid target layout");
        handle = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!handle) throw std::runtime_error("read-only OpenProcess failed");
        try { alive(); } catch (...) { CloseHandle(handle); handle = nullptr; throw; }
    }
    ~Target() { if (handle) CloseHandle(handle); }
    void alive() const {
        FILETIME c{},e{},k{},u{};
        if (!GetProcessTimes(handle,&c,&e,&k,&u) || ((Q(c.dwHighDateTime)<<32)|c.dwLowDateTime) != creation || e.dwLowDateTime || e.dwHighDateTime) throw std::runtime_error("target exited or creation identity changed");
    }
};
struct Metrics {
    Q calls=0, bytes=0, failed=0, attempts=0, successes=0, fallback=0;
    std::string json() const { std::ostringstream o; o << "{\"calls\":" << calls << ",\"requested_bytes\":" << bytes << ",\"failed_calls\":" << failed << '}'; return o.str(); }
};
struct Capture {
    Target& t; Metrics m;
    explicit Capture(Target& target) : t(target) {}
    std::vector<unsigned char> read(Q address, size_t count) {
        if (!count || count > 4096 || address < 0x10000 || address > Q(UINT32_MAX)-count) throw std::runtime_error("invalid bounded read");
        ++m.calls; m.bytes += count;
        std::vector<unsigned char> data(count); SIZE_T received=0;
        if (!ReadProcessMemory(t.handle, reinterpret_cast<void*>(static_cast<uintptr_t>(address)), data.data(), count, &received) || received != count) { ++m.failed; throw std::runtime_error("unreadable field"); }
        return data;
    }
    static U at(const std::vector<unsigned char>& d, size_t offset=0) { U x; std::memcpy(&x,d.data()+offset,4); return x; }
    U u(Q address) { return at(read(address,4)); }
    std::vector<unsigned char> fields(U p, size_t span, const std::vector<std::pair<size_t,size_t>>& wanted) {
        ++m.attempts;
        try { auto block=read(p,span); ++m.successes; return block; }
        catch (const std::runtime_error& e) {
            if (std::string(e.what()) != "unreadable field") throw;
            ++m.fallback; std::vector<unsigned char> result(span);
            for (const auto& field : wanted) { auto data=read(Q(p)+field.first,field.second); std::memcpy(result.data()+field.first,data.data(),field.second); }
            return result;
        }
    }
    std::array<U,4> player(U p) { auto b=fields(p,0xDC,{{0,4},{0xB8,4},{0xD8,4},{0x80,4}}); return {at(b),at(b,0xB8),at(b,0xD8),at(b,0x80)}; }
    std::pair<std::vector<unsigned char>,std::vector<unsigned char>> owner(U p) {
        auto b=fields(p,0xC4,{{0,8},{0xB8,12}}); return {{b.begin(),b.begin()+8},{b.begin()+0xB8,b.begin()+0xC4}};
    }
    std::string run(U epoch,U sequence,Q started) {
        const U manager=u(Q(t.ai)+0x160F0C);
        if (!manager || u(manager) != t.ai+0x13EFD0) throw std::runtime_error("manager unavailable or mismatched");
        const auto bounds=read(Q(manager)+0x24,8); const U begin=at(bounds),end=at(bounds,4);
        if (!begin || end < begin || (end-begin)%4 || begin%4) throw std::runtime_error("invalid roster bounds");
        const U count=(end-begin)/4; if (count < 1 || count > 256) throw std::runtime_error("roster count outside capacity");
        const auto slots=read(begin,size_t(count)*4); std::vector<std::string> rows; std::map<std::string,U> rejected;
        for (U slot=0;slot<count;++slot) {
            const U holder=at(slots,size_t(slot)*4); if (!holder) continue;
            try {
                const U bot=u(holder), botvp=t.ai+0x13D1B0;
                if (u(bot) != botvp) throw std::runtime_error("botmain mismatch");
                const U adapter=u(Q(bot)+0xB0), p=u(Q(adapter)+4), pvp=t.exe+0x4AC530;
                const auto pf=player(p); if (pf[0] != pvp) throw std::runtime_error("player mismatch");
                const U index=pf[1],team=pf[2],controlled=pf[3],own=u(Q(controlled)+4);
                const auto of=owner(own); const U vp=at(of.first),flags=at(of.first,4);
                if (vp < t.exe || Q(vp) >= Q(t.exe)+t.size || vp%4 || flags&0x20 || (flags&0x00088000)==0x00080000) throw std::runtime_error("position cache unavailable");
                if (u(Q(vp)+0x68) != t.exe+0x31DB10) throw std::runtime_error("position getter mismatch");
                std::array<float,3> xyz{}; std::memcpy(xyz.data(),of.second.data(),12);
                for (float x:xyz) if (!std::isfinite(x) || std::abs(x)>1e6f) throw std::runtime_error("invalid position");
                bool stable = u(Q(t.ai)+0x160F0C)==manager && read(Q(manager)+0x24,8)==bounds && u(Q(begin)+slot*4)==holder && u(holder)==bot && u(bot)==botvp && u(Q(bot)+0xB0)==adapter && u(Q(adapter)+4)==p;
                if (stable) stable=player(p)==pf;
                if (stable) stable=u(Q(controlled)+4)==own;
                if (stable) { const auto again=owner(own); stable=again.first==of.first && u(Q(vp)+0x68)==t.exe+0x31DB10 && again.second==of.second; }
                if (!stable) throw std::runtime_error("identity or position changed");
                std::ostringstream key; key << std::uppercase << std::hex << std::setfill('0') << std::setw(8) << bot << '|' << std::setw(8) << adapter << '|' << std::setw(8) << p << '|' << std::dec << index << '|' << std::hex << std::setw(8) << controlled << '|' << std::setw(8) << own;
                std::ostringstream row; row << std::setprecision(17) << "{\"source_key\":" << escape(key.str()) << ",\"sample_valid\":true,\"position_xyz\":[" << static_cast<double>(xyz[0]) << ',' << static_cast<double>(xyz[1]) << ',' << static_cast<double>(xyz[2]) << "],\"player_index_raw\":" << index << ",\"team_raw\":" << team << ",\"host_chain\":{\"roster_ordinal\":" << slot << ",\"roster_holder\":" << holder << ",\"botmain\":" << bot << ",\"adapter\":" << adapter << ",\"player\":" << p << ",\"controlled_holder\":" << controlled << ",\"controlled_owner\":" << own << "}}"; rows.push_back(row.str());
            } catch (const std::runtime_error& e) { ++rejected[e.what()]; }
        }
        if (u(Q(t.ai)+0x160F0C)!=manager || u(manager)!=t.ai+0x13EFD0 || read(Q(manager)+0x24,8)!=bounds || read(begin,size_t(count)*4)!=slots) throw std::runtime_error("roster changed during capture");
        const Q ended=qpc();
        std::ostringstream o; o << "{\"record\":\"capture\",\"scope\":\"EXTERNAL_NATIVE_RAW_CAPTURE\",\"epoch\":" << epoch << ",\"sequence\":" << sequence << ",\"capture_start_qpc\":" << started << ",\"capture_end_qpc\":" << ended << ",\"entities\":[";
        bool first=true; for(const auto& r:rows) { if (!first) o << ','; first=false; o << r; }
        o << "],\"producer_rejected\":{"; first=true; for(const auto& r:rejected) { if (!first) o << ','; first=false; o << escape(r.first) << ':' << r.second; }
        o << "},\"capture_read_metrics\":" << m.json() << ",\"bulk_read_metrics\":{\"bulk_attempts\":" << m.attempts << ",\"bulk_successes\":" << m.successes << ",\"fallback_groups\":" << m.fallback << "}}"; return o.str();
    }
};
int main(int argc,char** argv) {
    try {
        if (argc!=6) throw std::runtime_error("usage: native_reader pid creation_ticks exe_base exe_size aidll_base");
        const U pid=narrow(number(argv[1])); Target target(pid,number(argv[2]),narrow(number(argv[3])),narrow(number(argv[4])),narrow(number(argv[5])));
        LARGE_INTEGER frequency{}; if (!QueryPerformanceFrequency(&frequency)) throw std::runtime_error("QPC frequency unavailable");
        std::cout << "{\"record\":\"ready\",\"scope\":\"EXTERNAL_NATIVE_RAW_CAPTURE\",\"pid\":" << pid << ",\"creation_ticks\":" << target.creation << ",\"qpc_frequency\":" << frequency.QuadPart << "}" << std::endl;
        std::string line;
        while(std::getline(std::cin,line)) {
            std::istringstream input(line); std::string a,b,extra;
            if (!(input>>a>>b) || input>>extra) throw std::runtime_error("invalid request protocol");
            const U epoch=narrow(number(a.c_str())),sequence=narrow(number(b.c_str())); if (!epoch || !sequence) throw std::runtime_error("invalid batch identity");
            target.alive(); Capture capture(target); const Q started=qpc(); std::string result;
            try { result=capture.run(epoch,sequence,started); }
            catch(const std::runtime_error& e) { std::ostringstream o; o << "{\"record\":\"capture_error\",\"scope\":\"EXTERNAL_NATIVE_RAW_CAPTURE\",\"epoch\":" << epoch << ",\"sequence\":" << sequence << ",\"error\":" << escape(e.what()) << ",\"capture_start_qpc\":" << started << ",\"capture_end_qpc\":" << qpc() << ",\"capture_read_metrics\":" << capture.m.json() << '}'; result=o.str(); }
            target.alive(); std::cout << result << std::endl;
        }
        if (!std::cin.eof()) throw std::runtime_error("stdin transport failed");
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << std::endl; return 1; }
}

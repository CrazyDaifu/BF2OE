// EXE2907 RVA3210E0 byte replay, isolated process only. No BF2 process access.
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
#include <fstream>
#include <stdexcept>
#include "kernel_bytes.h"
static const float constants[3] = {4.0f,0.0f,0.5f};
struct Input { uint32_t words[10]; };
struct Output { uint32_t al, out1, out2; };
static bool valid_cw(uint32_t value) {
    // Require all exceptions masked, reserved bits conventional, and valid precision.
    return value <= 0xffff && (value & 0x3f)==0x3f &&
        (value & 0xe0c0)==0x0040 && (value & 0x0300)!=0x0100;
}
__declspec(noinline) static Output execute(const Input& input, void* code) {
    unsigned char environment[108];
    uint32_t output1=input.words[7], output2=input.words[8];
    uint32_t result=0, ebx_after=0, esi_after=0, edi_after=0;
    uint32_t before_sp=0, after_sp=0, before_bp=0, after_bp=0;
    uint16_t requested=static_cast<uint16_t>(input.words[9]);
    uint16_t actual_cw=0, status=0;
    double sentinel=0, expected=12345.5;
    const uint32_t* data=input.words;
    __asm {
        fnsave environment
        fldcw requested
        fld expected
        mov before_sp, esp
        mov before_bp, ebp
        mov ebx, 13579bdfh
        mov esi, 2468ace0h
        mov edi, 0badc0deh
        lea eax, output2
        push eax
        lea eax, output1
        push eax
        mov eax, data
        push dword ptr [eax+24]
        mov ecx, eax
        lea edx, [eax+12]
        call code
        mov result, eax
        mov ebx_after, ebx
        mov esi_after, esi
        mov edi_after, edi
        mov after_sp, esp
        mov after_bp, ebp
        fnstcw actual_cw
        fstp sentinel
        fnstsw status
        frstor environment
    }
    if(before_sp!=after_sp || before_bp!=after_bp || ebx_after!=0x13579bdf ||
       esi_after!=0x2468ace0 || edi_after!=0x0badc0de || actual_cw!=requested ||
       sentinel!=expected || (status & 0x3800)!=0)
        throw std::runtime_error("native replay ABI/x87 preservation failed");
    return {result & 255, output1, output2};
}
static std::vector<unsigned char> load(const char* name) {
    std::ifstream stream(name,std::ios::binary | std::ios::ate);
    if(!stream) throw std::runtime_error("cannot open input");
    const auto length=stream.tellg();
    if(length<12 || length>12+static_cast<std::streamoff>(1000000)*40)
        throw std::runtime_error("invalid input length");
    std::vector<unsigned char> result(static_cast<size_t>(length));
    stream.seekg(0);stream.read(reinterpret_cast<char*>(result.data()),length);
    if(!stream)throw std::runtime_error("input read failed");
    return result;
}
int main(int argc, char** argv) {
    if(argc!=3){std::fprintf(stderr,"usage: numeric_worker.exe input.bin output.bin\n");return 2;}
    unsigned char* code=nullptr;
    try {
        const auto bytes=load(argv[1]);uint32_t count=0;
        if(std::memcmp(bytes.data(),"BF2NUM01",8)!=0)throw std::runtime_error("input magic mismatch");
        std::memcpy(&count,bytes.data()+8,4);
        if(count>1000000 || bytes.size()!=12+static_cast<size_t>(count)*sizeof(Input))
            throw std::runtime_error("input count/length mismatch");
        for(uint32_t i=0;i<count;++i) {
            uint32_t cw; std::memcpy(&cw,bytes.data()+12+static_cast<size_t>(i)*40+36,4);
            if(!valid_cw(cw))throw std::runtime_error("unsupported x87 control word");
        }
        code=static_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(kernel_bytes),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
        if(!code)throw std::runtime_error("VirtualAlloc failed");
        std::memcpy(code,kernel_bytes,sizeof(kernel_bytes));
        for(const auto& patch: constant_patches) {
            uint32_t address=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&constants[patch.index]));
            std::memcpy(code+patch.offset,&address,4);
        }
        DWORD old=0;
        if(!VirtualProtect(code,sizeof(kernel_bytes),PAGE_EXECUTE_READ,&old) ||
           !FlushInstructionCache(GetCurrentProcess(),code,sizeof(kernel_bytes)))
            throw std::runtime_error("executable page protection failed");
        std::vector<Output> results;results.reserve(count);
        for(uint32_t i=0;i<count;++i) {
            Input input;std::memcpy(&input,bytes.data()+12+static_cast<size_t>(i)*40,sizeof input);
            results.push_back(execute(input,code));
        }
        std::ofstream output(argv[2],std::ios::binary|std::ios::trunc);
        output.write("BF2OUT01",8);output.write(reinterpret_cast<const char*>(&count),4);
        output.write(reinterpret_cast<const char*>(results.data()),static_cast<std::streamsize>(results.size()*sizeof(Output)));
        output.close();if(!output)throw std::runtime_error("output write failed");
        VirtualFree(code,0,MEM_RELEASE);return 0;
    } catch(const std::exception& error) {
        if(code)VirtualFree(code,0,MEM_RELEASE);
        std::fprintf(stderr,"numeric_worker: %s\n",error.what());return 1;
    }
}


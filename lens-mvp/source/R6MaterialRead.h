#pragma once
#include "R6DrawScope.h"
#include <windows.h>

namespace r6bridge {
inline bool AsciiAlpha(const unsigned char* p) {
    static const unsigned char expected[5] = {'a','l','p','h','a'};
    for (unsigned i = 0; i != 5; ++i) {
        unsigned char c = p[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + ('a'-'A'));
        if (c != expected[i]) return false;
    }
    return true;
}
inline MaterialSnapshot ReadMaterial(const Identity& identity,
                                     uintptr_t geometry, uintptr_t record) {
    MaterialSnapshot r = {MaterialClass::Unknown, MaterialReason::NoIdentity, 0, 0};
    if (!(identity.boundExactR6||identity.boundExactA8) || !identity.rendererBase) return r;
    __try {
        if (!geometry || !record || *reinterpret_cast<const uint32_t*>(record) != geometry) {
            r.reason = MaterialReason::BadRecord; return r;
        }
        if (*reinterpret_cast<const uint32_t*>(geometry) != identity.rendererBase + 0x21A6CC) {
            r.reason = MaterialReason::GeometryType; return r;
        }
        uintptr_t parent = *reinterpret_cast<const uint32_t*>(geometry + 8);
        if (!parent) { r.reason = MaterialReason::OldFormat; return r; }
        r.format = *reinterpret_cast<const uint32_t*>(parent + 0xA8);
        if (r.format < 5) { r.reason = MaterialReason::OldFormat; return r; }
        r.alpha = *reinterpret_cast<const uint32_t*>(geometry + 0x160);
        if (r.alpha != 1) {
            r.classification = MaterialClass::KnownReject;
            r.reason = MaterialReason::AlphaMismatch; return r;
        }
        uintptr_t material = *reinterpret_cast<const uint32_t*>(geometry + 0x0C);
        if (!material || *reinterpret_cast<const uint32_t*>(material) != identity.rendererBase + 0x220C94) {
            r.reason = MaterialReason::MaterialType; return r;
        }
        uint32_t length = *reinterpret_cast<const uint32_t*>(material + 0x1C);
        uint32_t capacity = *reinterpret_cast<const uint32_t*>(material + 0x20);
        if (length > capacity || (capacity < 16 && capacity != 15)) {
            r.reason = MaterialReason::StringLayout; return r;
        }
        uintptr_t data = material + 0x0C;
        if (capacity >= 16) data = *reinterpret_cast<const uint32_t*>(data);
        if (!data) { r.reason = MaterialReason::StringLayout; return r; }
        r.techniqueLength=length;
        for(uint32_t i=0;i<length&&i<31;++i){
            const auto c=*reinterpret_cast<const unsigned char*>(data+i);
            r.technique[i]=c>=32&&c<127?char(c):'?';
        }
        if (length != 5) {
            r.classification = MaterialClass::KnownReject;
            r.reason = MaterialReason::TechniqueMismatch; return r;
        }
        // Probe exactly five bytes; no c_str, termination scan, hash, effect
        // technique call, lowercase mutation, or borrowed pointer escapes.
        if (!AsciiAlpha(reinterpret_cast<const unsigned char*>(data))) {
            r.classification = MaterialClass::KnownReject;
            r.reason = MaterialReason::TechniqueMismatch; return r;
        }
        r.classification = MaterialClass::Eligible;
        r.reason = MaterialReason::None; return r;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR) ?
                 EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        r.classification = MaterialClass::Unknown;
        r.reason = MaterialReason::ReadFault; return r;
    }
}
}

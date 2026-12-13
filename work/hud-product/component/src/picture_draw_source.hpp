#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace hudpicturesource {

enum class Status : uint32_t {
    Unknown, Primary, Secondary, NotPicture, InvalidStack, Unreadable,
    UnsupportedCaller, Inconsistent, Limit
};

struct Evidence {
    Status status = Status::Unknown;
    uint32_t frames = 0;
    uint32_t appendReturn = 0;
    uint32_t appendPacket = 0;
    uint32_t dispatchFrame = 0;
    uint32_t pictureFrame = 0;
    uint32_t dispatchReturn = 0;
    uint32_t node = 0;
    uint32_t texture = 0;
    uint32_t sourceRect = 0;
    uint32_t picturePacket = 0;
    uint32_t pictureClip = 0;
    uint32_t appendClip = 0;
    uint32_t source[5]{};
    uint32_t clip[4]{};
    bool clipReadable = false;
    bool appendClipReadable = false;
    bool directPacket = false;
    bool sourceCoversCanvas = false;
};

inline bool coversCanvas(const uint32_t* words) noexcept {
    float rect[4];
    std::memcpy(rect, words, sizeof rect);
    for (float value : rect) if (!std::isfinite(value)) return false;
    return rect[0] <= -400.f && rect[1] <= -300.f &&
           double(rect[0]) + rect[2] >= 400. && double(rect[1]) + rect[3] >= 300.;
}

// The paired Transform hook runs after native composition and before the
// child dispatch. The default source is one Picture on the exact base canvas.
// A caller with a proven native sight scope can also nominate authored cover
// overscan. Both paths require complete uploaded geometry at draw admission.
template<class Read>
bool isDirectCanvasPicture(uint32_t exe,uint32_t transform,uint32_t frame,Read& read,
                           bool allowAuthoredOverscan=false) noexcept {
    if(!exe||exe>UINT32_MAX-0x535ec8u-0x6bu||!transform||transform>UINT32_MAX-11u||frame<0x14u)return false;
    uint32_t vtable=0,callback=0,child=0,childType=0,sibling=0,drawable=0,draw=0;
    if(!read(transform,vtable)||vtable!=exe+0x535ec8u||
       !read(vtable+0x54u,draw)||draw!=exe+0x42d340u||
       !read(vtable+0x68u,callback)||callback!=exe+0xd2ab0u||
       !read(transform+8u,child)||!child||child>UINT32_MAX-11u||
       !read(child,childType)||childType!=exe+0x535128u||
       !read(child+4u,sibling)||sibling||!read(child+8u,drawable)||!drawable||
       !read(childType+0x54u,draw)||draw!=exe+0x42bc60u||
       !read(childType+0x68u,callback)||callback!=exe+0x3acab0u)return false;
    constexpr uint32_t canonical[]={0xc3c80000u,0xc3960000u,0x44480000u,0x44160000u};
    uint32_t source[4]{};
    for(unsigned i=0;i<4;++i){
        if(!read(frame-0x14u+4u*i,source[i])||(!allowAuthoredOverscan&&source[i]!=canonical[i]))return false;
    }
    return !allowAuthoredOverscan||coversCanvas(source);
}

// Called only inside the native QuadDrawer append observer, using its saved
// EBP and current thread's stack limits. Both +3 and +6 append paths share
// that EBP. The result identifies the source Picture at this append, not the
// batch selected at a later upload or draw. It cannot authorize placement.
template<class Read>
Evidence inspect(uint32_t appendFrame, uint32_t low, uint32_t high,
                 uint32_t exe, Read& read) noexcept {
    constexpr unsigned frameLimit = 32;
    constexpr uint32_t pictureDraw = 0x3acab0;
    constexpr uint32_t pictureVtable = 0x535128;
    constexpr uint32_t primaryReturn = 0x3acbc1;
    constexpr uint32_t nodeTraversal = 0x42bc60;
    constexpr uint32_t nodeTraversalReturn = 0x42bc83;

    Evidence out;
    auto result = [&](Status status) noexcept { out.status = status; return out; };
    const auto stack = [&](uint32_t address, uint32_t bytes) noexcept {
        return !(address & 3u) && address >= low && address <= high && bytes <= high - address;
    };
    const auto data = [](uint32_t address, uint32_t bytes) noexcept {
        return address && address <= UINT32_MAX - (bytes - 1);
    };
    if (!exe || exe > UINT32_MAX - pictureVtable - 0x68u || low >= high ||
        !stack(appendFrame, 16)) return result(Status::InvalidStack);
    if (!read(appendFrame + 4, out.appendReturn) ||
        !read(appendFrame + 12, out.appendPacket)) return result(Status::Unreadable);
    if (data(out.appendPacket, 4))
        out.appendClipReadable = read(out.appendPacket, out.appendClip);

    uint32_t frame = appendFrame;
    for (unsigned i = 0; i < frameLimit; ++i) {
        uint32_t caller = 0, ret = 0;
        if (!stack(frame, 8)) return result(Status::InvalidStack);
        if (!read(frame, caller) || !read(frame + 4, ret)) return result(Status::Unreadable);
        ++out.frames;
        if (ret == exe + 0x3acd00u || ret == exe + 0x3acd98u ||
            ret == exe + 0x3ace2cu || ret == exe + 0x3acec0u) {
            out.dispatchFrame = frame;
            out.pictureFrame = caller;
            out.dispatchReturn = ret;
            // The auxiliary border draws use a different packet, and their
            // caller has already repurposed the original rectangle argument.
            return result(Status::Secondary);
        }
        if (ret != exe + primaryReturn) {
            if (!caller) return result(Status::NotPicture);
            if (caller <= frame || !stack(caller, 8)) return result(Status::InvalidStack);
            frame = caller;
            continue;
        }

        out.dispatchFrame = frame;
        out.pictureFrame = caller;
        out.dispatchReturn = ret;
        // 7ACBBC calls the dispatch with 3 args. [Picture EBP-1B8] is
        // the original ESI, saved before Picture sets ESI=this. Its caller
        // 82BC60 set ESI=this at 82BC70 and holds it across the callback.
        if (!stack(frame, 20) || !stack(caller, 28) ||
            caller - low < 0x1b8u || caller - 0x1b8u < frame + 20u)
            return result(Status::InvalidStack);
        uint32_t pictureCaller = 0, pictureRet = 0, vtable = 0, traversal = 0, callback = 0;
        if (!read(caller, pictureCaller) || !read(caller + 4, pictureRet)) return result(Status::Unreadable);
        if (pictureRet != exe + nodeTraversalReturn) return result(Status::UnsupportedCaller);
        if (pictureCaller < caller + 28u || !stack(pictureCaller, 28))
            return result(Status::InvalidStack);
        if (!read(frame + 12, out.texture) || !read(frame + 16, out.picturePacket) ||
            !read(caller + 16, out.sourceRect) || !read(caller - 0x1b8u, out.node))
            return result(Status::Unreadable);
        if (out.picturePacket != caller - 0x1b0u || !data(out.sourceRect, 20) || !data(out.node, 12))
            return result(Status::Inconsistent);
        uint32_t objectTexture = 0, inputRect = 0;
        if (!read(out.node, vtable) || !read(out.node + 8, objectTexture) ||
            !read(pictureCaller + 16, inputRect)) return result(Status::Unreadable);
        if (vtable != exe + pictureVtable || objectTexture != out.texture || inputRect != out.sourceRect)
            return result(Status::Inconsistent);
        if (!read(vtable + 0x54u, traversal) || !read(vtable + 0x68u, callback) ||
            !read(out.picturePacket, out.pictureClip)) return result(Status::Unreadable);
        if (traversal != exe + nodeTraversal || callback != exe + pictureDraw)
            return result(Status::Inconsistent);
        for (unsigned j = 0; j < 5; ++j)
            if (!read(out.sourceRect + 4 * j, out.source[j])) return result(Status::Unreadable);
        if (data(out.pictureClip, 16)) {
            out.clipReadable = true;
            for (unsigned j = 0; j < 4; ++j)
                if (!read(out.pictureClip + 4 * j, out.clip[j])) out.clipReadable = false;
        }
        // The native code uses another packet in some effect paths. Both
        // pointers are reported, and a copy is never called a direct packet.
        out.directPacket = out.picturePacket == out.appendPacket;
        out.sourceCoversCanvas = coversCanvas(out.source);
        return result(Status::Primary);
    }
    return result(Status::Limit);
}

} // namespace hudpicturesource

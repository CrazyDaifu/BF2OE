#include "../src/picture_draw_source.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <map>

using namespace hudpicturesource;
struct Memory {
    uint32_t exe, append = 0x1100, textureFrame = 0x11a0, contextFrame = 0x1220,
             dispatch = 0x1300, picture = 0x1600, traversal = 0x1690;
    uint32_t node = 0x53000, texture = 0x64000, rect = 0x16f0, clip = 0x1710;
    uint32_t packet = picture - 0x1b0;
    unsigned reads = 0;
    std::map<uint32_t, uint32_t> words;
    explicit Memory(uint32_t base = 0x400000) : exe(base) {
        frame(append, textureFrame, 0x100891c8);
        frame(textureFrame, contextFrame, exe + 0x3ad196);
        frame(contextFrame, dispatch, exe + 0x42d7bf);
        frame(dispatch, picture, exe + 0x3acbc1);
        frame(picture, traversal, exe + 0x42bc83);
        words[append+12] = packet;
        words[dispatch+12] = texture;
        words[dispatch+16] = packet;
        words[picture+16] = rect;
        words[picture-0x1b8] = node;
        words[traversal+16] = rect;
        words[node] = exe+0x535128;
        words[node+8] = texture;
        words[exe+0x535128+0x54] = exe+0x42bc60;
        words[exe+0x535128+0x68] = exe+0x3acab0;
        words[packet] = clip;
        rectangle(rect, -400, -300, 800, 600);
        rectangle(clip, -399, -290, 798, 580);
        words[rect+16] = 0x3f000000;
    }
    void frame(uint32_t address, uint32_t next, uint32_t ret) {
        words[address] = next;
        words[address+4] = ret;
    }
    void rectangle(uint32_t address, float x, float y, float w, float h) {
        const float values[] = {x,y,w,h};
        for (unsigned i = 0; i < 4; ++i)
            std::memcpy(&words[address+4*i], values+i, 4);
    }
    bool operator()(uint32_t address, uint32_t& value) noexcept {
        ++reads;
        const auto found = words.find(address);
        if (found == words.end()) return false;
        value = found->second;
        return true;
    }
    Evidence inspectSource(uint32_t low = 0x1000, uint32_t high = 0x2000) {
        return inspect(append, low, high, exe, *this);
    }
};

int main() {
    for (uint32_t base : {0x400000u, 0x11000000u}) {
        Memory m(base);
        const auto before = m.words;
        auto a = m.inspectSource();
        assert(a.status == Status::Primary && a.frames == 4 && a.node == m.node &&
               a.texture == m.texture && a.sourceRect == m.rect && a.picturePacket == m.packet &&
               a.directPacket && a.sourceCoversCanvas && a.clipReadable &&
               a.appendClipReadable && a.pictureClip == m.clip && a.appendClip == m.clip &&
               a.source[4] == 0x3f000000 && m.words == before);
        const uint32_t transform=0x57000;
        m.words[transform]=base+0x535ec8;
        m.words[transform+8]=m.node;
        m.words[base+0x535ec8+0x54]=base+0x42d340;
        m.words[base+0x535ec8+0x68]=base+0xd2ab0;
        m.words[m.node+4]=0;
        m.rectangle(m.traversal-0x14,-400,-300,800,600);
        assert(isDirectCanvasPicture(base,transform,m.traversal,m));
        assert(isDirectCanvasPicture(base,transform,m.traversal,m,true));
        m.words[m.node+4]=0x58000;
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m));
        m.words[m.node+4]=0;
        m.rectangle(m.traversal-0x14,-399,-300,798,600);
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m));
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m,true));
        // Authored tank sight and box overhang both axes. Their full native
        // rectangles remain candidates only in an explicitly proven sight.
        for (const float top : {-401.f,-400.f}) {
            m.rectangle(m.traversal-0x14,-500,top,1000,800);
            assert(!isDirectCanvasPicture(base,transform,m.traversal,m));
            assert(isDirectCanvasPicture(base,transform,m.traversal,m,true));
        }
        m.words[m.node+4]=0x58000;
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m,true));
        m.words[m.node+4]=0;
        const float partialCovers[][4] = {
            {-399,-400,1000,800}, // misses left
            {-650,-400,1000,800}, // misses right
            {-500,-299,1000,800}, // misses top
            {-500,-501,1000,800}, // misses bottom
        };
        for (const auto& partial : partialCovers) {
            m.rectangle(m.traversal-0x14,partial[0],partial[1],partial[2],partial[3]);
            assert(!isDirectCanvasPicture(base,transform,m.traversal,m,true));
        }
        m.rectangle(m.traversal-0x14,-500,-400,std::numeric_limits<float>::infinity(),800);
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m,true));
        m.rectangle(m.traversal-0x14,-500,-400,1000,800);
        m.words.erase(m.traversal-8);
        assert(!isDirectCanvasPicture(base,transform,m.traversal,m,true));
    }
    {
        Memory m;
        m.rectangle(m.rect, -399, -300, 798, 600);
        const auto a = m.inspectSource();
        assert(a.status == Status::Primary && !a.sourceCoversCanvas);
    }
    {
        Memory m;
        m.words[m.append+12] = 0x56000;
        m.words[0x56000] = 0;
        const auto a = m.inspectSource();
        assert(a.status == Status::Primary && !a.directPacket &&
               a.appendClipReadable && !a.appendClip && a.clipReadable);
    }
    {
        Memory m;
        m.words[m.packet] = 0;
        const auto a = m.inspectSource();
        assert(a.status == Status::Primary && a.directPacket && !a.clipReadable &&
               a.appendClipReadable && !a.appendClip);
    }
    for (uint32_t alternate : {0x3acd00u, 0x3acd98u, 0x3ace2cu, 0x3acec0u}) {
        Memory m;
        m.words[m.dispatch+4] = m.exe+alternate;
        m.words.erase(m.picture+16);
        const auto a = m.inspectSource();
        assert(a.status == Status::Secondary && a.pictureFrame == m.picture && !a.sourceRect);
    }
    for (uint32_t field : {0x130c, 0x1310, 0x1610, 0x1448, 0x53000, 0x53008, 0x16a0, 0x16f0}) {
        Memory m;
        m.words.erase(field);
        assert(m.inspectSource().status == Status::Unreadable);
    }
    {
        Memory m;
        m.words[m.picture+4] = m.exe+0x42bc80;
        assert(m.inspectSource().status == Status::UnsupportedCaller);
    }
    {
        Memory m;
        m.words[m.dispatch+16] = m.packet+0xc0;
        assert(m.inspectSource().status == Status::Inconsistent);
    }
    {
        Memory m;
        m.words[m.node+8] = 0;
        assert(m.inspectSource().status == Status::Inconsistent);
    }
    {
        Memory m;
        m.words[m.textureFrame] = m.append;
        assert(m.inspectSource().status == Status::InvalidStack);
        assert(m.inspectSource(0x1200).status == Status::InvalidStack);
    }
    {
        Memory m;
        m.words[m.textureFrame] = 0;
        assert(m.inspectSource().status == Status::NotPicture);
    }
    {
        Memory m;
        for (unsigned i = 0; i < 32; ++i)
            m.frame(m.append+0x10*i, m.append+0x10*(i+1), 0x55555555);
        assert(m.inspectSource().status == Status::Limit);
        assert(m.reads <= 68);
    }
    std::puts("PASS native Picture append provenance, direct/copy packet, alternate returns and bounded failure");
}

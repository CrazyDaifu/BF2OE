#pragma once
#include <cstdint>

namespace hudanchor {
struct LayoutViewportSize {
 uint32_t width=0,height=0;
 bool valid()const noexcept {return width!=0&&height!=0;}
};

// Native renderer dimensions used by the HUD layout tree. Draw admission
// separately establishes the current D3D viewport and render target.
template<class Read> LayoutViewportSize readHudLayoutViewport(uint32_t exe,Read& read)noexcept {
 constexpr uint32_t rendererRva=0x5a557cu;
 constexpr uint32_t widthOffset=0x24u,heightOffset=0x28u;
 constexpr uint32_t maxDimension=32768;
 uint32_t renderer=0;
 LayoutViewportSize size;
 if(!exe||exe>UINT32_MAX-rendererRva-3u||!read(exe+rendererRva,renderer)||
    !renderer||renderer>UINT32_MAX-heightOffset-3u||
    !read(renderer+widthOffset,size.width)||!read(renderer+heightOffset,size.height)||
    !size.valid()||size.width>maxDimension||size.height>maxDimension)return {};
 return size;
}
}

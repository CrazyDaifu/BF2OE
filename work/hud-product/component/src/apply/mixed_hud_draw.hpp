#pragma once
#include <cstdint>

namespace hudapply {
// Ranges refer to the original uploaded triangle-list vertex order.
struct MixedHudDraw {
    struct Run { uint32_t first=0,vertices=0; bool corrected=false; };
    static constexpr unsigned MaxRuns=8;
    unsigned count=0;
    Run runs[MaxRuns]{};

    bool append(uint32_t first,uint32_t vertices,bool corrected)noexcept {
        if(!vertices||first%3||vertices%3||vertices>UINT32_MAX-first||count>MaxRuns)return false;
        if(!count&&first)return false;
        if(count){
            auto& previous=runs[count-1];
            if(previous.vertices>UINT32_MAX-previous.first||first!=previous.first+previous.vertices)return false;
            if(previous.corrected==corrected){previous.vertices+=vertices;return true;}
        }
        if(count==MaxRuns)return false;
        runs[count++]={first,vertices,corrected};
        return true;
    }

    bool valid(uint32_t totalVertices)const noexcept {
        if(count<2||count>MaxRuns||!totalVertices||totalVertices%3)return false;
        uint32_t end=0;
        for(unsigned i=0;i<count;++i){
            const auto& run=runs[i];
            if(run.first!=end||!run.vertices||run.vertices%3||run.vertices>totalVertices-end||
               (i&&run.corrected==runs[i-1].corrected))return false;
            end+=run.vertices;
        }
        return end==totalVertices;
    }
};
}

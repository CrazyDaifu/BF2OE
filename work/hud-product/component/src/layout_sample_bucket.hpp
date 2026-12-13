#pragma once
#include "layout_interval_receipt.hpp"
#include <cstring>
#include <cmath>
namespace hudlayout {
// Diagnostic coverage ONLY. These buckets do not infer anchors or affect draws.
// Reserve non-Map slots for bottom-negative-X, bottom-positive-X, near-origin,
// and outside-native-domain data; startup/top widgets cannot consume them all.
inline unsigned sampleBucket(const Receipt& r)noexcept {
 if(!r.verticesComplete||!r.uploaded||!r.size)return 4;
 float loX=0,hiX=0,loY=0,hiY=0;bool first=true;
 for(unsigned k=0;k<r.size;++k)for(unsigned i=0;i<r.intervals[k].count;++i){float x,y;
  std::memcpy(&x,&r.intervals[k].words[i][0],4);std::memcpy(&y,&r.intervals[k].words[i][1],4);
  if(!std::isfinite(x)||!std::isfinite(y))return 4;
  if(first){loX=hiX=x;loY=hiY=y;first=false;}else{if(x<loX)loX=x;if(x>hiX)hiX=x;if(y<loY)loY=y;if(y>hiY)hiY=y;}
 }
 if(loX< -401||hiX>401||loY< -301||hiY>301)return 3;
 if(loY>150&&hiX< -150)return 0;
 if(loY>150&&loX>150)return 1;
 if(loX>=-100&&hiX<=100&&loY>=-100&&hiY<=100)return 2;
 return 4;
}
}

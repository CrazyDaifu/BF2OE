#pragma once

namespace WeaponProfile {
// The native weapon registry and crawl payload share this return contract.
enum CrawlOverride {CrawlInherit,CrawlOff,CrawlGrounded,CrawlReplacement};
}

namespace CrawlPolicy {
// The crawl payload uses 1 for the replacement and 2 for original-pose
// ground alignment. A weapon override takes precedence over the global mode.
inline unsigned OverrideMode(WeaponProfile::CrawlOverride mode){
 switch(mode){
 case WeaponProfile::CrawlGrounded:return 2;
 case WeaponProfile::CrawlReplacement:return 1;
 default:return 0;
 }
}

inline unsigned GlobalMode(unsigned mode,unsigned slot){
 return mode==2&&slot==1?2:slot;
}
}

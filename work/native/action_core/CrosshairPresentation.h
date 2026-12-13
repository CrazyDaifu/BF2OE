#pragma once
// Shared presentation policy only. Never change firearm zoom or deviation.
namespace CrosshairPresentation {
static unsigned hipIndex(unsigned authoredHip,bool genericSide,bool fillMissing) {
 return authoredHip==0&&genericSide&&fillMissing?4u:authoredHip;
}
static bool fourTick(unsigned gui) { return gui==4||gui==5||gui==9; }
}

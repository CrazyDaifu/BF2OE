#pragma once

namespace actioninput {
struct ButtonEdges {
 bool wasHeld,pressed,released;
};

// Track the physical state at the caller's existing sampling point. Gesture
// ownership, timing and packet writes remain with its consumer.
inline ButtonEdges sampleButton(bool held,unsigned int& previous) {
 const bool wasHeld=previous!=0;
 previous=held;
 return {wasHeld,held&&!wasHeld,!held&&wasHeld};
}
}

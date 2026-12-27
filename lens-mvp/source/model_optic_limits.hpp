#pragma once
namespace bf2oe_model {
// Upload budgets, independent of the user's screen-space extent limit.
// Dense records only enter the direct sheet classifier, never split_axes.
constexpr unsigned vertexLimit=512,faceLimit=768;
constexpr unsigned denseVertices=2048,denseFaces=4096,denseBudget=8192;
}

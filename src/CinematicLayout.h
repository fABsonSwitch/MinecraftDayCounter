#pragma once
#include <algorithm>
namespace cs_compat {
struct Position {float x,y;};
inline Position bottomCenter(float width,float height,float drawWidth,float drawHeight) noexcept {
 return {std::max(0.f,(width-drawWidth)*.5f),std::max(0.f,height-drawHeight-height*.03f)};
}
}

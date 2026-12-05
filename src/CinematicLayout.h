#pragma once
#include "day_core.h"
namespace daycounter {
inline Layout cinematicPlacement(Layout original,float w,float h,float dw,float dh){
 if(!(w>0&&h>0&&dw>0&&dh>0)||!std::isfinite(w+h+dw+dh))return original;
 return {std::clamp((w-dw)*.5f,0.f,std::max(0.f,w-dw)),
         std::clamp(h-dh-h*.05f,0.f,std::max(0.f,h-dh)),original.s};
}
}

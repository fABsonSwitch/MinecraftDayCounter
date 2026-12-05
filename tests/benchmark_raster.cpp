#include "raster_core.h"
#include <chrono>
#include <iostream>
#include <algorithm>
int main(){using namespace daycounter;using C=std::chrono::steady_clock;constexpr int w=750,h=240;Masks m{w,h,std::vector<std::uint8_t>(w*h),{}};RasterWorkspace ws;Bitmap out;for(int y=55;y<182;++y)for(int x=55;x<695;++x)if(x%100<20||(y%60<18&&x%100<75))m.fill[y*w+x]=(x%100==0||y==55)?128:255;std::vector<double> timings;std::uint64_t hash=1469598103934665603ULL;for(int j=0;j<6;++j){auto start=C::now();for(int i=0;i<30;++i){dilateInto(m.fill,w,h,12,m.edge,ws);composeInto(m,{0,6},.5f,i%2?0xffffff:0xff0000,out);}auto end=C::now();if(j)timings.push_back(std::chrono::duration<double,std::milli>(end-start).count()/30);}for(auto x:out.rgba)hash=(hash^x)*1099511628211ULL;std::sort(timings.begin(),timings.end());std::cout<<"median ms per synthetic rebuild: "<<timings[2]<<"; output hash: "<<hash<<'\n';}

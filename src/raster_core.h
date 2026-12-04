#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
#include <stdexcept>
namespace daycounter {
struct Bitmap { int w=0,h=0; std::vector<std::uint8_t> rgba; };
// Exact circular dilation of the coverage mask. Horizontal sliding maxima for each
// vertical offset; O(radius * pixels), rather than a quadratic neighborhood scan.
inline std::vector<std::uint8_t> dilate(const std::vector<std::uint8_t>& fill,int w,int h,int r){
    if(w<=0||h<=0||r<0||r>64||fill.size()!=std::size_t(w)*h) throw std::invalid_argument("mask dimensions");
    std::vector<std::uint8_t> out(fill.size(),0);
    // Horizontal radii repeat; calculate each horizontal pass once, then apply all matching dy.
    std::vector<std::vector<int>> offsets(r+1);
    for(int dy=-r;dy<=r;++dy) offsets[int(std::sqrt(double(r*r-dy*dy)))].push_back(dy);
    std::vector<std::uint8_t> row(w); std::vector<int> queue(w);
    for(int radius=0;radius<=r;++radius){
        if(offsets[radius].empty())continue;
        for(int sy=0;sy<h;++sy){
            int front=0,back=0,added=-1;
            for(int x=0;x<w;++x){
                while(added<std::min(w-1,x+radius)){
                    ++added;while(back>front&&fill[sy*w+queue[back-1]]<=fill[sy*w+added])--back;
                    queue[back++]=added;
                }
                while(back>front&&queue[front]<x-radius)++front;
                row[x]=fill[sy*w+queue[front]];
            }
            for(int dy:offsets[radius]){int y=sy+dy;if(y<0||y>=h)continue;
                for(int x=0;x<w;++x)out[y*w+x]=std::max(out[y*w+x],row[x]);
            }
        }
    }
    return out;
}
// Straight-alpha RGBA. Black shadow and outline under the fill; smooth edges.
// Keep the old max-coverage silhouette and shadow offset, but blend partial fill
// coverage rather than the old binary colour threshold.
inline Bitmap compose(const std::vector<std::uint8_t>& fill,int w,int h,int r,int shadowOffset,float shadowOpacity,bool milestone){
    auto edge=dilate(fill,w,h,r);
    Bitmap out{w,h,std::vector<std::uint8_t>(std::size_t(w)*h*4)};
    shadowOpacity=std::clamp(shadowOpacity,0.f,1.f);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        int i=y*w+x;int a=fill[i];int sh=y>=shadowOffset?int(std::lround(edge[(y-shadowOffset)*w+x]*shadowOpacity)):0;
        int alpha=std::max({a,int(edge[i]),sh});
        auto* p=out.rgba.data()+4*i;
        auto rgb=alpha?std::uint8_t((a*255+alpha/2)/alpha):0;
        p[0]=rgb;p[1]=p[2]=milestone?0:rgb;p[3]=std::uint8_t(alpha);
    }
    return out;
}
}

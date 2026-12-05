#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <stdexcept>
#include "day_core.h"
namespace daycounter {
struct Bitmap { int w=0,h=0; std::vector<std::uint8_t> rgba; };
struct Masks { int w=0,h=0; std::vector<std::uint8_t> fill, edge; };
// Exact circular dilation of the coverage mask. Horizontal sliding maxima for each
// vertical offset; O(radius * pixels), rather than a quadratic neighborhood scan.
struct RasterWorkspace {struct Span{int y,left,right;};std::vector<Span> rows;std::vector<int> queue;std::vector<std::uint8_t> row;};
inline void dilateInto(const std::vector<std::uint8_t>& fill,int w,int h,int r,std::vector<std::uint8_t>& out,RasterWorkspace& work){
    if(w<=0||h<=0||r<0||r>64||fill.size()!=std::size_t(w)*h) throw std::invalid_argument("mask dimensions");
    out.assign(fill.size(),0);
    // Horizontal radii repeat; calculate each horizontal pass once, then apply all matching dy.
    std::array<std::array<int,129>,65> offsets{};std::array<int,65> counts{};
    for(int dy=-r;dy<=r;++dy){int radius=int(std::sqrt(double(r*r-dy*dy)));offsets[radius][counts[radius]++]=dy;}
    if(r==0){out=fill;return;}
    // Padding and blank rows contribute nothing. Build the list once; do not
    // spend sliding-window or vertical merge work on those rows.
    auto& occupiedRows=work.rows;occupiedRows.clear();occupiedRows.reserve(h);
    for(int y=0;y<h;++y){
        auto first=fill.begin()+std::size_t(y)*w;
        int left=0;while(left<w&&!first[left])++left;
        if(left==w)continue;
        int right=w-1;while(!first[right])--right;
        occupiedRows.push_back({y,left,right});
    }
    auto& row=work.row;row.resize(w);auto& queue=work.queue;queue.resize(w);
    for(int radius=0;radius<=r;++radius){
        if(!counts[radius])continue;
        for(auto span:occupiedRows){
            int sy=span.y,begin=std::max(0,span.left-radius),end=std::min(w-1,span.right+radius);
            int front=0,back=0,added=span.left-1;
            for(int x=begin;x<=end;++x){
                while(added<std::min(span.right,x+radius)){
                    ++added;while(back>front&&fill[sy*w+queue[back-1]]<=fill[sy*w+added])--back;
                    queue[back++]=added;
                }
                while(back>front&&queue[front]<x-radius)++front;
                row[x]=fill[sy*w+queue[front]];
            }
            for(int j=0;j<counts[radius];++j){int y=sy+offsets[radius][j];if(y<0||y>=h)continue;
                for(int x=begin;x<=end;++x)out[y*w+x]=std::max(out[y*w+x],row[x]);
            }
        }
    }
}
inline std::vector<std::uint8_t> dilate(const std::vector<std::uint8_t>& fill,int w,int h,int r){std::vector<std::uint8_t> out;RasterWorkspace work;dilateInto(fill,w,h,r,out,work);return out;}
// Straight-alpha RGBA. Black shadow and outline under the fill; smooth edges.
// Keep the old max-coverage silhouette and shadow offset, but blend partial fill
// coverage rather than the old binary colour threshold.
inline void composeInto(const Masks& masks,Offset offset,float shadowOpacity,std::uint32_t color,Bitmap& out){
    int w=masks.w,h=masks.h;auto const& fill=masks.fill;auto const& edge=masks.edge;
    if(w<=0||h<=0||w>8192||h>1024||fill.size()!=std::size_t(w)*h||edge.size()!=fill.size())throw std::invalid_argument("mask dimensions");
    out.w=w;out.h=h;out.rgba.resize(std::size_t(w)*h*4);
    shadowOpacity=std::isfinite(shadowOpacity)?std::clamp(shadowOpacity,0.f,1.f):.5f;
    std::array<std::uint8_t,256> shadowAlpha{};
    bool shadow=shadowOpacity>0.f;
    if(shadow)for(int i=0;i<256;++i)shadowAlpha[i]=std::uint8_t(std::lround(i*shadowOpacity));
    unsigned r=(color>>16)&255,g=(color>>8)&255,b=color&255;
    for(int y=0;y<h;++y){int sy=y-offset.y;bool validRow=shadow&&sy>=0&&sy<h;
        for(int x=0;x<w;++x){int i=y*w+x,a=fill[i],sx=x-offset.x;
            int sh=validRow&&sx>=0&&sx<w?int(shadowAlpha[edge[sy*w+sx]]):0;
            int alpha=std::max({a,int(edge[i]),sh});auto* p=out.rgba.data()+4*i;
            if(!alpha){p[0]=p[1]=p[2]=p[3]=0;continue;}
            if(!a){p[0]=p[1]=p[2]=0;}
            else if(a==alpha){p[0]=r;p[1]=g;p[2]=b;}
            else {p[0]=(a*r+alpha/2)/alpha;p[1]=(a*g+alpha/2)/alpha;p[2]=(a*b+alpha/2)/alpha;}
            p[3]=std::uint8_t(alpha);
        }
    }
}
inline Bitmap composeMasks(const Masks& masks,int shadowOffset,float shadowOpacity,bool milestone){Bitmap out;composeInto(masks,{0,shadowOffset},shadowOpacity,milestone?0xff0000:0xffffff,out);return out;}
inline Bitmap compose(const std::vector<std::uint8_t>& fill,int w,int h,int r,int shadowOffset,float shadowOpacity,bool milestone){
    return composeMasks(Masks{w,h,fill,dilate(fill,w,h,r)},shadowOffset,shadowOpacity,milestone);
}
}

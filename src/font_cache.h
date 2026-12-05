#pragma once
#include "day_core.h"
#include "raster_core.h"
#include <Windows.h>
#include <filesystem>
#include <cstring>
#include <cwchar>
#include <array>
#include <stdexcept>
namespace daycounter {
struct FontSpec { const wchar_t* face; const wchar_t* file; int weight; };
inline constexpr std::array<FontSpec,12> fontSpecs={{{L"Arial Black",nullptr,FW_HEAVY},
    {L"Minecraft",L"Minecraft.ttf",500},{L"Super Mario 256",L"SuperMario256.ttf",700},
    {L"Syntax-UltraBlack",L"Syntax-UltraBlack Ultra Black.ttf",900},{L"Sage",L"Sage.otf",400},
    {L"Impact",nullptr,FW_NORMAL},{L"Arial",nullptr,FW_BOLD},{L"Verdana",nullptr,FW_BOLD},
    {L"Stencil",nullptr,FW_NORMAL},{L"Georgia",nullptr,FW_BOLD},{L"Courier New",nullptr,FW_BOLD},
    {L"Fixedsys",nullptr,FW_NORMAL}}};
// One selected face/DC/DIB; destruction restores stock objects before deletion.
// Retain exact full-string GDI layout to preserve the working original font,
// including spacing and kerning. No GDI calls on an unchanged visible frame.
class FontCache {
    HDC dc=nullptr; HFONT font=nullptr; HBITMAP dib=nullptr;
    HGDIOBJ oldFont=nullptr,oldBitmap=nullptr; void* pixels=nullptr;
    int dibW=0,dibH=0;
    std::filesystem::path registered;
    std::optional<Font> selected;
    bool fallback=false;
    int selectedDensity=0;
    static bool selectedOK(HGDIOBJ p){return p&&p!=HGDI_ERROR;}
    void dropBitmap(){if(dib){if(oldBitmap)SelectObject(dc,oldBitmap);DeleteObject(dib);}dib=nullptr;oldBitmap=nullptr;pixels=nullptr;dibW=dibH=0;}
    bool open(Font id,const std::filesystem::path& folder,int density){
        auto spec=fontSpecs[static_cast<unsigned>(id)];
        if(spec.file){auto path=folder/spec.file;std::error_code ec;
            if(std::filesystem::is_regular_file(path,ec)&&AddFontResourceExW(path.c_str(),FR_PRIVATE,nullptr)>0)registered=std::move(path);
        }
        dc=CreateCompatibleDC(nullptr);if(!dc)return false;
        font=CreateFontW(-82*density,0,0,0,spec.weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,spec.face);
        if(!font)return false;
        oldFont=SelectObject(dc,font);if(!selectedOK(oldFont)){oldFont=nullptr;return false;}
        wchar_t actual[LF_FACESIZE]{};
        if(!GetTextFaceW(dc,LF_FACESIZE,actual)||_wcsicmp(actual,spec.face)!=0)return false;
        // Some raster fonts may not provide all characters; reject missing glyphs.
        constexpr wchar_t chars[]=L"DAY 0123456789";WORD indices[14]{};
        auto result=GetGlyphIndicesW(dc,chars,14,indices,GGI_MARK_NONEXISTING_GLYPHS);
        if(result!=GDI_ERROR){for(auto i:indices)if(i==0xffff)return false;}
        return SetBkMode(dc,TRANSPARENT)!=0&&SetTextColor(dc,RGB(255,255,255))!=CLR_INVALID;
    }
public:
    FontCache()=default;FontCache(FontCache const&)=delete;FontCache& operator=(FontCache const&)=delete;
    ~FontCache(){reset();}
    void reset(){
        dropBitmap();if(dc&&oldFont)SelectObject(dc,oldFont);oldFont=nullptr;
        if(font)DeleteObject(font);font=nullptr;if(dc)DeleteDC(dc);dc=nullptr;
        if(!registered.empty()){RemoveFontResourceExW(registered.c_str(),FR_PRIVATE,nullptr);registered.clear();}
        selected.reset();fallback=false;selectedDensity=0;
    }
    bool select(Font id,const std::filesystem::path& folder,int density){
        if(selected==id&&selectedDensity==density)return !fallback;
        reset();if(open(id,folder,density)){selected=id;selectedDensity=density;return true;}
        reset();if(id!=Font::Original&&open(Font::Original,folder,density)){selected=id;selectedDensity=density;fallback=true;return false;}
        reset();throw std::runtime_error("original Arial Black font unavailable");
    }
    bool usesOriginal()const{return fallback||selected==Font::Original;}
    void raster(const std::string& label,Masks& masks,int totalPadding){
        if(!dc||!font)throw std::runtime_error("font not initialized");
        std::wstring text(label.begin(),label.end());SIZE size{};
        if(!GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&size))throw std::runtime_error("text measurement failed");
        // Keep exact original dimensions. Other faces get extra bearing margin.
        int pad=totalPadding+(usesOriginal()?0:24*selectedDensity);
        int w=size.cx+2*pad,h=size.cy+2*pad;
        if(w<=0||h<=0||w>8192||h>1024)throw std::runtime_error("font bitmap exceeds bounds");
        if(!dib||dibW<w||dibH<h){
            // Small, bounded growth buckets; active mask dimensions remain exact.
            int capacityW=std::max(dibW,(w+63)/64*64),capacityH=std::max(dibH,(h+15)/16*16);
            dropBitmap();BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=capacityW;info.bmiHeader.biHeight=-capacityH;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
            dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
            if(!dib||!pixels){dropBitmap();throw std::runtime_error("font bitmap allocation failed");}
            oldBitmap=SelectObject(dc,dib);if(!selectedOK(oldBitmap)){DeleteObject(dib);dib=nullptr;oldBitmap=nullptr;pixels=nullptr;throw std::runtime_error("font bitmap selection failed");}
            dibW=capacityW;dibH=capacityH;
        }
        // Flush any pending GDI operations before direct access to DIB bits.
        GdiFlush();
        auto bytes=std::size_t(w)*h;std::memset(pixels,0,std::size_t(dibW)*h*4);
        BOOL ok=TextOutW(dc,pad,pad,text.c_str(),int(text.size()));GdiFlush();
        if(!ok)throw std::runtime_error("font draw failed");
        masks.w=w;masks.h=h;masks.fill.resize(bytes);
        auto raw=static_cast<unsigned char*>(pixels);
        for(int y=0;y<h;++y){auto* src=raw+std::size_t(y)*dibW*4;auto* dst=masks.fill.data()+std::size_t(y)*w;
            for(int x=0;x<w;++x)dst[x]=src[4*x+1];}

    }
};
}

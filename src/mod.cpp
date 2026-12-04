// Uncompiled integration prototype. See README for validation blockers.
#include "day_core.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/Level.h"
#include <Windows.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <vector>
#include <map>
#include <tuple>
namespace daycounter {
struct Span {int x0,y0,x1,y1; unsigned char coverage,layer;};
struct Bitmap {int w=0,h=0; std::vector<Span> spans;};
// Rasterize the installed Windows font only when the label changes. No bundled font.
// Convert identical runs on adjacent rows to rectangles, avoiding per-pixel draw calls.
static Bitmap raster(const std::string& label,const std::wstring& font,int outline,bool shadow,float shadowOpacity) {
    Bitmap result;
    HDC dc=CreateCompatibleDC(nullptr); if(!dc) return result;
    HFONT f=CreateFontW(-82,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,font.c_str());
    if(!f){DeleteDC(dc);return result;}
    auto oldFont=SelectObject(dc,f); std::wstring text(label.begin(),label.end()); SIZE size{};
    if(!GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&size)){SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);return result;}
    const int pad=outline+5,w=size.cx+2*pad,h=size.cy+2*pad;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* raw=nullptr;HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
    if(!bmp||!raw){if(bmp)DeleteObject(bmp);SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);return result;}
    auto oldBmp=SelectObject(dc,bmp); auto pixels=static_cast<unsigned char*>(raw);std::fill(pixels,pixels+w*h*4,0);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));TextOutW(dc,pad,pad,text.c_str(),int(text.size()));GdiFlush();
    std::vector<unsigned char> fill(w*h),edge(w*h);for(int i=0;i<w*h;++i) fill[i]=pixels[4*i+1];
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){unsigned char a=0;for(int dy=-outline;dy<=outline;++dy)for(int dx=-outline;dx<=outline;++dx){if(dx*dx+dy*dy>outline*outline||x+dx<0||x+dx>=w||y+dy<0||y+dy>=h)continue;a=std::max(a,fill[(y+dy)*w+x+dx]);}edge[y*w+x]=a;}
    // Composite each pixel once: shadow/outline/fill are disjoint final colour runs.
    // Quantization bounds run complexity and keeps antialiased edge coverage.
    auto quant=[](int a){return (a+8)/17;};
    using Key=std::tuple<int,int,int,int>;
    std::map<Key,std::size_t> previous;
    for(int y=0;y<h;++y){std::map<Key,std::size_t> next;int x=0;
      auto pixel=[&](int x){int i=y*w+x;int a=fill[i],b=edge[i];int sh=(shadow&&y>=3)?int(edge[(y-3)*w+x]*shadowOpacity):0;int alpha=std::max({a,b,sh});int layer= a>=128?1:0;return std::pair{quant(alpha),layer};};
      while(x<w){auto [a,layer]=pixel(x);int end=x+1;while(end<w&&pixel(end)==std::pair{a,layer})++end;if(a){Key k{x,end,a,layer};auto it=previous.find(k);if(it!=previous.end()){result.spans[it->second].y1=y+1;next[k]=it->second;}else{next[k]=result.spans.size();result.spans.push_back({x,y,end,y+1,static_cast<unsigned char>(a*17),static_cast<unsigned char>(layer)});}}x=end;}previous=std::move(next);
    }
    SelectObject(dc,oldBmp);DeleteObject(bmp);SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);result.w=w;result.h=h;return result;
}
class Mod {
    ll::mod::NativeMod& self=*ll::mod::NativeMod::current();
    ll::event::ListenerPtr listener; Config cfg; std::wstring font=L"Arial Black";int outline=6;bool shadow=true;float shadowOpacity=.5f;
    std::optional<std::int64_t> last; Bitmap bitmap;
    void loadConfig(){using json=nlohmann::json;auto path=self.getConfigDir()/"config.json";std::filesystem::create_directories(path.parent_path());
        json defaults={{"enabled",true},{"appearance",{{"scale",.7},{"opacity",1.0},{"font","Arial Black"},{"outlineThickness",6},{"shadowEnabled",true},{"shadowOpacity",.5}}},{"position",{{"horizontalOffsetPercent",2.5},{"verticalOffsetPercent",5.0}}}};
        if(!std::filesystem::exists(path)){std::ofstream o(path);o<<defaults.dump(2);}
        try{std::ifstream in(path);json j;in>>j;auto a=j.value("appearance",json::object()),p=j.value("position",json::object());Config n;n.enabled=j.value("enabled",true);n.scale=a.value("scale",.7f);n.opacity=a.value("opacity",1.f);n.x=p.value("horizontalOffsetPercent",2.5f);n.y=p.value("verticalOffsetPercent",5.f);auto name=a.value("font",std::string("Arial Black"));font.assign(name.begin(),name.end());outline=std::clamp(a.value("outlineThickness",6),1,12);shadow=a.value("shadowEnabled",true);shadowOpacity=valid(a.value("shadowOpacity",.5f),0,1,.5f);cfg=validate(n);}catch(...){cfg={};font=L"Arial Black";outline=6;shadow=true;shadowOpacity=.5f;self.getLogger().warn("Invalid configuration; using defaults without overwriting file.");}}
    void render(ll::event::AfterUIRenderEvent& ev){
        if(!cfg.enabled||cfg.opacity<=0)return;
        if(ev.screenView().getScreenName()!="hud_screen")return;
        auto& ctx=ev.uiRenderContext(); IClientInstance& client=ctx.mClient;
        if(!client.isPrimaryClient()||!client.isWorldActive()||!client.isInWorldAndNotShowingAnyMenuScreens()||client.isShowingPauseScreen()||client.isShowingDeathScreen()||client.isShowingServerForm()||client.isShowingProgressScreen()||!client.hasLevel())return;
        // Remote server absolute time has not been validated: fail closed instead of guessing.
        if(client.isMultiPlayerClient())return;
        auto* p=client.getLocalPlayer();if(!p||!p->mLevel)return;
        auto day=fromTime(p->getLevel().getTime());if(!day)return;
        if(last!=day->number){bitmap=raster(day->label(),font,outline,shadow,shadowOpacity);last=day->number;}
        if(bitmap.spans.empty())return;
        auto rect=ctx.getFullClippingRectangle(); float x0=rect._x0,x1=rect._x1,y0=rect._y0,y1=rect._y1;
        auto layout=place(x1-x0,y1-y0,float(bitmap.w),float(bitmap.h),cfg);if(!layout)return;
        auto [x,y,s]=*layout;x+=x0;y+=y0;
        for(auto const& run:bitmap.spans){RectangleArea r{};r._x0=x+run.x0*s;r._x1=x+run.x1*s;r._y0=y+run.y0*s;r._y1=y+run.y1*s;auto color=run.layer?(day->milestone?mce::Color(255,0,0):mce::Color(255,255,255)):mce::Color(0,0,0);ctx.fillRectangle(r,color,cfg.opacity*run.coverage/255.f);}
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    bool load(){try{loadConfig();return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){last.reset();bitmap={};listener=ll::event::EventBus::getInstance().emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){render(ev);});return bool(listener);}
    bool disable(){if(listener){ll::event::EventBus::getInstance().removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}last.reset();bitmap={};return true;}
};
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

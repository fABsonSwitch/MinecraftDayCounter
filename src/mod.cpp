// ModMenuBE adapter revision: only the day label is rendered by this mod.
#include "day_core.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include <chrono>
#include <mutex>
#include <filesystem>
#include <system_error>
#include <utility>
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
static Bitmap raster(const std::string& label,const std::wstring& font,int outline,bool shadow,float shadowOpacity,int fontHeight=82) {
    Bitmap result;
    HDC dc=CreateCompatibleDC(nullptr); if(!dc) return result;
    HFONT f=CreateFontW(-fontHeight,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,font.c_str());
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
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){unsigned char a=fill[y*w+x];for(int dy=-outline;dy<=outline&&a<255;++dy)for(int dx=-outline;dx<=outline&&a<255;++dx){if(dx*dx+dy*dy>outline*outline||x+dx<0||x+dx>=w||y+dy<0||y+dy>=h)continue;a=std::max(a,fill[(y+dy)*w+x+dx]);}edge[y*w+x]=a;}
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
    ll::event::ListenerPtr listener;
    Config cfg;
    std::wstring font=L"Arial Black";
    std::optional<RasterStyle> lastStyle;
    std::optional<std::int64_t> last;
    Bitmap bitmap;
    std::mutex mutex;
    bool active=false;
    std::filesystem::path configPath;
    std::optional<std::filesystem::file_time_type> loadedStamp, warnedStamp;
    std::chrono::steady_clock::time_point nextConfigCheck{};

    static bool gameplay(IClientInstance& c){return c.isPrimaryClient()&&c.isWorldActive()&&c.isInWorldAndNotShowingAnyMenuScreens()&&!c.isShowingPauseScreen()&&!c.isShowingDeathScreen()&&!c.isShowingServerForm()&&!c.isShowingProgressScreen()&&c.hasLevel();}
    static void box(MinecraftUIRenderContext& ctx,float x,float y,float w,float h,mce::Color c,float alpha){RectangleArea r{};r._x0=x;r._x1=x+w;r._y0=y;r._y1=y+h;ctx.fillRectangle(r,c,alpha);}
    static void paint(MinecraftUIRenderContext& ctx,const Bitmap& bmp,float x,float y,float s,mce::Color fill,float alpha){
        for(auto const& run:bmp.spans)box(ctx,x+run.x0*s,y+run.y0*s,(run.x1-run.x0)*s,(run.y1-run.y0)*s,run.layer?fill:mce::Color(0.f,0.f,0.f),alpha*run.coverage/255.f);
    }
    // Configuration is owned by ModMenuBE or an external editor; never write it back
    // after startup. Only read on a new modification timestamp, not every frame.
    bool readConfig(){
        try{
            using json=nlohmann::json;
            std::ifstream in(configPath); if(!in)return false;
            json j; in>>j;
            if(!j.is_object())return false;
            auto a=j.value("appearance",json::object()),p=j.value("position",json::object());
            Config n;
            n.enabled=j.value("enabled",true);
            n.scale=a.value("scale",.7f); n.opacity=a.value("opacity",1.f);
            n.x=p.value("horizontalOffsetPercent",2.5f); n.y=p.value("verticalOffsetPercent",5.f);
            n.outlineThickness=a.value("outlineThickness",6);
            // Explicit opacity now controls shadow by itself (zero = off). Older
            // versions wrote zero alongside shadowEnabled=false, so saved settings survive.
            n.shadowOpacity=a.value("shadowOpacity",a.value("shadowEnabled",true)?.5f:0.f);
            auto name=a.value("font",std::string("Arial Black"));
            if(name.empty()||name.size()>128)name="Arial Black";
            std::wstring newFont(name.begin(),name.end());
            n=validate(n);
            if(font!=newFont){font=std::move(newFont);last.reset();}
            cfg=n;
            return true;
        }catch(...){return false;}
    }
    void refreshConfig(bool force=false){
        auto now=std::chrono::steady_clock::now();
        if(!force&&now<nextConfigCheck)return;
        nextConfigCheck=now+std::chrono::seconds(1);
        std::error_code ec;
        auto stamp=std::filesystem::last_write_time(configPath,ec);
        if(ec){loadedStamp.reset();return;}
        if(!force&&loadedStamp&&*loadedStamp==stamp)return;
        if(readConfig()){
            loadedStamp=stamp; warnedStamp.reset();
            self.getLogger().info("Day Counter settings loaded; use ModMenuBE to edit appearance.");
        }else if(!warnedStamp||*warnedStamp!=stamp){
            warnedStamp=stamp;
            self.getLogger().warn("Day Counter configuration unreadable; keeping last valid settings.");
        }
    }
    void initConfig(){
        using json=nlohmann::json;
        configPath=self.getConfigDir()/"config.json";
        std::filesystem::create_directories(configPath.parent_path());
        if(!std::filesystem::exists(configPath)){
            json defaults={{"enabled",true},{"appearance",{{"scale",.7},{"opacity",1.0},{"font","Arial Black"},{"outlineThickness",6},{"shadowOpacity",.5}}},{"position",{{"horizontalOffsetPercent",2.5},{"verticalOffsetPercent",5.0}}}};
            std::ofstream out(configPath);out<<defaults.dump(2);out.close();
            if(!out)self.getLogger().warn("Could not create Day Counter configuration.");
        }
        refreshConfig(true);
    }
    void render(ll::event::AfterUIRenderEvent& ev){
        std::lock_guard lock(mutex);
        if(!active)return;
        auto& ctx=ev.uiRenderContext(); IClientInstance& client=ctx.mClient;
        if(!client.isPrimaryClient()||!gameplay(client))return;
        if(ev.screenView().getScreenName()!="hud_screen")return;
        // Also check while the counter is disabled, so it can be enabled again
        // from ModMenuBE. No background thread or input hooks are necessary.
        refreshConfig();
        if(!cfg.enabled||cfg.opacity<=0)return;
        auto rect=ctx.getFullClippingRectangle();float x0=rect._x0,x1=rect._x1,y0=rect._y0,y1=rect._y1;
        // Preserve the previously tested local-world path. Remote world time is
        // unverified and remains intentionally disabled rather than fabricated.
        if(!client.isMultiPlayerClient()){
            auto* p=client.getLocalPlayer();
            if(p&&p->mLevel){auto day=fromTime(p->getLevel().getTime());if(day){
                auto style=rasterStyle(cfg);
                if(last!=day->number||lastStyle!=style){bitmap=raster(day->label(),font,style.outlineThickness,style.shadowOpacity>0,style.shadowOpacity);last=day->number;lastStyle=style;}
                if(!bitmap.spans.empty()){auto layout=place(x1-x0,y1-y0,float(bitmap.w),float(bitmap.h),cfg);if(layout){auto [x,y,s]=*layout;paint(ctx,bitmap,x+x0,y+y0,s,day->milestone?mce::Color(1.f,0.f,0.f):mce::Color(1.f,1.f,1.f),cfg.opacity);}}
            }}
        }
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    bool load(){try{initConfig();return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){last.reset();lastStyle.reset();bitmap={};auto& bus=ll::event::EventBus::getInstance();listener=bus.emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){render(ev);});active=bool(listener);if(!active)disable();return active;}
    bool disable(){{std::lock_guard lock(mutex);active=false;last.reset();lastStyle.reset();bitmap={};}auto& bus=ll::event::EventBus::getInstance();if(listener){bus.removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}return true;}
};
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

// Appearance update to the compiled prototype; this revision requires a new native build and in-game validation.
#include "day_core.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/input/KeyRegistry.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include <chrono>
#include <mutex>
#include <array>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <cstdio>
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
    ll::event::ListenerPtr listener, keyListener; Config cfg; std::wstring font=L"Arial Black";std::optional<RasterStyle> lastStyle;
    std::optional<std::int64_t> last; Bitmap bitmap;
    std::mutex mutex;
    bool active=false, panel=false, dirty=false, panelDirty=true;
    int selection=0;
    Config original;
    static constexpr int settingCount=static_cast<int>(Setting::Count);
    std::array<Bitmap,settingCount+3> panelRows;
    std::array<std::string,settingCount+3> panelLabels;
    std::set<int> consumed;
    std::chrono::steady_clock::time_point lastHud{};
    static bool gameplay(IClientInstance& c){return c.isPrimaryClient()&&c.isWorldActive()&&c.isInWorldAndNotShowingAnyMenuScreens()&&!c.isShowingPauseScreen()&&!c.isShowingDeathScreen()&&!c.isShowingServerForm()&&!c.isShowingProgressScreen()&&c.hasLevel();}
    void saveConfig(){
        if(!dirty)return;
        try{using json=nlohmann::json;auto path=self.getConfigDir()/"config.json";json j;
            {std::ifstream in(path);if(in)in>>j;}
            if(!j.is_object())j=json::object();
            j["enabled"]=cfg.enabled;j["appearance"]["scale"]=cfg.scale;j["appearance"]["opacity"]=cfg.opacity;j["appearance"]["outlineThickness"]=cfg.outlineThickness;j["appearance"]["shadowOpacity"]=cfg.shadowOpacity;j["appearance"]["shadowEnabled"]=cfg.shadowOpacity>0; j["position"]["horizontalOffsetPercent"]=cfg.x;j["position"]["verticalOffsetPercent"]=cfg.y;
            auto tmp=path;tmp+=L".tmp";{std::ofstream out(tmp);out<<j.dump(2);out.close();if(!out)throw std::runtime_error("write failed");}
            if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("replace failed");
            dirty=false;
        }catch(...){self.getLogger().warn("Could not save Day Counter settings; check config file.");}
    }
    void closePanel(bool save){if(!panel)return;if(save)saveConfig();else{cfg=original;dirty=false;}panel=false;panelDirty=true;}
    void openPanel(IClientInstance& client){std::lock_guard lock(mutex);if(!active||!gameplay(client))return;if(panel){closePanel(true);return;}original=cfg;selection=0;panel=true;panelDirty=true;}
    void keyInput(ll::event::KeyInputEvent& e){std::lock_guard lock(mutex);int k=e.keyCode();
        if(!e.isDown()){if(consumed.erase(k))e.cancel();return;}
        if(!active||!panel||std::chrono::steady_clock::now()-lastHud>std::chrono::milliseconds(250))return;
        // Escape deliberately passes through to vanilla pause, but cancels our preview.
        if(k==VK_ESCAPE){closePanel(false);return;}
        if(k!=VK_UP&&k!=VK_DOWN&&k!=VK_LEFT&&k!=VK_RIGHT&&k!=VK_RETURN)return;
        e.cancel();if(!consumed.insert(k).second)return;
        if(k==VK_RETURN){closePanel(true);return;}
        if(k==VK_UP||k==VK_DOWN)selection=(selection+(k==VK_UP?settingCount-1:1))%settingCount;
        else{cfg=adjust(cfg,static_cast<Setting>(selection),k==VK_LEFT?-1:1);dirty=true;panelDirty=true;}
    }
    static void box(MinecraftUIRenderContext& ctx,float x,float y,float w,float h,mce::Color c,float alpha){RectangleArea r{};r._x0=x;r._x1=x+w;r._y0=y;r._y1=y+h;ctx.fillRectangle(r,c,alpha);}
    static void paint(MinecraftUIRenderContext& ctx,const Bitmap& bmp,float x,float y,float s,mce::Color fill,float alpha){
        for(auto const& run:bmp.spans)box(ctx,x+run.x0*s,y+run.y0*s,(run.x1-run.x0)*s,(run.y1-run.y0)*s,run.layer?fill:mce::Color(0.f,0.f,0.f),alpha*run.coverage/255.f);
    }
    void drawPanel(MinecraftUIRenderContext& ctx,float x0,float y0,float w,float h){
        if(panelDirty){auto pct=[](float f){char b[32];std::snprintf(b,sizeof b,"%.1f",double(f));return std::string(b);};
            std::array<std::string,settingCount+3> rows={"DAY COUNTER SETTINGS",std::string("Enabled: ")+(cfg.enabled?"YES":"NO"),"Size: "+pct(cfg.scale*100)+"%","Opacity: "+pct(cfg.opacity*100)+"%","Horizontal: "+pct(cfg.x)+"%","Vertical: "+pct(cfg.y)+"%","Outline thickness: "+std::to_string(cfg.outlineThickness),"Shadow opacity: "+pct(cfg.shadowOpacity*100)+"%","Reset appearance","Up / Down: select   Left / Right: change","Enter: save   Esc: cancel"};
            for(std::size_t i=0;i<rows.size();++i){if(panelLabels[i]!=rows[i]||panelRows[i].spans.empty()){panelRows[i]=raster(rows[i],L"Arial",1,false,0,24);panelLabels[i]=rows[i];}}panelDirty=false;}
        constexpr float panelHeight=12.f+(settingCount+3)*34.f+12.f;
        float s=std::min(w/900.f,h/570.f);if(s<=0)return;float x=x0+w*.5f-285*s,y=y0+h*.5f-panelHeight*.5f*s;
        box(ctx,x,y,570*s,panelHeight*s,mce::Color(0.035f,0.045f,0.06f),.96f);
        for(int i=0;i<settingCount+3;++i){float yy=y+(12+i*34)*s;if(i==selection+1)box(ctx,x+8*s,yy,554*s,32*s,mce::Color(.15f,.35f,.55f),.9f);auto const& b=panelRows[i];if(b.w>0)paint(ctx,b,x+16*s,yy,std::min(s,530*s/b.w),mce::Color(1.f,1.f,1.f),1.f);}
    }
    void loadConfig(){using json=nlohmann::json;auto path=self.getConfigDir()/"config.json";std::filesystem::create_directories(path.parent_path());
        json defaults={{"enabled",true},{"appearance",{{"scale",.7},{"opacity",1.0},{"font","Arial Black"},{"outlineThickness",6},{"shadowEnabled",true},{"shadowOpacity",.5}}},{"position",{{"horizontalOffsetPercent",2.5},{"verticalOffsetPercent",5.0}}}};
        if(!std::filesystem::exists(path)){std::ofstream o(path);o<<defaults.dump(2);}
        try{std::ifstream in(path);json j;in>>j;auto a=j.value("appearance",json::object()),p=j.value("position",json::object());Config n;n.enabled=j.value("enabled",true);n.scale=a.value("scale",.7f);n.opacity=a.value("opacity",1.f);n.x=p.value("horizontalOffsetPercent",2.5f);n.y=p.value("verticalOffsetPercent",5.f);auto name=a.value("font",std::string("Arial Black"));font.assign(name.begin(),name.end());n.outlineThickness=a.value("outlineThickness",6);n.shadowOpacity=a.value("shadowEnabled",true)?a.value("shadowOpacity",.5f):0.f;cfg=validate(n);}catch(...){cfg={};font=L"Arial Black";self.getLogger().warn("Invalid configuration; using defaults without overwriting file.");}}
    void render(ll::event::AfterUIRenderEvent& ev){
        std::lock_guard lock(mutex);
        if(!active)return;
        auto& ctx=ev.uiRenderContext(); IClientInstance& client=ctx.mClient;
        if(!client.isPrimaryClient())return;
        if(!gameplay(client)){lastHud={};closePanel(false);return;}
        if(ev.screenView().getScreenName()!="hud_screen")return;
        lastHud=std::chrono::steady_clock::now();
        if(!panel&&(!cfg.enabled||cfg.opacity<=0))return;
        auto rect=ctx.getFullClippingRectangle();float x0=rect._x0,x1=rect._x1,y0=rect._y0,y1=rect._y1;
        // Remote server absolute time has not been validated: fail closed instead of guessing.
        if(!client.isMultiPlayerClient()&&cfg.enabled&&cfg.opacity>0){
            auto* p=client.getLocalPlayer();
            if(p&&p->mLevel){auto day=fromTime(p->getLevel().getTime());if(day){
                auto style=rasterStyle(cfg);
                if(last!=day->number||lastStyle!=style){bitmap=raster(day->label(),font,style.outlineThickness,style.shadowOpacity>0,style.shadowOpacity);last=day->number;lastStyle=style;}
                if(!bitmap.spans.empty()){auto layout=place(x1-x0,y1-y0,float(bitmap.w),float(bitmap.h),cfg);if(layout){auto [x,y,s]=*layout;paint(ctx,bitmap,x+x0,y+y0,s,day->milestone?mce::Color(1.f,0.f,0.f):mce::Color(1.f,1.f,1.f),cfg.opacity);}}
            }}
        }
        if(panel)drawPanel(ctx,x0,y0,x1-x0,y1-y0);
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    bool load(){try{loadConfig();auto& key=ll::input::KeyRegistry::getInstance().getOrCreateKey("daycounter.settings",{'P'},true);key.registerButtonUpHandler([this](FocusImpact,IClientInstance& c){openPanel(c);});return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){last.reset();lastStyle.reset();bitmap={};auto& bus=ll::event::EventBus::getInstance();listener=bus.emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){render(ev);});keyListener=bus.emplaceListener<ll::event::KeyInputEvent>([this](auto& ev){keyInput(ev);});active=bool(listener)&&bool(keyListener);if(!active)disable();return active;}
    bool disable(){{std::lock_guard lock(mutex);active=false;closePanel(false);consumed.clear();lastHud={};last.reset();lastStyle.reset();bitmap={};panelRows={};panelLabels={};}auto& bus=ll::event::EventBus::getInstance();if(listener){bus.removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}if(keyListener){bus.removeListener<ll::event::KeyInputEvent>(keyListener);keyListener.reset();}return true;}
};
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

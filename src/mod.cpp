// ModMenuBE adapter revision: only the day label is rendered by this mod.
#include "day_core.h"
#include "raster_core.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/deps/core_graphics/ImageBuffer.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTexture.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include <cstring>
#include <memory>
#include <atomic>
#include <stdexcept>
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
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
namespace daycounter {
// 2x supersampling at reference scale; the original 82px Arial Black face,
// outline radius and 3px shadow offset are unchanged in logical coordinates.
constexpr int rasterDensity=2;
// Own GDI resources in selection order so every early return and exception
// restores the original objects before deleting them.
struct GdiDc { HDC value=CreateCompatibleDC(nullptr); ~GdiDc(){if(value)DeleteDC(value);} };
struct GdiObject { HGDIOBJ value=nullptr; ~GdiObject(){if(value)DeleteObject(value);} };
struct GdiSelection {
    HDC dc; HGDIOBJ previous;
    GdiSelection(HDC d,HGDIOBJ obj):dc(d),previous(SelectObject(d,obj)){}
    bool valid()const{return previous&&previous!=HGDI_ERROR;}
    ~GdiSelection(){if(valid())SelectObject(dc,previous);}
};
static Masks rasterMasks(const std::string& label,const std::wstring& font,int outline) {
    constexpr int fontHeight=82*rasterDensity;
    GdiDc dc;if(!dc.value)return {};
    GdiObject f{CreateFontW(-fontHeight,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,font.c_str())};
    if(!f.value)return {};
    GdiSelection selectFont(dc.value,f.value);if(!selectFont.valid())return {};
    std::wstring text(label.begin(),label.end());SIZE size{};
    if(!GetTextExtentPoint32W(dc.value,text.c_str(),int(text.size()),&size))return {};
    int radius=outline*rasterDensity,pad=radius+5*rasterDensity,w=size.cx+2*pad,h=size.cy+2*pad;
    if(w<=0||h<=0||w>8192||h>1024)return {};
    std::vector<std::uint8_t> fill(std::size_t(w)*h);
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* raw=nullptr;GdiObject bmp{CreateDIBSection(dc.value,&info,DIB_RGB_COLORS,&raw,nullptr,0)};
    if(!bmp.value||!raw)return {};
    GdiSelection selectBmp(dc.value,bmp.value);if(!selectBmp.valid())return {};
    auto pixels=static_cast<unsigned char*>(raw);std::memset(pixels,0,std::size_t(w)*h*4);
    SetBkMode(dc.value,TRANSPARENT);SetTextColor(dc.value,RGB(255,255,255));BOOL ok=TextOutW(dc.value,pad,pad,text.c_str(),int(text.size()));GdiFlush();
    if(!ok)return {};
    for(std::size_t i=0;i<fill.size();++i)fill[i]=pixels[4*i+1];
    auto edge=dilate(fill,w,h,radius);
    return Masks{w,h,std::move(fill),std::move(edge)};
}
class Mod {
    ll::mod::NativeMod& self=*ll::mod::NativeMod::current();
    ll::event::ListenerPtr listener, tickListener, exitListener;
    Config cfg;
    std::wstring font=L"Arial Black";
    std::optional<RasterStyle> lastStyle;
    std::optional<std::int64_t> last;
    Bitmap bitmap;
    Masks masks;
    std::optional<std::int64_t> maskDay;
    int maskOutline=0;
    // Tick samples are associated with the actual Level, not a session counter.
    Level const* sampledLevel=nullptr;
    std::optional<Day> sampledDay;
    using Clock=std::chrono::steady_clock;
    Clock::time_point sampledAt{};
    std::atomic_bool cleanupPending{false};
    std::atomic_bool active{false};
    std::atomic_bool wasVisible{false};
    std::weak_ptr<mce::TextureGroup> owner;
    std::weak_ptr<BedrockTextureData> gpu;
    std::unique_ptr<ResourceLocation> resource;
    const HashedString material{"ui_textured_and_glcolor"};
    bool owned=false, uploadNeeded=true, uploadWarned=false, rasterWarned=false;
    int gpuW=0,gpuH=0;
    std::chrono::steady_clock::time_point nextUpload{}, nextHealthCheck{}, nextRaster{}, nextDraw{};
    std::optional<Layout> layout;
    float lastW=0,lastH=0,lastScale=0,lastX=0,lastY=0;
    int lastTextureW=0,lastTextureH=0;
    void releaseTexture(){
        gpu.reset();
        if(owned&&resource){if(auto g=owner.lock())g->unloadTexture(*resource,false);}
        owned=false;owner.reset();uploadNeeded=true;gpuW=gpuH=0;
    }
    cg::ImageBuffer makeImage() const {
        mce::Image source(uint32(bitmap.w),uint32(bitmap.h),mce::ImageFormat::RGBA8Unorm,mce::ImageUsage::SRGB);
        source.mAlphaUsage=mce::AlphaUsage::Transparent;
        source.setRawImage(mce::Blob(bitmap.rgba.data(),bitmap.rgba.size()));
        return cg::ImageBuffer(std::move(source));
    }
    static bool ready(const std::shared_ptr<BedrockTextureData>& data){
        if(!data)return false;
        TextureLoadState state=data->mTextureLoadState;
        IsMissingTexture missing=data->mIsMissingTexture;
        return (static_cast<unsigned>(state)&static_cast<unsigned>(TextureLoadState::LoadedBit))&&missing!=IsMissingTexture::Yes;
    }
    bool upload(const std::shared_ptr<mce::TextureGroup>& group){
        if(bitmap.rgba.empty())return false;
        if(!resource)resource=std::make_unique<ResourceLocation>(Core::PathView("textures/ui/minecraft_day_counter_v101_runtime"),ResourceFileSystem::Raw);
        // Reuse the allocation for a same-sized label when the current resource
        // is still valid. If the engine refuses, use the original unload/upload path.
        if(owned&&owner.lock()==group&&gpuW==bitmap.w&&gpuH==bitmap.h){
            auto data=gpu.lock();
            if(ready(data)&&group->isLoaded(*resource,false,cg::TextureSetLayerType::Color)){
                mce::ClientTexture const& texture=data->mClientTexture;
                if(texture){
                    try{
                        bool updated=group->updateTextureInPlace(*resource,makeImage());
                        data.reset(); // Do not keep a replaced engine resource alive.
                        if(updated&&!gpu.expired()){
                            uploadNeeded=false;return true;
                        }
                    }catch(std::exception const&){/* Fall back to a full upload. */}
                }
            }
        }
        auto image=makeImage();
        releaseTexture();
        owner=group;owned=true;
        auto& tex=group->uploadTexture(*resource,std::move(image));
        std::shared_ptr<BedrockTextureData> const& data=tex.mBedrockTextureData;
        if(!data)throw std::runtime_error("native upload returned no texture data");
        gpu=data;gpuW=bitmap.w;gpuH=bitmap.h;uploadNeeded=false;
        return true;
    }
    void paint(MinecraftUIRenderContext& ctx,float x0,float y0,float w,float h){
        std::shared_ptr<mce::TextureGroup> const& group=ctx.mTextureGroup;
        if(!group)return;
        auto now=Clock::now();
        if(owner.owner_before(group)||group.owner_before(owner)||gpu.expired())uploadNeeded=true;
        if(!uploadNeeded&&now>=nextHealthCheck){
            nextHealthCheck=now+std::chrono::seconds(1);
            if(!group->isLoaded(*resource,false,cg::TextureSetLayerType::Color))uploadNeeded=true;
        }
        if(uploadNeeded){
            if(now<nextUpload)return;
            nextUpload=now+std::chrono::seconds(2);
            try{
                if(!upload(group))return;
                nextHealthCheck=now+std::chrono::seconds(1);
                // Keep a retry deadline if an upload returns an incomplete handle.
            }catch(std::exception const& ex){
                if(!uploadWarned){uploadWarned=true;self.getLogger().warn("Day Counter texture upload failed: {}",ex.what());}
                return;
            }
        }
        auto data=gpu.lock();
        if(!ready(data)){
            if(now>=nextUpload)uploadNeeded=true;
            return;
        }
        if(w!=lastW||h!=lastH||cfg.scale!=lastScale||cfg.x!=lastX||cfg.y!=lastY||bitmap.w!=lastTextureW||bitmap.h!=lastTextureH){
            layout=place(w,h,float(bitmap.w)/rasterDensity,float(bitmap.h)/rasterDensity,cfg);
            lastW=w;lastH=h;lastScale=cfg.scale;lastX=cfg.x;lastY=cfg.y;lastTextureW=bitmap.w;lastTextureH=bitmap.h;
        }
        if(!layout)return;
        auto [x,y,s]=*layout;
        mce::ClientTexture const& texture=data->mClientTexture;
        if(!texture){
            uploadNeeded=true;if(nextUpload<now)nextUpload=now+std::chrono::seconds(2);return;
        }
        nextUpload={};uploadWarned=false;
        ctx.drawImage(texture,{x+x0,y+y0},{bitmap.w*s/rasterDensity,bitmap.h*s/rasterDensity},{0.f,0.f},{1.f,1.f},false);
        ctx.flushImages(mce::Color(1.f,1.f,1.f),cfg.opacity,material);
    }
    std::mutex mutex;
    bool renderWarned=false, tickWarned=false;
    std::filesystem::path configPath;
    std::optional<std::filesystem::file_time_type> loadedStamp, warnedStamp;
    std::chrono::steady_clock::time_point nextConfigCheck{};

    static bool gameplay(IClientInstance& c){return c.isWorldActive()&&c.isInWorldAndNotShowingAnyMenuScreens()&&!c.isShowingPauseScreen()&&!c.isShowingDeathScreen()&&!c.isShowingServerForm()&&!c.isShowingProgressScreen()&&c.hasLevel();}
    // ModMenuBE owns the settings. Write only for initial creation or migration.
    // Read on a changed modification timestamp, not every frame.
    bool readConfig(){
        try{
            using json=nlohmann::json;
            std::ifstream in(configPath); if(!in)return false;
            json j; in>>j;
            if(!j.is_object())return false;
            auto a=j.value("appearance",json::object()),p=j.value("position",json::object());
            Config n;
            n.enabled=j.value("enabled",true);
            bool legacy=j.value("schemaVersion",1)<2;
            n.scale=a.value("scale",legacy?.7f:1.f);
            if(legacy)n.scale=migrateScale(n.scale);
            n.opacity=a.value("opacity",1.f);
            n.x=p.value("horizontalOffsetPercent",legacy?2.5f:4.f); n.y=p.value("verticalOffsetPercent",legacy?5.f:7.5f);
            n.outlineThickness=a.value("outlineThickness",6);
            // Explicit opacity now controls shadow by itself (zero = off). Older
            // versions wrote zero alongside shadowEnabled=false, so saved settings survive.
            n.shadowOpacity=a.value("shadowOpacity",a.value("shadowEnabled",true)?.5f:0.f);
            auto name=a.value("font",std::string("Arial Black"));
            if(name.empty()||name.size()>128)name="Arial Black";
            std::wstring newFont(name.begin(),name.end());
            n=validate(n);
            if(font!=newFont){font=std::move(newFont);last.reset();maskDay.reset();}
            // One-time migration; write a temporary file then replace the original.
            // If migration fails, retain old values on disk and retry on restart.
            if(legacy){
                // Keep an untouched copy for rollback to 1.0.0.
                auto backup=configPath;backup+=L".v100.bak";
                std::error_code backupError;
                if(!std::filesystem::exists(backup))std::filesystem::copy_file(configPath,backup,std::filesystem::copy_options::none,backupError);
                if(backupError){self.getLogger().warn("Day Counter migration backup failed; original file unchanged.");cfg=n;return true;}
                j["schemaVersion"]=2;j["appearance"]["scale"]=n.scale;
                auto tmp=configPath;tmp+=L".v101.tmp";
                std::ofstream out(tmp);out<<j.dump(2);out.close();
                if(!out||!MoveFileExW(tmp.c_str(),configPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
                    std::error_code ec;std::filesystem::remove(tmp,ec);
                    self.getLogger().warn("Day Counter config migration could not be saved; using converted scale for this session.");
                }
            }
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
            auto finalStamp=std::filesystem::last_write_time(configPath,ec);
            loadedStamp=ec?stamp:finalStamp; warnedStamp.reset();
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
            json defaults={{"schemaVersion",2},{"enabled",true},{"appearance",{{"scale",1.0},{"opacity",1.0},{"font","Arial Black"},{"outlineThickness",6},{"shadowOpacity",.5}}},{"position",{{"horizontalOffsetPercent",4.0},{"verticalOffsetPercent",7.5}}}};
            std::ofstream out(configPath);out<<defaults.dump(2);out.close();
            if(!out)self.getLogger().warn("Could not create Day Counter configuration.");
        }
        refreshConfig(true);
    }
    // GPU cleanup is deferred to the UI render thread, never done in a tick/exit callback.
    void clearWorld(){
        releaseTexture();resource.reset();bitmap={};masks={};maskDay.reset();
        last.reset();lastStyle.reset();layout.reset();lastW=0;
        sampledLevel=nullptr;sampledDay.reset();sampledAt={};wasVisible=false;
        nextUpload={};nextRaster={};nextHealthCheck={};nextDraw={};uploadWarned=false;rasterWarned=false;
    }
    void tick(ll::event::ClientLevelTickEvent& ev){
        std::lock_guard lock(mutex);if(!active||cleanupPending)return;
        // No file access or JSON parsing in the render callback. This checks the
        // modification timestamp at most once a second, even with the HUD disabled.
        refreshConfig();
        if(!cfg.enabled||cfg.opacity<=0){sampledLevel=nullptr;sampledDay.reset();return;}
        auto& level=ev.level();sampledLevel=&level;
        sampledDay=fromTime(level.getTime());sampledAt=Clock::now();
    }
    void exited(){
        std::lock_guard lock(mutex);if(!active)return;
        sampledLevel=nullptr;sampledDay.reset();sampledAt={};cleanupPending=true;
    }
    void render(ll::event::AfterUIRenderEvent& ev){
        if(!active)return;
        auto& ctx=ev.uiRenderContext(); IClientInstance& client=ctx.mClient;
        if(!client.isPrimaryClient())return;
        // Handle world exit even on main-menu frames; do not retain a previous
        // world's texture until another HUD screen happens to be rendered.
        if(cleanupPending){
            std::lock_guard lock(mutex);
            if(cleanupPending.exchange(false))clearWorld();
        }
        if(ev.screenView().getScreenName()!="hud_screen")return;
        if(!gameplay(client)||client.isMultiPlayerClient()){wasVisible=false;return;}
        std::lock_guard lock(mutex);
        if(!active||cleanupPending)return;
        if(!cfg.enabled||cfg.opacity<=0){wasVisible=false;return;}
        auto* p=client.getLocalPlayer();
        if(!p||!p->mLevel){wasVisible=false;return;}
        auto& level=p->getLevel();auto now=Clock::now();
        if(now<nextDraw)return;
        // On first visible frame, world change, or unusually stale/missing tick
        // sample, read the same proven getter directly. Otherwise use tick data.
        // No elapsed-time estimation; negative/unavailable time remains hidden.
        if(!wasVisible||sampledLevel!=&level||now-sampledAt>=std::chrono::milliseconds(250)){
            sampledLevel=&level;sampledDay=fromTime(level.getTime());sampledAt=now;
        }
        wasVisible=true;
        if(!sampledDay)return;
        auto const& day=*sampledDay;auto style=rasterStyle(cfg);
        bool changed=last!=day.number||lastStyle!=style;
        if(changed||bitmap.rgba.empty()){
            // A failed generation never leaves a stale day visible. Throttle
            // retries; a new day/style can be handled immediately once healthy.
            if(now<nextRaster)return;
            nextRaster=now+std::chrono::seconds(2);
            try{
                if(maskDay!=day.number||maskOutline!=style.outlineThickness||masks.fill.empty()){
                    masks=rasterMasks(day.label(),font,style.outlineThickness);
                    if(masks.fill.empty())return;
                    maskDay=day.number;maskOutline=style.outlineThickness;
                }
                // Shadow-only changes reuse the coverage/outline masks.
                bitmap=composeMasks(masks,3*rasterDensity,style.shadowOpacity,day.milestone);
                if(bitmap.rgba.empty())return;
                last=day.number;lastStyle=style;uploadNeeded=true;nextRaster={};rasterWarned=false;
            }catch(std::exception const& ex){
                if(!rasterWarned){rasterWarned=true;self.getLogger().warn("Day Counter raster failed: {}",ex.what());}
                return;
            }
        }
        auto rect=ctx.getFullClippingRectangle();
        paint(ctx,rect._x0,rect._y0,rect._x1-rect._x0,rect._y1-rect._y0);
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    bool load(){try{initConfig();return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){
        if(active)return true;
        renderWarned=false;tickWarned=false;cleanupPending=false;
        auto& bus=ll::event::EventBus::getInstance();
        tickListener=bus.emplaceListener<ll::event::ClientLevelTickEvent>([this](auto& ev){try{tick(ev);}catch(std::exception const& ex){std::lock_guard lock(mutex);if(!tickWarned){tickWarned=true;self.getLogger().warn("Day Counter tick error: {}",ex.what());}}});
        exitListener=bus.emplaceListener<ll::event::ClientExitLevelEvent>([this](auto&){exited();});
        listener=bus.emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){try{render(ev);}catch(std::exception const& ex){std::lock_guard lock(mutex);nextDraw=Clock::now()+std::chrono::seconds(2);if(!renderWarned){renderWarned=true;self.getLogger().warn("Day Counter render error: {}",ex.what());}}});
        active=bool(listener)&&bool(tickListener)&&bool(exitListener);
        if(!active)disable();return active;
    }
    bool disable(){
        active=false;
        auto& bus=ll::event::EventBus::getInstance();
        if(listener){bus.removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}
        if(tickListener){bus.removeListener<ll::event::ClientLevelTickEvent>(tickListener);tickListener.reset();}
        if(exitListener){bus.removeListener<ll::event::ClientExitLevelEvent>(exitListener);exitListener.reset();}
        {std::lock_guard lock(mutex);cleanupPending=false;clearWorld();}
        return true;
    }
};
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

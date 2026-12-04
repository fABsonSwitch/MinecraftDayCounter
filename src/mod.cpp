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
namespace daycounter {
// 2x supersampling at reference scale; the original 82px Arial Black face,
// outline radius and 3px shadow offset are unchanged in logical coordinates.
constexpr int rasterDensity=2;
static Bitmap raster(const std::string& label,const std::wstring& font,int outline,float shadowOpacity,bool milestone) {
    constexpr int fontHeight=82*rasterDensity;
    HDC dc=CreateCompatibleDC(nullptr); if(!dc)return {};
    HFONT f=CreateFontW(-fontHeight,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,font.c_str());
    if(!f){DeleteDC(dc);return {};}
    auto oldFont=SelectObject(dc,f); std::wstring text(label.begin(),label.end()); SIZE size{};
    if(!GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&size)){SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);return {};}
    int radius=outline*rasterDensity, pad=radius+5*rasterDensity,w=size.cx+2*pad,h=size.cy+2*pad;
    if(w<=0||h<=0||w>8192||h>1024){SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);return {};}
    std::vector<std::uint8_t> fill;
    try{fill.resize(std::size_t(w)*h);}catch(...){SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);throw;}
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void* raw=nullptr;HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
    if(!bmp||!raw){if(bmp)DeleteObject(bmp);SelectObject(dc,oldFont);DeleteObject(f);DeleteDC(dc);return {};}
    auto oldBmp=SelectObject(dc,bmp);auto pixels=static_cast<unsigned char*>(raw);std::memset(pixels,0,std::size_t(w)*h*4);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));BOOL ok=TextOutW(dc,pad,pad,text.c_str(),int(text.size()));GdiFlush();
    for(std::size_t i=0;i<fill.size();++i)fill[i]=pixels[4*i+1];
    SelectObject(dc,oldBmp);DeleteObject(bmp);SelectObject(dc,oldFont);DeleteDC(dc);DeleteObject(f);
    if(!ok)return {};
    return compose(fill,w,h,radius,3*rasterDensity,shadowOpacity,milestone);
}
class Mod {
    ll::mod::NativeMod& self=*ll::mod::NativeMod::current();
    ll::event::ListenerPtr listener;
    Config cfg;
    std::wstring font=L"Arial Black";
    std::optional<RasterStyle> lastStyle;
    std::optional<std::int64_t> last;
    Bitmap bitmap;
    std::weak_ptr<mce::TextureGroup> owner;
    std::weak_ptr<BedrockTextureData> gpu;
    std::unique_ptr<ResourceLocation> resource;
    const HashedString material{"ui_textured_and_glcolor"};
    bool owned=false, uploadNeeded=true;
    std::chrono::steady_clock::time_point nextUpload{}, nextHealthCheck{}, nextRaster{};
    std::optional<Layout> layout;
    float lastW=0,lastH=0,lastScale=0,lastX=0,lastY=0;
    int lastTextureW=0,lastTextureH=0;
    void releaseTexture(){
        gpu.reset();
        if(owned&&resource){if(auto g=owner.lock())g->unloadTexture(*resource,false);}
        owned=false;owner.reset();uploadNeeded=true;
    }
    bool upload(const std::shared_ptr<mce::TextureGroup>& group){
        if(bitmap.rgba.empty())return false;
        releaseTexture();
        if(!resource)resource=std::make_unique<ResourceLocation>(Core::PathView("textures/ui/minecraft_day_counter_v101_runtime"),ResourceFileSystem::Raw);
        // ImageBuffer(ImageDescription) is MCNAPI in this SDK. Use the
        // exported ImageBuffer(Image&&) overload instead.
        mce::Image source(uint32(bitmap.w),uint32(bitmap.h),mce::ImageFormat::RGBA8Unorm,mce::ImageUsage::SRGB);
        source.mAlphaUsage=mce::AlphaUsage::Transparent;
        source.setRawImage(mce::Blob(bitmap.rgba.data(),bitmap.rgba.size()));
        cg::ImageBuffer image(std::move(source));
        owner=group;owned=true;
        auto& tex=group->uploadTexture(*resource,std::move(image));
        std::shared_ptr<BedrockTextureData> const& data=tex.mBedrockTextureData;
        if(!data)throw std::runtime_error("native upload returned no texture data");
        gpu=data;uploadNeeded=false;
        return true;
    }
    void paint(MinecraftUIRenderContext& ctx,float x0,float y0,float w,float h){
        std::shared_ptr<mce::TextureGroup> const& group=ctx.mTextureGroup;
        if(!group)return;
        auto now=std::chrono::steady_clock::now();
        if(owner.lock()!=group||gpu.expired())uploadNeeded=true;
        if(!uploadNeeded&&now>=nextHealthCheck){
            nextHealthCheck=now+std::chrono::seconds(1);
            if(!group->isLoaded(*resource,false,cg::TextureSetLayerType::Color))uploadNeeded=true;
        }
        if(uploadNeeded){
            if(now<nextUpload)return;
            nextUpload=now+std::chrono::seconds(2);
            try{if(!upload(group))return;nextHealthCheck=now+std::chrono::seconds(2);nextUpload={};}
            catch(std::exception const& ex){self.getLogger().warn("Day Counter texture upload failed: {}",ex.what());return;}
        }
        auto data=gpu.lock();if(!data)return;
        TextureLoadState state=data->mTextureLoadState;
        IsMissingTexture missing=data->mIsMissingTexture;
        if(!(static_cast<unsigned>(state)&static_cast<unsigned>(TextureLoadState::LoadedBit))||missing==IsMissingTexture::Yes)return;
        if(w!=lastW||h!=lastH||cfg.scale!=lastScale||cfg.x!=lastX||cfg.y!=lastY||bitmap.w!=lastTextureW||bitmap.h!=lastTextureH){
            layout=place(w,h,float(bitmap.w)/rasterDensity,float(bitmap.h)/rasterDensity,cfg);
            lastW=w;lastH=h;lastScale=cfg.scale;lastX=cfg.x;lastY=cfg.y;lastTextureW=bitmap.w;lastTextureH=bitmap.h;
        }
        if(!layout)return;
        auto [x,y,s]=*layout;
        mce::ClientTexture const& texture=data->mClientTexture;
        if(!texture||!texture.get()||std::holds_alternative<std::monostate>(*texture.get())){
            uploadNeeded=true;nextUpload=now+std::chrono::seconds(2);return;
        }
        ctx.drawImage(texture,{x+x0,y+y0},{bitmap.w*s/rasterDensity,bitmap.h*s/rasterDensity},{0.f,0.f},{1.f,1.f},false);
        ctx.flushImages(mce::Color(1.f,1.f,1.f),cfg.opacity,material);
    }
    std::mutex mutex;
    bool active=false, renderWarned=false;
    std::filesystem::path configPath;
    std::optional<std::filesystem::file_time_type> loadedStamp, warnedStamp;
    std::chrono::steady_clock::time_point nextConfigCheck{};

    static bool gameplay(IClientInstance& c){return c.isPrimaryClient()&&c.isWorldActive()&&c.isInWorldAndNotShowingAnyMenuScreens()&&!c.isShowingPauseScreen()&&!c.isShowingDeathScreen()&&!c.isShowingServerForm()&&!c.isShowingProgressScreen()&&c.hasLevel();}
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
            if(font!=newFont){font=std::move(newFont);last.reset();}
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
                if(last!=day->number||lastStyle!=style||(bitmap.rgba.empty()&&std::chrono::steady_clock::now()>=nextRaster)){
                    nextRaster=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                    bitmap=raster(day->label(),font,style.outlineThickness,style.shadowOpacity,day->milestone);
                    last=day->number;lastStyle=style;uploadNeeded=true;nextUpload={};
                }
                if(!bitmap.rgba.empty())paint(ctx,x0,y0,x1-x0,y1-y0);
            }}
        }
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    bool load(){try{initConfig();return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){renderWarned=false;uploadNeeded=true;nextUpload={};nextRaster={};last.reset();lastStyle.reset();bitmap={};auto& bus=ll::event::EventBus::getInstance();listener=bus.emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){try{render(ev);}catch(std::exception const& ex){if(!renderWarned){renderWarned=true;self.getLogger().warn("Day Counter render error: {}",ex.what());}}});active=bool(listener);if(!active)disable();return active;}
    bool disable(){{std::lock_guard lock(mutex);active=false;releaseTexture();resource.reset();last.reset();lastStyle.reset();bitmap={};layout.reset();lastW=0;}auto& bus=ll::event::EventBus::getInstance();if(listener){bus.removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}return true;}
};
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

// ModMenuBE adapter revision: only the day label is rendered by this mod.
#include "day_core.h"
#include "CinematicBridge.h"
#include "CinematicLayout.h"
#include "Visibility.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/memory/Symbol.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/gui/screens/InGamePlayScreen.h"
#include "mc/client/gui/oreui/Scene.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/renderer/game/GameRenderer.h"
#include "mc/client/gui/screens/UIScene.h"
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
#include <type_traits>
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include <limits>
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/Level.h"
#include <Windows.h>
#include "font_cache.h"
#include "NativeLabelQuad.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <vector>
namespace daycounter {
namespace {
thread_local FrameDrawGate frameDraw;
struct FrameScope {
    FrameScope() noexcept {frameDraw.begin();}
    ~FrameScope(){frameDraw.end();}
};
void drawContextFallback(MinecraftUIRenderContext& ctx) noexcept;
void drawLateNative(ScreenContext& ctx) noexcept;
void drawWorldFallback(ScreenContext& ctx) noexcept;
void drawBedFallback(ScreenContext& ctx,std::string_view scene) noexcept;
void reportMissingFrame() noexcept;
thread_local bool lateNativeActive=false;
LL_TYPE_INSTANCE_HOOK(DayCounterFrame, ll::memory::HookPriority::Normal, GameRenderer,
    &GameRenderer::renderCurrentFrame, void, float alpha) {
    if(frameDraw.active){origin(alpha);return;}
    FrameScope frame;
    origin(alpha);
    if(frameDraw.available())reportMissingFrame();
}
// SDK v26.60.13 GameRenderer::_checkAndDrawInputUI(ScreenContext&).
// This is an optional late engine UI stage, independent of ScreenView callbacks.
// Resolve the declared native member at runtime; never fabricate a ScreenContext.
LL_TYPE_INSTANCE_HOOK(DayCounterLateUI,ll::memory::HookPriority::Normal,GameRenderer,
    ::ll::memory::SymbolView{"?_checkAndDrawInputUI@GameRenderer@@QEAAXAEAVScreenContext@@@Z"},void,::ScreenContext& context){
    origin(context);
    if(frameDraw.available()&&!lateNativeActive)drawLateNative(context);
}
// Use a still-live engine-owned context, not a fabricated render context or a
// retained pointer. Only a hidden-HUD/sleep frame that did not draw may fall back.
LL_TYPE_INSTANCE_HOOK(DayCounterContextEnd, ll::memory::HookPriority::Normal, MinecraftUIRenderContext,
    &MinecraftUIRenderContext::$dtor, void) {
    if(frameDraw.available()&&!lateNativeActive)drawContextFallback(*this);
    origin();
}
LL_TYPE_INSTANCE_HOOK(DayCounterWorldUI,ll::memory::HookPriority::Normal,InGamePlayScreen,
    &InGamePlayScreen::$render,void,::ScreenContext& context,::FrameRenderObject const& frame){
    origin(context,frame);
    if(frameDraw.available())drawWorldFallback(context);
}
LL_TYPE_INSTANCE_HOOK(DayCounterOreUI,ll::memory::HookPriority::Normal,OreUI::Scene,
    &OreUI::Scene::$render,void,::ScreenContext& context,::FrameRenderObject const& frame){
    origin(context,frame);
    if(frameDraw.available())drawBedFallback(context,getScreenName());
}
}
class Mod {
    ll::mod::NativeMod& self=*ll::mod::NativeMod::current();
    ll::event::ListenerPtr listener, tickListener, exitListener;
    Config cfg;
    cs_bridge::Bridge cinematicBridge;
    FontCache fonts;
    RasterWorkspace workspace;
    std::filesystem::path fontFolder;
    std::optional<std::pair<Font,Family>> warnedFont;
    std::chrono::steady_clock::time_point bridgeUntil{};
    bool fontMenuInitialized=false; // config/tick thread
    std::optional<FillKey> cachedFill;
    std::optional<RasterStyle> desiredStyle;
    std::optional<std::int64_t> styleDay;
    std::uint64_t styleRevision=0;
    std::optional<std::uint64_t> appliedConfigRevision;
    bool frameHookInstalled=false, contextHookInstalled=false, lateHookInstalled=false,worldHookInstalled=false,oreHookInstalled=false;
    std::chrono::steady_clock::time_point nextMissingReport{};
    bool lateDrawLogged=false, missedGameplayDraw=false, missedBedDraw=false;
    NativeLabelQuad nativeQuad;
    // Tick owns its config and file state; renderer owns its image/GPU state.
    // The only cross-thread lock copies a small snapshot, never performs I/O or rasterization.
    using Clock=std::chrono::steady_clock;
    struct Snapshot {Config config;std::uint64_t revision=0,epoch=0;Level const* level=nullptr;std::optional<Day> day;Clock::time_point at{};};
    Snapshot published,renderSnapshot;
    // Release-publish only after a complete snapshot update under stateMutex.
    // Renderer copies it at most once per publication, not once per HUD frame.
    std::atomic_uint64_t publication{0};
    std::uint64_t seenPublication=0;
    bool snapshotValid=false;
    std::mutex stateMutex,tickMutex,renderMutex;
    Config tickConfig;
    std::uint64_t configRevision=0;
    std::atomic_bool show{true};
    std::atomic_bool cleanupPending{false};
    std::atomic_bool active{false};
    bool wasVisible=false;
    bool remoteTimeLogged=false; // renderer-owned, once per world
#ifdef DAYCOUNTER_DIAGNOSTICS
    std::uint64_t draws=0,compositions=0,rasters=0,allocations=0,uploads=0;
    std::atomic_uint64_t timeSamples{0},configReloads{0};
    std::size_t peakVectorBytes=0;
    Clock::duration visibleWork{};
    struct Measure {Clock::duration& total;Clock::time_point start=Clock::now();~Measure(){total+=Clock::now()-start;}};
#endif
    Level const* fallbackLevel=nullptr;
    std::optional<Day> fallbackDay;
    Clock::time_point fallbackAt{};
    std::optional<RasterStyle> lastStyle;
    std::optional<std::int64_t> last;
    Bitmap bitmap;
    Masks masks;
    int maskOutline=0;
    std::weak_ptr<mce::TextureGroup> owner;
    std::weak_ptr<BedrockTextureData> gpu;
    std::unique_ptr<ResourceLocation> resource;
    const HashedString material{"ui_textured_and_glcolor"};
    bool owned=false, uploadNeeded=true, uploadWarned=false, rasterWarned=false;
    int gpuW=0,gpuH=0;
    std::chrono::steady_clock::time_point nextUpload{}, nextHealthCheck{}, nextRaster{}, nextDraw{};
    std::optional<Layout> layout;
    float lastW=0,lastH=0,lastScale=0,lastX=0,lastY=0;
    int lastTextureW=0,lastTextureH=0,lastDensity=0;
    float drawWidth=0,drawHeight=0;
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
                            uploadNeeded=false;
#ifdef DAYCOUNTER_DIAGNOSTICS
                            ++uploads;
#endif
                            return true;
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
#ifdef DAYCOUNTER_DIAGNOSTICS
        ++allocations;++uploads;
#endif
        return true;
    }
    void paint(MinecraftUIRenderContext* ui,ScreenContext& screen,IClientInstance& client,
               float x0,float y0,float w,float h,Clock::time_point now){
        std::shared_ptr<mce::TextureGroup> group=ui?static_cast<std::shared_ptr<mce::TextureGroup> const&>(ui->mTextureGroup):client.getTextureGroup();
        if(!group)return;
        auto data=gpu.lock();
        if(owner.owner_before(group)||group.owner_before(owner)||!data)uploadNeeded=true;
        if(!uploadNeeded&&now>=nextHealthCheck){
            nextHealthCheck=now+std::chrono::seconds(1);
            if(!group->isLoaded(*resource,false,cg::TextureSetLayerType::Color))uploadNeeded=true;
        }
        if(uploadNeeded){
            if(now<nextUpload)return;
            data.reset(); // Do not pin obsolete data across upload/unload.
            nextUpload=now+std::chrono::seconds(2);
            try{
                if(!upload(group))return;
                nextHealthCheck=now+std::chrono::seconds(1);
                data=gpu.lock();
                // Keep a retry deadline if an upload returns an incomplete handle.
            }catch(std::exception const& ex){
                if(!uploadWarned){uploadWarned=true;self.getLogger().warn("Day Counter texture upload failed: {}",ex.what());}
                return;
            }
        }
        if(!ready(data)){
            if(now>=nextUpload)uploadNeeded=true;
            return;
        }
        int density=lastStyle->density; // bitmap is always the last successfully composed style
        if(w!=lastW||h!=lastH||cfg.scale!=lastScale||cfg.x!=lastX||cfg.y!=lastY||bitmap.w!=lastTextureW||bitmap.h!=lastTextureH||density!=lastDensity){
            layout=place(w,h,float(bitmap.w)/density,float(bitmap.h)/density,cfg);
            if(layout){drawWidth=bitmap.w*layout->s/density;drawHeight=bitmap.h*layout->s/density;}
            lastDensity=density;
            lastW=w;lastH=h;lastScale=cfg.scale;lastX=cfg.x;lastY=cfg.y;lastTextureW=bitmap.w;lastTextureH=bitmap.h;
        }
        if(!layout)return;
        auto x=layout->x,y=layout->y;
        mce::ClientTexture const& texture=data->mClientTexture;
        if(!texture){
            uploadNeeded=true;if(nextUpload<now)nextUpload=now+std::chrono::seconds(2);return;
        }
        nextUpload={};uploadWarned=false;
        // Claim only when a valid texture and placement are ready to submit.
        if(frameDraw.active&&!frameDraw.available())return;
        if(ui){
            ui->drawImage(texture,{x+x0,y+y0},{drawWidth,drawHeight},{0.f,0.f},{1.f,1.f},false);
            ui->flushImages(mce::Color(1.f,1.f,1.f),cfg.opacity,material);
        }else{
            GuiData& gui=*client.getGuiData();
            ScreenSizeData const& sizes=gui.mScreenSizeData;Vec2 const& size=sizes.clientUIScreenSize;
            if(!nativeQuad.draw(screen,texture,material,size.x,size.y,x+x0,y+y0,drawWidth,drawHeight,cfg.opacity))return;
        }
        if(frameDraw.active)frameDraw.claim();
#ifdef DAYCOUNTER_DIAGNOSTICS
        ++draws;
#endif
    }
    bool renderWarned=false, tickWarned=false;
    std::filesystem::path configPath;
    std::optional<std::filesystem::file_time_type> loadedStamp, warnedStamp;
    std::chrono::steady_clock::time_point nextConfigCheck{};

    static bool gameplay(IClientInstance& c){return c.isWorldActive()&&c.isInWorldAndNotShowingAnyMenuScreens()&&!c.isShowingPauseScreen()&&!c.isShowingDeathScreen()&&!c.isShowingServerForm()&&!c.isShowingProgressScreen()&&c.hasLevel();}
    // ModMenuBE owns the settings. Write only for initial creation or migration.
    // Read on a changed modification timestamp, not every frame.
    using json=nlohmann::json;
    template<class T> static T field(json const& obj,const char* key,T fallback){
        try{auto i=obj.find(key);if(i==obj.end())return fallback;
            if constexpr(std::is_same_v<T,bool>){if(!i->is_boolean())return fallback;}
            else if constexpr(std::is_arithmetic_v<T>){if(!i->is_number())return fallback;
                if constexpr(std::is_integral_v<T>){double v=i->get<double>();if(!std::isfinite(v)||v<double(std::numeric_limits<T>::lowest())||v>double(std::numeric_limits<T>::max()))return fallback;}
            }
            else if constexpr(std::is_same_v<T,std::string>){if(!i->is_string())return fallback;}
            return i->get<T>();
        }catch(...){return fallback;}
    }
    static json defaults(){return {{"schemaVersion",6},{"discoverFonts",true},{"refreshFonts",false},{"enabled",true},{"ultraLightweight",false},{"hideWhenHudHidden",false},{"showWhileSleeping",true},{"appearance",{{"scale",1.0},{"opacity",1.0},{"font","original"},{"fontFamily",""},{"outlineThickness",6},{"shadowOpacity",.5},{"shadowDistance",3.0},{"shadowDirection",90.0},{"baseColor","#FFFFFF"},{"baseColorPreset","custom"},{"milestoneColor","#FF0000"},{"milestoneColorPreset","custom"}}},{"milestones",{{"enabled",true},{"interval",10},{"includeDayZero",true}}},{"position",{{"horizontalOffsetPercent",4.0},{"verticalOffsetPercent",7.5}}}};}
    static std::uint32_t readColor(json const& a,const char* preset,const char* custom,std::uint32_t fallback){
        auto p=field(a,preset,std::string("custom"));
        if(p!="custom")if(auto c=parseColor(p))return *c;
        return parseColor(field(a,custom,std::string{})).value_or(fallback);
    }
    bool readConfig(){
        try{
            std::ifstream in(configPath);if(!in)return false;
            json j;in>>j;in.close();if(!j.is_object())return false;
            auto object=[&](const char* k){auto it=j.find(k);return it!=j.end()&&it->is_object()?*it:json::object();};
            auto a=object("appearance"),p=object("position"),m=object("milestones");
            auto version=field(j,"schemaVersion",1);bool legacy=version<2;
            Config n;n.discoverFonts=field(j,"discoverFonts",true);n.refreshFonts=field(j,"refreshFonts",false);n.ultraLightweight=field(j,"ultraLightweight",false);n.enabled=field(j,"enabled",true);n.hideWhenHudHidden=field(j,"hideWhenHudHidden",false);n.showWhileSleeping=field(j,"showWhileSleeping",true);
            n.scale=field(a,"scale",legacy?.7f:1.f);if(legacy)n.scale=migrateScale(n.scale);
            n.opacity=field(a,"opacity",1.f);n.x=field(p,"horizontalOffsetPercent",legacy?2.5f:4.f);n.y=field(p,"verticalOffsetPercent",legacy?5.f:7.5f);
            n.outlineThickness=field(a,"outlineThickness",6);
            n.shadowOpacity=field(a,"shadowOpacity",field(a,"shadowEnabled",true)?.5f:0.f);
            n.shadowDistance=field(a,"shadowDistance",3.f);n.shadowDirection=field(a,"shadowDirection",90.f);
            auto fontId=field(a,"font",std::string("original"));
            if(a.contains("font")&&a["font"].is_number_integer()){
                auto i=field(a,"font",-1);if(i>=0&&i<int(fontIds.size()))fontId=std::string(fontIds[unsigned(i)]);
            }
            n.font=parseFont(fontId);n.family=fontId=="system_manual"?Family::from(field(a,"fontFamily",std::string{})):systemFamily(fontId);
            n.baseColor=readColor(a,"baseColorPreset","baseColor",0xffffff);n.milestoneColor=readColor(a,"milestoneColorPreset","milestoneColor",0xff0000);
            n.milestonesEnabled=field(m,"enabled",true);n.includeDayZero=field(m,"includeDayZero",true);n.milestoneInterval=field(m,"interval",10);
            n=validate(n);
            if(version<6){
                auto backup=configPath;backup+=L".pre-v108.bak";std::error_code ec;
                if(!std::filesystem::exists(backup,ec)&&!ec)std::filesystem::copy_file(configPath,backup,std::filesystem::copy_options::none,ec);
                if(!ec){
                    auto d=defaults(); // Keep unrecognised existing keys, fill missing menu fields.
                    for(auto it=d.begin();it!=d.end();++it){
                        if(it->is_object()){
                            if(!j.contains(it.key())||!j[it.key()].is_object())j[it.key()]=json::object();
                            for(auto v=it->begin();v!=it->end();++v)if(!j[it.key()].contains(v.key()))j[it.key()][v.key()]=v.value();
                        }else if(!j.contains(it.key()))j[it.key()]=it.value();
                    }
                    j["schemaVersion"]=6;j["appearance"]["scale"]=n.scale;j["appearance"]["font"]=fontId=="system_manual"?fontId:(n.family.name().empty()?std::string(fontIds[unsigned(n.font)]):std::string(systemPrefix)+std::string(n.family.name()));
                    j["appearance"]["shadowOpacity"]=n.shadowOpacity;j["position"]["horizontalOffsetPercent"]=n.x;j["position"]["verticalOffsetPercent"]=n.y;
                    auto tmp=configPath;tmp+=L".v108.tmp";std::ofstream out(tmp);out<<j.dump(2);out.close();
                    if(!out||!MoveFileExW(tmp.c_str(),configPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::filesystem::remove(tmp,ec);self.getLogger().warn("Day Counter migration not saved; keeping settings for this session.");}
                }else self.getLogger().warn("Day Counter backup failed; original config left untouched.");
            }
            bool refreshList=fontMenuInitialized&&(tickConfig.refreshFonts!=n.refreshFonts||tickConfig.discoverFonts!=n.discoverFonts);
            if(tickConfig!=n){tickConfig=n;++configRevision;}
            if(refreshList)refreshFontMenu();
#ifdef DAYCOUNTER_DIAGNOSTICS
            ++configReloads;
#endif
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
        if(!force&&((loadedStamp&&*loadedStamp==stamp)||(warnedStamp&&*warnedStamp==stamp)))return;
        if(readConfig()){
            auto finalStamp=std::filesystem::last_write_time(configPath,ec);
            loadedStamp=ec?stamp:finalStamp; warnedStamp.reset();
            self.getLogger().info("Day Counter settings loaded; use ModMenuBE to edit appearance.");
        }else if(!warnedStamp||*warnedStamp!=stamp){
            warnedStamp=stamp;
            self.getLogger().warn("Day Counter configuration unreadable; keeping last valid settings.");
        }
    }
    // ModMenuBE's documented static choices format. Rebuild before menu discovery;
    // no new UI overlay or unsupported runtime refresh API.
    void refreshFontMenu(){
        auto path=configPath.parent_path().parent_path()/"modmenu.json";
        auto begin=Clock::now();
        try{
            std::ifstream in(path);if(!in)return;
            auto j=json::parse(in);in.close();
            for(auto& file:j.at("config").at("files"))for(auto& section:file.at("sections"))for(auto& option:section.at("options")){
                if(option.value("key",std::string{})!="appearance.font")continue;
                auto& choices=option.at("choices");
                auto next=json::array();
                for(auto const& choice:choices)if(!choice.value("value",std::string{}).starts_with(systemPrefix))next.push_back(choice);
                std::vector<std::string> names;if(tickConfig.discoverFonts)names=installedFontFamilies();
                bool present=false;auto requested=tickConfig.family.name();
                for(auto const& name:names){
                    auto id=std::string(systemPrefix)+name;
                    next.push_back({{"value",id},{"label",name+" (Windows)"}});
                    if(name==requested)present=true;
                }
                if(!requested.empty()&&!present)next.push_back({{"value",std::string(systemPrefix)+std::string(requested)},{"label",std::string(requested)+" (saved; fallback if unavailable)"}});
                if(choices!=next){
                    choices=std::move(next);auto tmp=path;tmp+=L".font.tmp";
                    std::ofstream out(tmp);out<<j.dump(2);out.close();
                    if(!out||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::error_code ec;std::filesystem::remove(tmp,ec);throw std::runtime_error("could not update font choices");}
                }
                self.getLogger().info("Day Counter startup font discovery: {} Windows families, {} ms; reopen/refresh ModMenuBE to reload choices.",names.size(),std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-begin).count());
                return;
            }
        }catch(std::exception const& e){self.getLogger().warn("Day Counter font menu kept unchanged: {}",e.what());}
    }
    void initConfig(){
        configPath=self.getConfigDir()/"config.json";fontFolder=configPath.parent_path().parent_path()/"assets"/"fonts";
        std::filesystem::create_directories(configPath.parent_path());
        if(!std::filesystem::exists(configPath)){
            std::ofstream out(configPath);out<<defaults().dump(2);out.close();if(!out)self.getLogger().warn("Could not create Day Counter configuration.");
        }
        refreshConfig(true);refreshFontMenu();fontMenuInitialized=true;
        std::lock_guard lock(stateMutex);published.config=tickConfig;published.revision=configRevision;show=tickConfig.enabled&&tickConfig.opacity>0;publication.fetch_add(1,std::memory_order_release);
    }
    // GPU cleanup is deferred to the UI render thread, never done in a tick/exit callback.
    void clearWorld(){
        nativeQuad.reset();
        cinematicBridge.reset();bridgeUntil={};
#ifdef DAYCOUNTER_DIAGNOSTICS
        self.getLogger().info("Day Counter diagnostics: draws={} compositions={} GDI rasters={} GPU allocations={} uploads={} time samples={} config reloads={} peak vector bytes={} total visible work ms={}",draws,compositions,rasters,allocations,uploads,timeSamples.exchange(0),configReloads.exchange(0),peakVectorBytes,std::chrono::duration<double,std::milli>(visibleWork).count());
        draws=compositions=rasters=allocations=uploads=0;peakVectorBytes=0;visibleWork={};
#endif
        releaseTexture();resource.reset();bitmap={};masks={};workspace={};fonts.reset();cachedFill.reset();maskOutline=0;warnedFont.reset();snapshotValid=false;appliedConfigRevision.reset();
        last.reset();lastStyle.reset();desiredStyle.reset();styleDay.reset();layout.reset();lastW=0;
        fallbackLevel=nullptr;fallbackDay.reset();fallbackAt={};wasVisible=false;remoteTimeLogged=false;
        nextUpload={};nextRaster={};nextHealthCheck={};nextDraw={};uploadWarned=false;rasterWarned=false;nextMissingReport={};lateDrawLogged=false;missedGameplayDraw=false;missedBedDraw=false;
    }
    void tick(ll::event::ClientLevelTickEvent& ev){
        std::lock_guard serial(tickMutex);if(!active)return;
        std::uint64_t epoch;{std::lock_guard lock(stateMutex);epoch=published.epoch;}
        refreshConfig(); // filesystem and JSON work never under the snapshot lock
        auto& level=ev.level();std::optional<Day> day;
        bool visible=tickConfig.enabled&&tickConfig.opacity>0;
        if(visible){day=fromTime(level.getTime());
#ifdef DAYCOUNTER_DIAGNOSTICS
            ++timeSamples;
#endif
        }
        auto now=Clock::now();
        {std::lock_guard lock(stateMutex);if(!active||epoch!=published.epoch)return;
         if(published.revision!=configRevision){published.config=tickConfig;published.revision=configRevision;}
         published.level=visible?&level:nullptr;published.day=day;published.at=now;if(show.load(std::memory_order_relaxed)!=visible)show.store(visible);
         publication.fetch_add(1,std::memory_order_release);}
    }
    void exited(){
        std::lock_guard lock(stateMutex);if(!active)return;
        ++published.epoch;published.level=nullptr;published.day.reset();published.at={};cleanupPending=true;publication.fetch_add(1,std::memory_order_release);
    }
    void render(ll::event::AfterUIRenderEvent& ev){
        if(!active||(!cleanupPending&&!show))return;
        auto& ctx=ev.uiRenderContext();
        if(!ctx.mClient.isPrimaryClient())return;
        renderContext(ctx.mClient,ctx.mScreenContext,&ctx,ev.screenView().getScreenName(),false);
    }
    void renderContext(IClientInstance& client,ScreenContext& screen,MinecraftUIRenderContext* ui,std::string_view view,bool fallback){
        if(!active)return;
        if(!client.isPrimaryClient()||(!cleanupPending&&!show))return;
        bool const scoped=frameDraw.active;
        if(scoped&&!frameDraw.available()&&!cleanupPending)return;
        // Preserve the original HUD callback even if a renderer invokes it
        // outside the frame scope; never use an unscoped second drawing path.
        if(!scoped&&fallback&&!cleanupPending)return;
        std::lock_guard life(renderMutex);if(!active)return;
        if(cleanupPending.exchange(false))clearWorld();
        if(!show||(!scoped&&fallback))return;
        if(!snapshotValid||seenPublication!=publication.load(std::memory_order_acquire)){
            std::lock_guard lock(stateMutex);renderSnapshot=published;
            seenPublication=publication.load(std::memory_order_relaxed);snapshotValid=true;
        }
        auto const& snap=renderSnapshot;
        if(!appliedConfigRevision||*appliedConfigRevision!=snap.revision){
            if(appliedConfigRevision&&cfg.refreshFonts!=snap.config.refreshFonts&&fonts.usingFallback()){
                fonts.reset();cachedFill.reset();lastStyle.reset();nextRaster={};
            }
            cfg=snap.config;appliedConfigRevision=snap.revision;
        }
        if(cleanupPending||!cfg.enabled||cfg.opacity<=0){wasVisible=false;return;}
        bool const validWorld=client.isWorldActive()&&client.hasLevel()&&!client.isExitingLevel();
        bool const blocked=client.isShowingPauseScreen()||client.isShowingDeathScreen()||
            client.isShowingServerForm()||client.isShowingProgressScreen()||client.isShowingLoadingScreen()||
            client.isShowingWorldProgressScreen()||client.isShowingRealmsProgressScreen();
        if(!validWorld||blocked){cinematicBridge.reset();wasVisible=false;return;}
        auto* p=client.getLocalPlayer();if(!p||!p->mLevel){cinematicBridge.reset();wasVisible=false;return;}
        bool const sleeping=p->isSleeping();
        auto bridgeNow=Clock::now();
        if(sleeping)bridgeUntil=bridgeNow+std::chrono::seconds(65);
        bool cinematic=false;
        if(sleeping||bridgeNow<bridgeUntil){
            if(scoped&&frameDraw.cinematic)cinematic=*frameDraw.cinematic;
            else {cinematic=cinematicBridge.activeFrame(bridgeNow);if(scoped&&cinematic)frameDraw.cinematic=true;}
        }else cinematicBridge.reset();
        bool const hidden=client.getOptions().getHideHud();
        if(!shouldShow(cfg,validWorld,blocked,sleeping||cinematic,hidden)){wasVisible=false;return;}
        bool const normal=gameplay(client);
        // Only resolve top scene on special frames. Never allow an unrelated menu.
        auto const top=(sleeping||hidden||!normal)?client.getTopScreenName():std::string{};
        bool const inBed=sleeping&&client.isInBedScreen();
        auto const current=sleeping?client.getScreenName():std::string{};
        bool const sleepContext=sleeping&&(worldSurface(top)||bedScreen(top)||confirmedBedScreen(top,current,inBed)||
            (top.empty()&&!client.isShowingMenu()));
        if(sleeping&&!sleepContext){wasVisible=false;return;}
        if(!sleeping&&!normal&&!hbuiGameplay(top)&&!((worldSurface(top)||top.empty())&&!client.isShowingMenu())){
            wasVisible=false;return;
        }
        if(!screenEligible(view,top,sleeping,inBed,hidden,normal||(!client.isShowingMenu()&&worldSurface(top)),cinematic,current))return;
        // If the sleep scene has its own render context, prefer its final draw
        // over a HUD callback that may be covered by the later bed overlay.
        if(sleeping&&hudSurface(view)&&!cinematic&&ui&&
            (bedScreen(top)||confirmedBedScreen(top,current,inBed)))return;
#ifdef DAYCOUNTER_DIAGNOSTICS
        Measure measure{visibleWork};
#endif
        auto& level=p->getLevel();auto now=Clock::now();if(now<nextDraw)return;
        // Use the verified getter on first visible frame / stale tick sample, but
        // rate-limit that fallback independently; never write render state to tick state.
        std::optional<Day> day;
        if(wasVisible&&snap.level==&level&&now-snap.at<std::chrono::milliseconds(250)&&snap.at>=fallbackAt)day=snap.day;
        else{
            if(!wasVisible||fallbackLevel!=&level||now-fallbackAt>=std::chrono::milliseconds(250)){
                auto const rawTime=level.getTime();
                fallbackLevel=&level;fallbackDay=fromTime(rawTime);fallbackAt=now;
                if(!remoteTimeLogged&&client.isMultiPlayerClient()){
                    remoteTimeLogged=true;
                    self.getLogger().info("Day Counter joined-world clock: ticks={} day={}",rawTime,fallbackDay?fallbackDay->number:-1);
                }
#ifdef DAYCOUNTER_DIAGNOSTICS
                ++timeSamples;
#endif
            }
            day=fallbackDay;
        }
        wasVisible=true;if(!day)return;
        if(!desiredStyle||styleRevision!=snap.revision||styleDay!=day->number){
            desiredStyle=rasterStyle(cfg,day->number);styleRevision=snap.revision;styleDay=day->number;
        }
        auto const& style=*desiredStyle;
        bool changed=last!=day->number||lastStyle!=style;
        if(changed||bitmap.rgba.empty()){
            if(now<nextRaster)return;nextRaster=now+std::chrono::seconds(2);
            try{
                auto key=fillKey(day->number,style);
                int radius=style.outlineThickness*style.density;
                // A quality reduction should also release the high-density CPU buffers.
                if(cachedFill&&cachedFill->density>key.density){masks={};workspace={};bitmap={};}
                if(cachedFill!=key||masks.fill.empty()){
                    cachedFill.reset();maskOutline=0;
                    bool exact=fonts.select(style.font,fontFolder,style.density,style.family);
                    auto requestedFont=std::pair{style.font,style.family};
                    if(!exact&&warnedFont!=requestedFont){warnedFont=requestedFont;self.getLogger().warn("Day Counter optional font unavailable; using original. See assets/fonts/README.txt; refresh installed fonts or restart after installing it.");}
                    fonts.raster(day->label(),masks,key.pad);
                    cachedFill=key;
#ifdef DAYCOUNTER_DIAGNOSTICS
                    ++rasters;
#endif
                }
                if(maskOutline!=radius||masks.edge.empty()){
                    maskOutline=0;
                    dilateInto(masks.fill,masks.w,masks.h,radius,masks.edge,workspace);
                    maskOutline=radius;
                }
                composeInto(masks,style.offset,style.shadowOpacity,style.color,bitmap);
#ifdef DAYCOUNTER_DIAGNOSTICS
                ++compositions;peakVectorBytes=std::max(peakVectorBytes,bitmap.rgba.capacity()+masks.fill.capacity()+masks.edge.capacity()+workspace.row.capacity()+workspace.rows.capacity()*sizeof(RasterWorkspace::Span)+workspace.queue.capacity()*sizeof(int));
#endif
                last=day->number;lastStyle=style;uploadNeeded=true;nextRaster={};rasterWarned=false;
            }catch(std::exception const& ex){
                if(!rasterWarned){rasterWarned=true;self.getLogger().warn("Day Counter raster failed: {}",ex.what());}return;
            }
        }
        if(cleanupPending)return;
        if(ui){
            auto rect=ui->getFullClippingRectangle();
            if(rect._x1>rect._x0&&rect._y1>rect._y0){
                paint(ui,screen,client,rect._x0,rect._y0,rect._x1-rect._x0,rect._y1-rect._y0,now);
                return;
            }
        }
        auto gui=client.getGuiData();
        if(!gui->mScreenSizeDataValid)return;
        ScreenSizeData const& sizes=gui->mScreenSizeData;Vec2 const& size=sizes.clientUIScreenSize;
        if(size.x>0&&size.y>0)paint(nullptr,screen,client,0,0,size.x,size.y,now);
    }
public:
    static Mod& getInstance(){static Mod instance;return instance;}
    void contextFallback(MinecraftUIRenderContext& ctx){
        if(!active||!show||!frameDraw.available())return;
        IClientInstance& client=ctx.mClient;
        if(!client.isPrimaryClient()||!client.isWorldActive()||!client.hasLevel())return;
        auto* p=client.getLocalPlayer();
        if(!p||!p->mLevel)return;
        UIScene const& scene=ctx.mCurrentScene;
        renderContext(client,ctx.mScreenContext,&ctx,scene.getScreenName(),true);
    }
    enum class NativePass { Late, World, Bed };
    void lateNative(ScreenContext& context,NativePass pass,std::string_view name={}){
        if(!active||!show||!frameDraw.available()||lateNativeActive||context.isCapturingPanorama)return;
        auto client=ll::service::getClientInstance();
        if(!client||!client->isPrimaryClient()||!client->isWorldActive()||!client->hasLevel()||client->isExitingLevel())return;
        Bedrock::NotNullNonOwnerPtr<GuiData> const& passGui=context.guiData;
        if(&*passGui!=&*client->getGuiData())return;
        auto* p=client->getLocalPlayer();if(!p||!p->mLevel||!p->isAlive())return;
        bool sleeping=p->isSleeping(),hidden=client->getOptions().getHideHud();
        if(pass==NativePass::World){
            if(sleeping?!missedBedDraw:(!hidden&&!missedGameplayDraw))return;
            // Prefer the live HBUI composition pass to an earlier world pass.
            if(oreHookInstalled&&hbuiGameplay(client->getTopScreenName()))return;
        }else if(pass==NativePass::Bed){
            // HBUI gameplay is also the actual sleeping scene on 26.60.5.
            // Its after-render callback is valid for awake gameplay as well.
            if(!hbuiGameplay(name)&&(!sleeping||!(bedScreen(name)||confirmedBedScreen(name,client->getScreenName(),client->isInBedScreen()))))return;
        }
        struct Guard{Guard(){lateNativeActive=true;}~Guard(){lateNativeActive=false;}} guard;
        renderContext(*client,context,nullptr,pass==NativePass::Bed?name:"hud_screen",true);
        if(frameDraw.drawn&&!lateDrawLogged){lateDrawLogged=true;self.getLogger().info("Day Counter independent label submitted (pass={}).",int(pass));}
    }
    void missingFrame(){
        if(!active||!show)return;
        auto c=ll::service::getClientInstance();auto* p=c?c->getLocalPlayer():nullptr;
        if(!p||!p->mLevel||!c->isPrimaryClient()||!c->isWorldActive()||c->isShowingPauseScreen()||c->isShowingLoadingScreen()||c->isShowingDeathScreen())return;
        if(!p->isSleeping()&&!c->getOptions().getHideHud()&&!c->isInWorldAndNotShowingAnyMenuScreens())return;
        if(p->isSleeping())missedBedDraw=true;else missedGameplayDraw=true;
        auto now=Clock::now();if(now<nextMissingReport)return;nextMissingReport=now+std::chrono::seconds(5);
        self.getLogger().info("Day Counter no-draw frame: sleeping={} hideHud={} inBed={} top={} current={} lateHook={} (settings may intentionally hide it)",p->isSleeping(),c->getOptions().getHideHud(),c->isInBedScreen(),c->getTopScreenName(),c->getScreenName(),lateHookInstalled);
    }
    bool load(){try{initConfig();return true;}catch(...){self.getLogger().error("Could not initialize config");return false;}}
    bool enable(){
        if(active)return true;
        renderWarned=false;tickWarned=false;cleanupPending=false;
        auto& bus=ll::event::EventBus::getInstance();
        tickListener=bus.emplaceListener<ll::event::ClientLevelTickEvent>([this](auto& ev){try{tick(ev);}catch(std::exception const& ex){std::lock_guard lock(tickMutex);if(!tickWarned){tickWarned=true;self.getLogger().warn("Day Counter tick error: {}",ex.what());}}});
        exitListener=bus.emplaceListener<ll::event::ClientExitLevelEvent>([this](auto&){exited();});
        listener=bus.emplaceListener<ll::event::AfterUIRenderEvent>([this](auto& ev){try{render(ev);}catch(std::exception const& ex){std::lock_guard lock(renderMutex);nextDraw=Clock::now()+std::chrono::seconds(2);if(!renderWarned){renderWarned=true;self.getLogger().warn("Day Counter render error: {}",ex.what());}}});
        if(!frameHookInstalled)frameHookInstalled=DayCounterFrame::hook(true)==0;
        if(frameHookInstalled&&!contextHookInstalled)contextHookInstalled=DayCounterContextEnd::hook(true)==0;
        if(frameHookInstalled&&!lateHookInstalled){try{lateHookInstalled=DayCounterLateUI::hook(true)==0;}catch(...){lateHookInstalled=false;}}
        if(frameHookInstalled&&!worldHookInstalled)worldHookInstalled=DayCounterWorldUI::hook(true)==0;
        if(frameHookInstalled&&!oreHookInstalled)oreHookInstalled=DayCounterOreUI::hook(true)==0;
        self.getLogger().info("Day Counter render hooks: frame={} contextEnd={} lateNativeUI={} world={} oreBed={}",frameHookInstalled,contextHookInstalled,lateHookInstalled,worldHookInstalled,oreHookInstalled);
        if(!frameHookInstalled||!contextHookInstalled)self.getLogger().warn("Day Counter: optional frame/context hook unavailable; using available HUD callbacks only.");
        active=bool(listener)&&bool(tickListener)&&bool(exitListener);
        if(!active)disable();return active;
    }
    bool disable(){
        active=false;
        bool hooksOk=true;
        if(oreHookInstalled){if(DayCounterOreUI::unhook(true))oreHookInstalled=false;else hooksOk=false;}
        if(worldHookInstalled){if(DayCounterWorldUI::unhook(true))worldHookInstalled=false;else hooksOk=false;}
        if(lateHookInstalled){if(DayCounterLateUI::unhook(true))lateHookInstalled=false;else hooksOk=false;}
        if(contextHookInstalled){if(DayCounterContextEnd::unhook(true))contextHookInstalled=false;else hooksOk=false;}
        if(frameHookInstalled){if(DayCounterFrame::unhook(true))frameHookInstalled=false;else hooksOk=false;}
        auto& bus=ll::event::EventBus::getInstance();
        if(listener){bus.removeListener<ll::event::AfterUIRenderEvent>(listener);listener.reset();}
        if(tickListener){bus.removeListener<ll::event::ClientLevelTickEvent>(tickListener);tickListener.reset();}
        if(exitListener){bus.removeListener<ll::event::ClientExitLevelEvent>(exitListener);exitListener.reset();}
        {std::lock_guard serial(tickMutex);std::lock_guard life(renderMutex);
         {std::lock_guard lock(stateMutex);++published.epoch;published.level=nullptr;published.day.reset();published.at={};publication.fetch_add(1,std::memory_order_release);}
         cleanupPending=false;clearWorld();}
        return hooksOk;
    }
};
namespace {
void drawContextFallback(MinecraftUIRenderContext& ctx) noexcept {
    try{Mod::getInstance().contextFallback(ctx);}catch(...){/* never interrupt engine destruction */}
}
void drawLateNative(ScreenContext& ctx) noexcept {try{Mod::getInstance().lateNative(ctx,Mod::NativePass::Late);}catch(...){}}
void drawWorldFallback(ScreenContext& ctx) noexcept {try{Mod::getInstance().lateNative(ctx,Mod::NativePass::World);}catch(...){}}
void drawBedFallback(ScreenContext& ctx,std::string_view scene) noexcept {try{Mod::getInstance().lateNative(ctx,Mod::NativePass::Bed,scene);}catch(...){}}
void reportMissingFrame() noexcept {try{Mod::getInstance().missingFrame();}catch(...){}}
}
}
LL_REGISTER_MOD(daycounter::Mod, daycounter::Mod::getInstance());

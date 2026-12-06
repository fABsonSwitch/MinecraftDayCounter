#pragma once
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/deps/renderer/ShaderColor.h"
#include "mc/deps/core/math/Vec2.h"
#include <glm/gtc/matrix_transform.hpp>
#include <array>
#include <memory>

namespace daycounter {
// The engine can render the world with no ScreenView or legacy UIScene.
// Reuse the same label texture in a screen-space draw on those frames.
class NativeLabelQuad {
    std::weak_ptr<mce::BufferResourceService> buffers_;
    std::unique_ptr<mce::Mesh> mesh_;
    std::unique_ptr<mce::MaterialPtr> material_;
public:
    void reset() { mesh_.reset(); material_.reset(); buffers_.reset(); }

    bool draw(ScreenContext& screen,mce::ClientTexture const& texture,HashedString const& material,
              float width,float height,float x,float y,float w,float h,float opacity) {
        if(!(width>0&&height>0&&w>0&&h>0))return false;
        Tessellator& engine=screen.tessellator;
        std::weak_ptr<mce::BufferResourceService> const& buffers=engine.mBufferResourceService;
        if(buffers.expired())return false;
        if(!mesh_||!mesh_->isValid()||buffers.owner_before(buffers_)||buffers_.owner_before(buffers)){
            reset();
            Tessellator tess(buffers);
            tess.begin({},mce::PrimitiveMode::TriangleList,6,false);
            auto vertex=[&](float u,float v){
                tess.color(1.f,1.f,1.f,1.f);tess.tex2(Vec2{u,v});tess.vertex(u,v,0.f);
            };
            vertex(0,0);vertex(0,1);vertex(1,1);
            vertex(0,0);vertex(1,1);vertex(1,0);
            auto mesh=tess.end(Tessellator::UploadMode::Buffered,"MinecraftDayCounter",SupplementaryFieldAutoGenerationMode::None);
            if(!mesh.isValid())return false;
            material_=std::make_unique<mce::MaterialPtr>(mce::RenderMaterialGroup::common(),material);
            mesh_=std::make_unique<mce::Mesh>(std::move(mesh));
            buffers_=buffers;
        }
        mce::Camera& camera=screen.camera;
        MatrixStack& world=camera.worldMatrixStack;
        MatrixStack& view=camera.viewMatrixStack;
        MatrixStack& projection=camera.projectionMatrixStack;
        auto worldScope=world.pushIdentity(false);
        auto viewScope=view.pushIdentity(false);
        auto projectionScope=projection.pushIdentity(false);
        projection.getTop()._m=glm::ortho(0.f,width,height,0.f,-1.f,1.f);
        world.getTop()._m=glm::scale(glm::translate(glm::mat4(1.f),glm::vec3(x,y,0.f)),glm::vec3(w,h,1.f));
        ShaderColor& shader=screen.currentShaderColor;
        mce::Color& color=shader.color;
        struct Restore {
            ScreenContext& screen; ShaderColor& shader; mce::Color& color; mce::Color before; bool ui;
            ~Restore(){color=before;shader.dirty=true;screen.isDrawingUI=ui;}
        } restore{screen,shader,color,color,screen.isDrawingUI};
        color=mce::Color(1.f,1.f,1.f,opacity);shader.dirty=true;screen.isDrawingUI=true;
        std::array<mce::ClientTexture const*,1> textures{&texture};
        mesh_->renderMesh(screen,*material_,gsl::span<mce::ClientTexture const*>{textures},0,6,OffscreenCaptureDescription{},nullptr);
        return true;
    }
};
}

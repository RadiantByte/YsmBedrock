// Isolated in-game experiment for the 26.60.10 client SDK.
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "mc/client/gui/screens/InGamePlayScreen.h"
#include "mc/client/model/models/DataDrivenModel.h"
#include "mc/world/actor/animation/AttachableSlotIndex.h"
#include "mc/world/item/ItemStack.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/deps/minecraft_renderer/game/ItemContextFlags.h"
#include "mc/client/world/actor/animation/ClientAnimationComponent.h"
#include "mc/world/actor/RenderParams.h"
#include "mc/world/actor/animation/BoneOrientation.h"
#include "mc/deps/core/math/Matrix.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/deps/renderer/Camera.h"

#include <optional>
#include <set>
#include <tuple>
#include <chrono>

namespace {
using ll::memory::HookPriority;
thread_local bool inAttachableDraw = false;
// Sample both the parent skeleton and the child left by native setup. The
// ordinary held-item renderer can run even when the attachable has no child.
void sampleGrip(char const* stage, ItemStack const& item, AttachableSlotIndex slot, RenderParams& params) {
    if (slot != AttachableSlotIndex::CarriedItem || item.getTypeName() != "minecraft:mace") return;
    auto* parent = params.mRootAnimationComponent ? params.mRootAnimationComponent : params.mAnimationComponent;
    if (!parent) return;
    auto& children = *parent->mChildAnimationComponents;
    auto i = static_cast<size_t>(slot);
    auto child = i < children.size() ? children[i].mChildAnimationComponent : nullptr;
    auto& log = ll::mod::NativeMod::current()->getLogger();
    for (auto const& [hierarchy, bones] : *parent->mBoneOrientations) {
        auto third = std::ranges::find_if(bones, [](auto const& b){return b.mName->getString() == "__ysm_rightitem3";});
        if (third == bones.end()) continue;
        auto primary = std::ranges::find_if(bones, [](auto const& b){return b.mName->getString() == "rightitem";});
        auto const& matrix = *third->mMatrix->_m;
        bool bound = primary != bones.end() && *primary->mMatrix->_m == matrix;
        thread_local std::set<std::tuple<std::string,bool,bool,bool>> samples;
        bool visible = glm::length(glm::vec3(matrix[0])) > 0.0001f;
        if (!samples.emplace(stage,bound,visible,static_cast<bool>(child)).second) continue;
        log.info("{} grip=__ysm_rightitem3 index={} position=({:.3f},{:.3f},{:.3f}) scaleX={:.3f} primaryMatches={} child={}",
            stage, third - bones.begin(), matrix[3].x, matrix[3].y, matrix[3].z, glm::length(glm::vec3(matrix[0])), bound, !!child);
        if (auto* context = static_cast<BaseActorRenderContext*>(params.mBaseActorRenderContext)) {
            auto& screen = static_cast<ScreenContext&>(context->mScreenContext);
            auto const& world = *static_cast<mce::Camera&>(screen.camera).worldMatrixStack->top()._m;
            log.info("{} parentSpace=({:.3f},{:.3f},{:.3f}) axes=({:.4f},{:.4f},{:.4f})", stage,
                world[3].x, world[3].y, world[3].z, glm::length(glm::vec3(world[0])),
                glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
        }
        if (child) for (auto const& [_, attached] : *child->mBoneOrientations)
            for (auto const& bone : attached) if (bone.mParentBoneIndex >= 0)
                log.info("{} childBone={} parentIndex={} scaleX={:.3f}", stage, bone.mName->getString(),
                    int(bone.mParentBoneIndex), glm::length(glm::vec3((*bone.mMatrix->_m)[0])));
    }
}
LL_TYPE_INSTANCE_HOOK(SetupObservation, HookPriority::Normal, DataDrivenModel,
    &DataDrivenModel::setupAttachableNoChecks, void, ItemStack const& item,
    AttachableSlotIndex const& slot, RenderParams& params, Actor& actor, bool firstPerson, bool parentSetup) {
    thread_local std::set<std::tuple<std::string, int, bool, bool>> seen;
    if (seen.size() < 48) {
        auto name = item.getTypeName();
        if (seen.emplace(name, static_cast<int>(slot), firstPerson, parentSetup).second)
            ll::mod::NativeMod::current()->getLogger().info("setup item={} slot={} firstPerson={} parentSetup={}",
                name, static_cast<int>(slot), firstPerson, parentSetup);
    }
    origin(item, slot, params, actor, firstPerson, parentSetup);
    if (!firstPerson) sampleGrip("setup-return", item, slot, params);
}

LL_TYPE_INSTANCE_HOOK(DrawObservation, HookPriority::High, DataDrivenModel,
    &DataDrivenModel::renderAttachableNoChecks, void, ItemStack const& item,
    AttachableSlotIndex const& slot, RenderParams& params, Actor& actor) {
    thread_local std::set<std::pair<std::string, int>> seen;
    if (seen.size() < 48) {
        auto name = item.getTypeName();
        if (seen.emplace(name, static_cast<int>(slot)).second)
            ll::mod::NativeMod::current()->getLogger().info("draw item={} slot={}", name, static_cast<int>(slot));
    }
    origin(item, slot, params, actor);
}

LL_TYPE_INSTANCE_HOOK(InnerDrawObservation, HookPriority::Lowest, DataDrivenModel,
    &DataDrivenModel::renderAttachableNoChecks, void, ItemStack const& item,
    AttachableSlotIndex const& slot, RenderParams& params, Actor& actor) {
    sampleGrip("draw-entry", item, slot, params);
    auto previous = inAttachableDraw;
    inAttachableDraw = true;
    origin(item, slot, params, actor);
    inAttachableDraw = previous;
}
LL_TYPE_INSTANCE_HOOK(OrdinaryItemObservation, HookPriority::Normal, ItemInHandRenderer,
    &ItemInHandRenderer::renderItem, void, BaseActorRenderContext& context, Actor& actor,
    ItemStack const& item, bool fromJson, ItemContextFlags flags, bool useMatrix, bool mainHand) {
    if (item.getTypeName() == "minecraft:mace") {
        thread_local std::set<std::tuple<int,bool,bool,bool,bool>> seen;
        thread_local auto lastWorld = std::chrono::steady_clock::time_point{};
        thread_local unsigned count = 0;
        auto now = std::chrono::steady_clock::now();
        bool sampleWorld = static_cast<int>(flags) == 34 && count < 32 && now - lastWorld > std::chrono::seconds(1);
        if (seen.emplace(static_cast<int>(flags),fromJson,useMatrix,mainHand,inAttachableDraw).second || sampleWorld) {
            if (sampleWorld) {lastWorld = now; ++count;}
            auto& screen = static_cast<ScreenContext&>(context.mScreenContext);
            auto& camera = static_cast<mce::Camera&>(screen.camera);
            auto const& world = *camera.worldMatrixStack->top()._m;
            ll::mod::NativeMod::current()->getLogger().info(
                "ordinary mace flags={} fromJson={} useMatrix={} mainHand={} insideAttachable={} worldPosition=({:.3f},{:.3f},{:.3f}) axes=({:.3f},{:.3f},{:.3f})",
                static_cast<int>(flags), fromJson, useMatrix, mainHand, inAttachableDraw,
                world[3].x, world[3].y, world[3].z, glm::length(glm::vec3(world[0])),
                glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
        }
    }
    origin(context, actor, item, fromJson, flags, useMatrix, mainHand);
}

LL_TYPE_INSTANCE_HOOK(ScreenObservation, HookPriority::Normal, InGamePlayScreen,
    &InGamePlayScreen::$_shouldRenderFirstPersonObjects, bool, LevelRenderer& renderer) {
    bool result = origin(renderer);
    thread_local std::optional<bool> previous;
    thread_local unsigned samples = 0;
    if (previous != result && samples < 24) {
        ll::mod::NativeMod::current()->getLogger().info("screen shouldRenderFirstPersonObjects={}", result);
        previous = result;
        ++samples;
    }
    return result;
}

struct Probe {
    bool load() { return true; }
    bool enable() {
        auto& logger = ll::mod::NativeMod::current()->getLogger();
        logger.setFlushLevel(ll::io::LogLevel::Info);
        auto setup = SetupObservation::hook();
        auto screen = ScreenObservation::hook();
        auto draw = DrawObservation::hook();
        logger.info("registration results setup={} screen={} draw={}", setup, screen, draw);
        auto inner = InnerDrawObservation::hook();
        auto ordinary = OrdinaryItemObservation::hook();
        if (!setup && !screen && !draw && !inner && !ordinary) return true;
        if (!ordinary) OrdinaryItemObservation::unhook();
        if (!inner) InnerDrawObservation::unhook();
        if (draw == 0) DrawObservation::unhook();
        if (screen == 0) ScreenObservation::unhook();
        if (setup == 0) SetupObservation::unhook();
        return false;
    }
    bool disable() {
        OrdinaryItemObservation::unhook();
        InnerDrawObservation::unhook();
        DrawObservation::unhook();
        ScreenObservation::unhook();
        SetupObservation::unhook();
        return true;
    }
} probe;
}
LL_REGISTER_MOD(Probe, probe);

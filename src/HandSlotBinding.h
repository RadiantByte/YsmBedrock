#pragma once
#include <cctype>
#include <string>
#include <string_view>
#include <cmath>
#include <optional>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace ysm {
// A YSM charge drives the grip. Suppress only the vanilla spear's own
// lowering roll, preserving any other animated axes.
inline bool usesAnimatedLanceRoll(bool vanillaCharge, glm::vec3 rotation) {
    return vanillaCharge && !rotation.x && !rotation.y && rotation.z != 0;
}
inline glm::mat4 slotRootAtGrip(glm::mat4 const& grip, glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) {
    auto pose = glm::translate(grip, {position.x, -position.y, position.z});
    if (rotation.z) pose = glm::rotate(pose, glm::radians(rotation.z), {0,0,1});
    if (rotation.y) pose = glm::rotate(pose, glm::radians(rotation.y), {0,1,0});
    if (rotation.x) pose = glm::rotate(pose, glm::radians(rotation.x), {1,0,0});
    return glm::scale(pose, scale);
}
// Convert a desired final item transform to the parent expected by the
// native attachment pass, which still applies its animated root once.
inline std::optional<glm::mat4> slotParentForPose(glm::mat4 const& item, glm::vec3 position,
    glm::vec3 rotation, glm::vec3 scale) {
    if (scale.x == 0 || scale.y == 0 || scale.z == 0) return {};
    return item * glm::affineInverse(slotRootAtGrip(glm::mat4(1), position, rotation, scale));
}

// YSM 2.6.5's third-person hand layer, in locator pixels, followed by
// Minecraft's ItemTransform (XYZ rotation order, mirrored for left hand).
inline glm::mat4 javaItemDisplay(glm::mat4 const& grip, bool left, glm::vec3 translation,
    glm::vec3 rotation, float scale = 1.f) {
    auto hand = glm::rotate(grip, glm::radians(180.f), {0,0,1});
    hand = glm::translate(hand, {0,-1,-1.6f});
    hand = glm::rotate(hand, glm::radians(-90.f), {1,0,0});
    float sign = left ? -1.f : 1.f;
    auto item = glm::translate(hand, {sign * translation.x, translation.y, translation.z});
    item = glm::rotate(item, glm::radians(rotation.x), {1,0,0});
    item = glm::rotate(item, glm::radians(sign * rotation.y), {0,1,0});
    item = glm::rotate(item, glm::radians(sign * rotation.z), {0,0,1});
    return glm::scale(item, glm::vec3(scale));
}

// A Bedrock texture mesh starts in the XZ plane. U runs along +X, V
// down the image along +Z, with a one-pixel voxel depth along +Y.
// Map a Java sprite centred at its origin to these same texel centres.
inline glm::mat4 nativeSpriteBasis(glm::vec3 position, glm::vec3 rotation, glm::vec3 scale,
    glm::vec3 pivot, glm::vec2 dimensions) {
    auto mesh = slotRootAtGrip(glm::mat4(1), {position.x,-position.y,position.z}, rotation, scale);
    auto centre = glm::vec3(dimensions.x * .5f, .5f, dimensions.y * .5f);
    mesh = glm::translate(mesh, centre - pivot);
    mesh = glm::rotate(mesh, glm::radians(-90.f), {1,0,0});
    return glm::scale(mesh, {dimensions.x / 16.f, dimensions.y / 16.f, 1.f});
}

enum class OrdinaryHandModel { None, Tool, Mace, Block };

inline OrdinaryHandModel ordinaryHandModel(std::string_view id, bool block) {
    if (!id.starts_with("minecraft:")) return OrdinaryHandModel::None;
    if (block) return OrdinaryHandModel::Block;
    id.remove_prefix(10);
    if (id == "mace") return OrdinaryHandModel::Mace;
    auto separator = id.find('_');
    if (separator == id.npos) return OrdinaryHandModel::None;
    auto material = id.substr(0, separator);
    if (material != "wooden" && material != "stone" && material != "iron" && material != "golden"
        && material != "diamond" && material != "netherite" && material != "copper") return OrdinaryHandModel::None;
    auto tool = id.substr(separator + 1);
    return tool == "sword" || tool == "axe" || tool == "pickaxe" || tool == "shovel" || tool == "hoe"
        ? OrdinaryHandModel::Tool : OrdinaryHandModel::None;
}

inline glm::mat4 ordinaryItemAtGrip(glm::mat4 const& grip, OrdinaryHandModel kind, bool left) {
    // A stock full cube has centred, block-sized native vertices.
    if (kind == OrdinaryHandModel::Block)
        return javaItemDisplay(grip, left, {0,2.5f,0}, {75,45,0}, 16.f * .375f);
    bool mace = kind == OrdinaryHandModel::Mace;
    auto display = javaItemDisplay(grip, left, {0,4,mace ? 1.f : .5f},
        {0,left ? 90.f : -90.f,left ? -55.f : 55.f}, mace ? 1.f : .85f);
    static auto const sprite = glm::affineInverse(nativeSpriteBasis({0,0,0}, {0,0,0}, {1,1,1}, {0,0,0}, {16,16}));
    return display * sprite;
}

inline glm::mat4 rangedSpriteAtGrip(glm::mat4 const& grip, bool bow, bool left) {
    if (bow) return javaItemDisplay(grip, left, {-1,-2,2.5f},
        left ? glm::vec3(-80,-280,40) : glm::vec3(-80,260,-40), .9f);
    return javaItemDisplay(grip, left, {2,.1f,-3}, {-90,0,left ? 30.f : -60.f}, .9f);
}

inline glm::mat4 builtinItemMesh(glm::mat4 const& display) {
    // ItemRenderer centres the model; the builtin renderer then flips Y/Z.
    return glm::scale(glm::translate(display, {-8,-8,-8}), {1,-1,-1});
}
inline glm::mat4 shieldAtGrip(glm::mat4 const& grip, bool left, bool blocking) {
    auto offset = blocking ? (left ? glm::vec3(11.51f,7,2.5f) : glm::vec3(-3.49f,11,-2))
                           : glm::vec3(10,6,left ? 12 : -4);
    auto display = javaItemDisplay(grip, left, offset, blocking ? glm::vec3(45,155,0) : glm::vec3(0,90,0));
    // Align the centre of the native handle (0,-12.5,0) with Java's (0,0,2).
    return glm::translate(builtinItemMesh(display), {0,12.5f,2});
}

inline glm::mat4 tridentAtGrip(glm::mat4 const& grip, bool left, bool throwing) {
    glm::vec3 offset = throwing ? glm::vec3(8,-17,left ? -7 : 9)
                                : (left ? glm::vec3(3,17,12) : glm::vec3(11,17,-2));
    auto item = javaItemDisplay(grip, left, offset, throwing ? glm::vec3(0,90,180) : glm::vec3(0,60,0));
    return builtinItemMesh(item);
}

inline std::optional<glm::mat4> spyglassSlotParent(glm::mat4 const& grip, glm::vec3 position,
    glm::vec3 rotation, glm::vec3 scale) {
    // Centre the native front glass (X=-11.1) and eyepiece (X=0) on the
    // Java in-hand axis. In locator pixels they lie at Z=-5.1 and +6.0
    // after YSM's hand transform and the Java item's display translation.
    auto item = slotRootAtGrip(grip, {-1,0,6}, {180,-90,0}, {1,1,1});
    // The engine supplies bone-local channels here (held Y=-2, raised Y=3).
    // Cancel them once before the native draw applies its animated root.
    return slotParentForPose(item, position, rotation, scale);
}
// Only the native equipment-slot query designates a hand here. Other
// expressions may intentionally bind equipment to the head or torso.
inline bool usesEquipmentSlotBone(std::string_view source) {
    if (source == "q.item_slot_to_bone_name(c.item_slot)") return true;
    std::string expression;
    for (unsigned char c : source)
        if (!std::isspace(c)) expression += static_cast<char>(std::tolower(c));
    if (expression.ends_with(';')) expression.pop_back();
    std::string_view query = expression;
    if (query.starts_with("query.")) query.remove_prefix(6);
    else if (query.starts_with("q.")) query.remove_prefix(2);
    else return false;
    return query == "item_slot_to_bone_name(c.item_slot)"
        || query == "item_slot_to_bone_name(context.item_slot)";
}

inline std::optional<glm::mat4> retargetSlotBone(glm::mat4 const& child, glm::mat4 const* oldParent,
    glm::mat4 const& target, bool localIdentity, bool sameParent) {
    if (localIdentity) return target;
    if (sameParent) return {};
    if (!oldParent) return target * child;
    if (std::abs(glm::determinant(*oldParent)) < 1e-10f) return {};
    return target * glm::inverse(*oldParent) * child;
}
}

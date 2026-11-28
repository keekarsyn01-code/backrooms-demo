#pragma once

#include <glm/glm.hpp>

#include "Camera.h"
#include "Layout.h"

#include <cstdint>
#include <random>
#include <string>
#include <vector>

struct HorrorSettings
{
    bool enabled = true;

    // 设计意图：让荧光灯像老旧镇流器一样轻微呼吸，制造不安但不做突发惊吓。
    bool flicker = true;

    // 设计意图：远处照明逐个失去，让玩家对前方空间产生不确定感。
    bool distantLightsOut = true;

    // 设计意图：房间深处的空气更浑浊，用空间收缩代替跳脸。
    bool roomFog = true;

    // 设计意图：房间内久未清理的地毯出现潮湿污斑，暗示此处长期少有人至。
    bool carpetStains = true;

    // 设计意图：极轻的步伐晃动让移动更接近身体感知，避免机械滑行。
    bool headBob = true;

    // 设计意图：标题栏偶尔把一个字符换成近似字形，制造短暂的辨认迟疑。
    bool titleGlitch = true;
};

struct HorrorViewOffset
{
    float height = 0.0f;
    float lateral = 0.0f;
};

class HorrorSystem
{
public:
    void Initialize(const Layout& layout, std::uint32_t seed);
    void Update(const Layout& layout, const Camera& camera, float deltaTime, bool moving);
    float LightBrightness(int lightIndex) const;
    float FogDensity() const { return fogDensity_; }
    HorrorViewOffset ViewOffset() const { return viewOffset_; }
    bool TitleGlitchActive() const;
    std::string ModifyTitle(const std::string& title) const;
    const HorrorSettings& Settings() const { return settings_; }

private:
    enum class LightState
    {
        Normal,
        FadingOut,
        Off,
        FadingIn
    };

    struct LightRuntime
    {
        bool flicker = false;
        float flickerPhase = 0.0f;
        float baseIntensity = 1.0f;
        float brightness = 1.0f;
        float eventBrightness = 1.0f;
        LightState state = LightState::Normal;
        float stateTimer = 0.0f;
        float offDuration = 0.0f;
        float fadeStart = 1.0f;
    };

    HorrorSettings settings_;
    std::mt19937 random_;
    std::vector<LightRuntime> lights_;
    std::vector<glm::vec3> lightPositions_;
    float elapsed_ = 0.0f;
    float fogDensity_ = 0.045f;
    float nextLightOut_ = 0.0f;
    float bobTime_ = 0.0f;
    float bobAmplitude_ = 0.0f;
    float nextIdleSway_ = 0.0f;
    float idleSwayRemaining_ = 0.0f;
    float idleSwayDuration_ = 1.4f;
    float idleSwayDirection_ = 1.0f;
    float nextTitleGlitch_ = 0.0f;
    float titleGlitchRemaining_ = 0.0f;
    int titleGlitchIndex_ = 0;
    HorrorViewOffset viewOffset_;

    void UpdateLights(const Camera& camera, float deltaTime);
    void UpdateFog(const Layout& layout, const Camera& camera, float deltaTime);
    void UpdateHeadBob(const Camera& camera, float deltaTime, bool moving);
    void UpdateTitleGlitch(float deltaTime);
    bool TriggerLightOut(const Camera& camera);

public:
    void ForceLightOutForCapture(int lightIndex);
};

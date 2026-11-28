#include "Horror.h"

#include "TextureGen.h"

#include <algorithm>
#include <cmath>

namespace
{
float RandomFloat(std::mt19937& random, float minimum, float maximum)
{
    return std::uniform_real_distribution<float>(minimum, maximum)(random);
}
}

void HorrorSystem::Initialize(const Layout& layout, std::uint32_t seed)
{
    random_.seed(seed ^ 0xA5A5F00Du);
    lights_.assign(layout.lights.size(), LightRuntime{});
    lightPositions_.clear();
    for (std::size_t index = 0; index < layout.lights.size(); ++index)
    {
        lights_[index].flicker = layout.lights[index].flicker;
        lights_[index].baseIntensity = layout.lights[index].baseIntensity;
        lights_[index].flickerPhase = RandomFloat(random_, 0.0f, 100.0f);
        lightPositions_.push_back(layout.lights[index].position);
    }
    elapsed_ = 0.0f;
    fogDensity_ = 0.045f;
    nextLightOut_ = RandomFloat(random_, 15.0f, 30.0f);
    nextIdleSway_ = RandomFloat(random_, 6.0f, 12.0f);
    nextTitleGlitch_ = RandomFloat(random_, 30.0f, 60.0f);
    bobTime_ = 0.0f;
    bobAmplitude_ = 0.0f;
    viewOffset_ = {};
}

float HorrorSystem::LightBrightness(int lightIndex) const
{
    if (lightIndex < 0 || lightIndex >= static_cast<int>(lights_.size()))
    {
        return 1.0f;
    }
    return lights_[lightIndex].brightness;
}

bool HorrorSystem::TriggerLightOut(const Camera& camera)
{
    glm::vec2 forward(camera.Front.x, camera.Front.z);
    if (glm::length(forward) < 0.001f)
    {
        forward = glm::vec2(0.0f, -1.0f);
    }
    forward = glm::normalize(forward);

    std::vector<int> candidates;
    for (std::size_t index = 0; index < lights_.size(); ++index)
    {
        if (lights_[index].state != LightState::Normal)
        {
            continue;
        }
        const glm::vec2 offset(lightPositions_[index].x - camera.Position.x,
                               lightPositions_[index].z - camera.Position.z);
        const float distance = glm::length(offset);
        if (distance < 15.0f || distance > 30.0f || distance < 0.001f)
        {
            continue;
        }
        const float alignment = glm::dot(offset / distance, forward);
        if (alignment > 0.2f && alignment < 0.94f)
        {
            candidates.push_back(static_cast<int>(index));
        }
    }
    if (candidates.empty())
    {
        return false;
    }
    const int selected = candidates[static_cast<std::size_t>(random_() % candidates.size())];
    LightRuntime& light = lights_[selected];
    light.state = LightState::FadingOut;
    light.stateTimer = 0.0f;
    light.fadeStart = light.eventBrightness;
    return true;
}

void HorrorSystem::UpdateLights(const Camera& camera, float deltaTime)
{
    for (LightRuntime& light : lights_)
    {
        if (light.state == LightState::FadingOut)
        {
            light.stateTimer += deltaTime;
            const float progress = std::clamp(light.stateTimer / 0.8f, 0.0f, 1.0f);
            light.eventBrightness = light.fadeStart * (1.0f - progress);
            if (progress >= 1.0f)
            {
                light.eventBrightness = 0.0f;
                light.state = LightState::Off;
                light.stateTimer = 0.0f;
                light.offDuration = RandomFloat(random_, 3.0f, 5.0f);
            }
        }
        else if (light.state == LightState::Off)
        {
            light.stateTimer += deltaTime;
            light.eventBrightness = 0.0f;
            if (light.stateTimer >= light.offDuration)
            {
                light.state = LightState::FadingIn;
                light.stateTimer = 0.0f;
            }
        }
        else if (light.state == LightState::FadingIn)
        {
            light.stateTimer += deltaTime;
            const float progress = std::clamp(light.stateTimer / 1.5f, 0.0f, 1.0f);
            light.eventBrightness = progress;
            if (progress >= 1.0f)
            {
                light.eventBrightness = 1.0f;
                light.state = LightState::Normal;
                light.stateTimer = 0.0f;
            }
        }
    }

    for (LightRuntime& light : lights_)
    {
        float flickerBrightness = 1.0f;
        if (settings_.flicker && light.flicker)
        {
            const float noiseTime = elapsed_ * 4.2f + light.flickerPhase;
            const float smoothNoise = TextureGen::ValueNoise(noiseTime, light.flickerPhase, 71);
            flickerBrightness = 0.25f + 0.75f * std::clamp(smoothNoise, 0.0f, 1.0f);
        }
        light.brightness = light.eventBrightness * flickerBrightness * light.baseIntensity;
    }

    if (!settings_.distantLightsOut)
    {
        return;
    }
    nextLightOut_ -= deltaTime;
    if (nextLightOut_ <= 0.0f)
    {
        nextLightOut_ = TriggerLightOut(camera)
            ? RandomFloat(random_, 15.0f, 30.0f)
            : 1.0f;
    }
}

void HorrorSystem::ForceLightOutForCapture(int lightIndex)
{
    if (lightIndex >= 0 && lightIndex < static_cast<int>(lights_.size()))
    {
        LightRuntime& light = lights_[lightIndex];
        light.state = LightState::FadingOut;
        light.stateTimer = 0.0f;
        light.fadeStart = light.eventBrightness;
    }
}

void HorrorSystem::UpdateFog(const Layout& layout, const Camera& camera, float deltaTime)
{
    bool insideRoom = false;
    for (const Room& room : layout.rooms)
    {
        if (camera.Position.x >= room.minX && camera.Position.x <= room.maxX + 1
            && camera.Position.z >= room.minZ && camera.Position.z <= room.maxZ + 1)
        {
            insideRoom = true;
            break;
        }
    }
    const float target = settings_.roomFog && insideRoom ? 0.07f : 0.045f;
    const float maximumChange = (0.07f - 0.045f) * 0.25f * deltaTime;
    fogDensity_ += std::clamp(target - fogDensity_, -maximumChange, maximumChange);
}

void HorrorSystem::UpdateHeadBob(const Camera& camera, float deltaTime, bool moving)
{
    (void)camera;
    if (!settings_.headBob)
    {
        bobAmplitude_ = 0.0f;
        idleSwayRemaining_ = 0.0f;
        viewOffset_ = {};
        return;
    }
    if (moving)
    {
        bobTime_ += deltaTime * 9.0f;
        bobAmplitude_ += (1.0f - bobAmplitude_) * std::min(1.0f, deltaTime * 5.0f);
        idleSwayRemaining_ = 0.0f;
        viewOffset_.height = std::sin(bobTime_) * 0.03f * bobAmplitude_;
        viewOffset_.lateral = 0.0f;
    }
    else
    {
        bobAmplitude_ += (0.0f - bobAmplitude_) * std::min(1.0f, deltaTime * 3.5f);
        viewOffset_.height = std::sin(bobTime_) * 0.03f * bobAmplitude_;

        nextIdleSway_ -= deltaTime;
        if (nextIdleSway_ <= 0.0f && idleSwayRemaining_ <= 0.0f)
        {
            idleSwayRemaining_ = idleSwayDuration_;
            idleSwayDirection_ = random_() % 2 == 0 ? 1.0f : -1.0f;
            nextIdleSway_ = RandomFloat(random_, 6.0f, 12.0f);
        }
        if (idleSwayRemaining_ > 0.0f)
        {
            idleSwayRemaining_ = std::max(0.0f, idleSwayRemaining_ - deltaTime);
            const float progress = 1.0f - idleSwayRemaining_ / idleSwayDuration_;
            viewOffset_.lateral = std::sin(progress * 3.14159265f) * 0.005f * idleSwayDirection_;
        }
        else
        {
            viewOffset_.lateral = 0.0f;
        }
    }
}

void HorrorSystem::UpdateTitleGlitch(float deltaTime)
{
    if (!settings_.titleGlitch)
    {
        titleGlitchRemaining_ = 0.0f;
        return;
    }
    nextTitleGlitch_ -= deltaTime;
    if (nextTitleGlitch_ <= 0.0f)
    {
        titleGlitchRemaining_ = 0.3f;
        titleGlitchIndex_ = 1 + static_cast<int>(random_() % 7u);
        nextTitleGlitch_ = RandomFloat(random_, 30.0f, 60.0f);
    }
    titleGlitchRemaining_ = std::max(0.0f, titleGlitchRemaining_ - deltaTime);
}

void HorrorSystem::Update(const Layout& layout, const Camera& camera, float deltaTime, bool moving)
{
    elapsed_ += deltaTime;
    if (!settings_.enabled)
    {
        fogDensity_ = 0.045f;
        viewOffset_ = {};
        return;
    }
    UpdateLights(camera, deltaTime);
    UpdateFog(layout, camera, deltaTime);
    UpdateHeadBob(camera, deltaTime, moving);
    UpdateTitleGlitch(deltaTime);
}

bool HorrorSystem::TitleGlitchActive() const
{
    return titleGlitchRemaining_ > 0.0f;
}

std::string HorrorSystem::ModifyTitle(const std::string& title) const
{
    if (!settings_.enabled || !settings_.titleGlitch || titleGlitchRemaining_ <= 0.0f
        || titleGlitchIndex_ < 0 || titleGlitchIndex_ >= static_cast<int>(title.size()))
    {
        return title;
    }
    std::string modified = title;
    const char original = modified[static_cast<std::size_t>(titleGlitchIndex_)];
    switch (original)
    {
    case 'B': modified[static_cast<std::size_t>(titleGlitchIndex_)] = '8'; break;
    case 'o': modified[static_cast<std::size_t>(titleGlitchIndex_)] = '0'; break;
    case 'a': modified[static_cast<std::size_t>(titleGlitchIndex_)] = '4'; break;
    case 's': modified[static_cast<std::size_t>(titleGlitchIndex_)] = '5'; break;
    case 'c': modified[static_cast<std::size_t>(titleGlitchIndex_)] = 'e'; break;
    case 'm': modified[static_cast<std::size_t>(titleGlitchIndex_)] = 'n'; break;
    case 'k': modified[static_cast<std::size_t>(titleGlitchIndex_)] = 'h'; break;
    case 'r': modified[static_cast<std::size_t>(titleGlitchIndex_)] = 'n'; break;
    default: break;
    }
    return modified;
}

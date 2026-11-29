#include "AmbientAudio.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace
{
constexpr int kSampleRate = 48000;
constexpr float kLoopSeconds = 12.0f;
constexpr float kTwoPi = 6.28318530718f;

void AppendU16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
}

void AppendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
}

class NoiseState
{
public:
    explicit NoiseState(std::uint32_t seed) : state_(seed)
    {
    }

    float Next()
    {
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<float>((state_ >> 8u) & 0xFFFFFFu) / 8388608.0f - 1.0f;
    }

private:
    std::uint32_t state_;
};

std::vector<std::uint8_t> BuildAmbientWave(std::uint32_t seed, float& rms, float& peak)
{
    const int sampleCount = static_cast<int>(kSampleRate * kLoopSeconds);
    const int fadeSamples = static_cast<int>(kSampleRate * 0.75f);
    std::vector<float> left(static_cast<std::size_t>(sampleCount));
    std::vector<float> right(static_cast<std::size_t>(sampleCount));
    std::vector<float> leftNoise(static_cast<std::size_t>(sampleCount));
    std::vector<float> rightNoise(static_cast<std::size_t>(sampleCount));

    NoiseState leftRandom(seed ^ 0x51ED270Bu);
    NoiseState rightRandom(seed ^ 0x9E3779B9u);
    for (int index = 0; index < sampleCount; ++index)
    {
        leftNoise[static_cast<std::size_t>(index)] = leftRandom.Next();
        rightNoise[static_cast<std::size_t>(index)] = rightRandom.Next();
    }

    float lowLeft = 0.0f;
    float lowRight = 0.0f;
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int index = 0; index < sampleCount; ++index)
        {
            const std::size_t sample = static_cast<std::size_t>(index);
            lowLeft += (leftNoise[sample] - lowLeft) * 0.012f;
            lowRight += (rightNoise[sample] - lowRight) * 0.012f;
            if (pass == 1)
            {
                const float time = static_cast<float>(index) / kSampleRate;
                const float hum = 0.070f * std::sin(kTwoPi * 60.0f * time)
                    + 0.028f * std::sin(kTwoPi * 120.0f * time + 0.35f)
                    + 0.012f * std::sin(kTwoPi * 180.0f * time + 1.10f)
                    + 0.006f * std::sin(kTwoPi * 240.0f * time + 1.70f)
                    + 0.010f * std::sin(kTwoPi * 50.0f * time + 2.20f)
                    + 0.004f * std::sin(kTwoPi * 100.0f * time + 0.80f);
                const float ballast = 0.92f + 0.08f * std::sin(kTwoPi * time / kLoopSeconds);
                const float stereoHumRight = 0.070f * std::sin(kTwoPi * 60.0f * time + 0.35f)
                    + 0.028f * std::sin(kTwoPi * 120.0f * time + 0.70f)
                    + 0.012f * std::sin(kTwoPi * 180.0f * time + 1.45f)
                    + 0.006f * std::sin(kTwoPi * 240.0f * time + 2.05f)
                    + 0.010f * std::sin(kTwoPi * 50.0f * time + 2.55f)
                    + 0.004f * std::sin(kTwoPi * 100.0f * time + 1.15f);
                left[sample] = hum * ballast
                    + lowLeft * 0.30f
                    + leftNoise[sample] * 0.008f;
                right[sample] = stereoHumRight * ballast
                    + lowRight * 0.30f
                    + rightNoise[sample] * 0.008f;
            }
        }
    }

    for (int index = 0; index < fadeSamples; ++index)
    {
        const float blend = static_cast<float>(index) / static_cast<float>(fadeSamples);
        const std::size_t tail = static_cast<std::size_t>(sampleCount - fadeSamples + index);
        const std::size_t head = static_cast<std::size_t>(index);
        left[tail] = left[tail] * (1.0f - blend) + left[head] * blend;
        right[tail] = right[tail] * (1.0f - blend) + right[head] * blend;
    }

    double sumSquares = 0.0;
    float peakValue = 0.0f;
    for (int index = 0; index < sampleCount; ++index)
    {
        const std::size_t sample = static_cast<std::size_t>(index);
        left[sample] = std::clamp(left[sample], -0.25f, 0.25f);
        right[sample] = std::clamp(right[sample], -0.25f, 0.25f);
        sumSquares += static_cast<double>(left[sample]) * left[sample];
        sumSquares += static_cast<double>(right[sample]) * right[sample];
        peakValue = std::max(peakValue, std::max(std::abs(left[sample]), std::abs(right[sample])));
    }
    rms = static_cast<float>(std::sqrt(sumSquares / (static_cast<double>(sampleCount) * 2.0)));
    peak = peakValue;

    const std::uint32_t dataBytes = static_cast<std::uint32_t>(sampleCount * 2 * sizeof(std::int16_t));
    std::vector<std::uint8_t> wave;
    wave.reserve(44 + dataBytes);
    wave.insert(wave.end(), {'R', 'I', 'F', 'F'});
    AppendU32(wave, 36u + dataBytes);
    wave.insert(wave.end(), {'W', 'A', 'V', 'E'});
    wave.insert(wave.end(), {'f', 'm', 't', ' '});
    AppendU32(wave, 16);
    AppendU16(wave, 1);
    AppendU16(wave, 2);
    AppendU32(wave, kSampleRate);
    AppendU32(wave, kSampleRate * 2 * 2);
    AppendU16(wave, 2 * 2);
    AppendU16(wave, 16);
    wave.insert(wave.end(), {'d', 'a', 't', 'a'});
    AppendU32(wave, dataBytes);

    for (int index = 0; index < sampleCount; ++index)
    {
        const std::size_t sample = static_cast<std::size_t>(index);
        for (float value : {left[sample], right[sample]})
        {
            const std::int16_t pcm = static_cast<std::int16_t>(
                std::clamp(value, -1.0f, 1.0f) * 32767.0f);
            const std::uint16_t bits = static_cast<std::uint16_t>(pcm);
            AppendU16(wave, bits);
        }
    }
    return wave;
}
}

bool AmbientAudio::Start(std::uint32_t seed)
{
#ifdef _WIN32
    float rms = 0.0f;
    float peak = 0.0f;
    waveData_ = BuildAmbientWave(seed, rms, peak);
    if (waveData_.empty())
    {
        return false;
    }
    playing_ = PlaySoundW(reinterpret_cast<LPCWSTR>(waveData_.data()), nullptr,
        SND_MEMORY | SND_ASYNC | SND_LOOP | SND_NODEFAULT) != FALSE;
    if (playing_)
    {
        std::cout << "Ambient audio: procedural fluorescent hum + air noise | "
                  << kLoopSeconds << " s loop | RMS " << rms << " | peak " << peak << std::endl;
    }
    else
    {
        std::cerr << "Ambient audio unavailable on this system\n";
    }
    return playing_;
#else
    (void)seed;
    return false;
#endif
}

void AmbientAudio::Stop()
{
#ifdef _WIN32
    if (playing_)
    {
        PlaySoundW(nullptr, nullptr, 0);
    }
#endif
    playing_ = false;
    waveData_.clear();
}

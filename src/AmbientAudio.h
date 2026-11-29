#pragma once

#include <cstdint>
#include <vector>

class AmbientAudio
{
public:
    bool Start(std::uint32_t seed);
    void Stop();
    bool IsPlaying() const { return playing_; }

private:
    std::vector<std::uint8_t> waveData_;
    bool playing_ = false;
};

#pragma once

#include <filesystem>
#include <string>

namespace Screenshot
{
bool SaveBmp(const std::filesystem::path& directory, int width, int height,
             std::string& savedPath, float& averageBrightness);
bool SaveBmpNamed(const std::filesystem::path& filePath, int width, int height,
                  std::string& savedPath, float& averageBrightness);
}

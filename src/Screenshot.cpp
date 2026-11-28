#include "Screenshot.h"

#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

namespace
{
void WriteU16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
}

void WriteU32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
}

std::string TimeStamp()
{
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    std::ostringstream name;
    name << "shot_" << std::put_time(&local, "%Y%m%d_%H%M%S") << ".bmp";
    return name.str();
}
}

namespace Screenshot
{
bool SaveBmp(const std::filesystem::path& directory, int width, int height,
             std::string& savedPath, float& averageBrightness)
{
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error)
    {
        return false;
    }

    std::filesystem::path output = directory / TimeStamp();
    int suffix = 2;
    while (std::filesystem::exists(output))
    {
        std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        std::ostringstream name;
        name << "shot_" << std::put_time(&local, "%Y%m%d_%H%M%S") << "_" << suffix++ << ".bmp";
        output = directory / name.str();
    }
    return SaveBmpNamed(output, width, height, savedPath, averageBrightness);
}

bool SaveBmpNamed(const std::filesystem::path& filePath, int width, int height,
                  std::string& savedPath, float& averageBrightness)
{
    if (width <= 0 || height <= 0)
    {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(filePath.parent_path(), error);
    if (error)
    {
        return false;
    }

    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    double brightnessSum = 0.0;
    for (std::size_t index = 0; index < pixels.size(); index += 3)
    {
        brightnessSum += (static_cast<double>(pixels[index])
            + static_cast<double>(pixels[index + 1])
            + static_cast<double>(pixels[index + 2])) / 3.0;
    }
    averageBrightness = static_cast<float>(brightnessSum / (static_cast<double>(width) * height * 255.0));

    const int rowBytes = width * 3;
    const int padding = (4 - (rowBytes % 4)) % 4;
    const int imageBytes = (rowBytes + padding) * height;
    const int fileBytes = 14 + 40 + imageBytes;

    std::vector<std::uint8_t> header;
    header.reserve(54);
    header.push_back('B');
    header.push_back('M');
    WriteU32(header, static_cast<std::uint32_t>(fileBytes));
    WriteU16(header, 0);
    WriteU16(header, 0);
    WriteU32(header, 54);
    WriteU32(header, 40);
    WriteU32(header, static_cast<std::uint32_t>(width));
    WriteU32(header, static_cast<std::uint32_t>(height));
    WriteU16(header, 1);
    WriteU16(header, 24);
    WriteU32(header, 0);
    WriteU32(header, static_cast<std::uint32_t>(imageBytes));
    WriteU32(header, 2835);
    WriteU32(header, 2835);
    WriteU32(header, 0);
    WriteU32(header, 0);

    std::filesystem::path output = filePath;
    if (output.extension() != ".bmp")
    {
        output.replace_extension(".bmp");
    }

    std::ofstream file(output, std::ios::binary);
    if (!file)
    {
        return false;
    }
    file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    const std::array<char, 3> paddingBytes = {0, 0, 0};
    std::vector<std::uint8_t> bgrRow(static_cast<std::size_t>(rowBytes));
    for (int y = 0; y < height; ++y)
    {
        const int rowStart = y * rowBytes;
        for (int x = 0; x < width; ++x)
        {
            bgrRow[static_cast<std::size_t>(x * 3)] = pixels[static_cast<std::size_t>(rowStart + x * 3 + 2)];
            bgrRow[static_cast<std::size_t>(x * 3 + 1)] = pixels[static_cast<std::size_t>(rowStart + x * 3 + 1)];
            bgrRow[static_cast<std::size_t>(x * 3 + 2)] = pixels[static_cast<std::size_t>(rowStart + x * 3)];
        }
        file.write(reinterpret_cast<const char*>(bgrRow.data()), rowBytes);
        if (padding > 0)
        {
            file.write(paddingBytes.data(), padding);
        }
    }
    file.close();
    if (!file)
    {
        return false;
    }
    savedPath = output.string();
    return true;
}
}

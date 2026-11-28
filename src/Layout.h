#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

enum class CellType : std::uint8_t
{
    Wall,
    Floor
};

enum class SegmentKind
{
    Flat,
    Uphill,
    Downhill
};

struct CorridorSegment
{
    int startX = 0;
    int startZ = 0;
    int dirX = 0;
    int dirZ = 1;
    int length = 0;
    float startHeight = 0.0f;
    float endHeight = 0.0f;
    SegmentKind kind = SegmentKind::Flat;
    bool branch = false;

    int EndX() const { return startX + dirX * (length - 1); }
    int EndZ() const { return startZ + dirZ * (length - 1); }
    float HeightAt(float distance) const;
};

struct Room
{
    int minX = 0;
    int maxX = 0;
    int minZ = 0;
    int maxZ = 0;
    int entranceX = 0;
    int entranceZ = 0;
};

struct Light
{
    glm::vec3 position = glm::vec3(0.0f);
    int dirX = 0;
    int dirZ = 1;
    bool flicker = false;
    float baseIntensity = 1.0f;
};

struct LayoutReport
{
    int floorCells = 0;
    int corridorSegments = 0;
    int mainSegments = 0;
    int turns = 0;
    int branches = 0;
    int slopes = 0;
    int flatSegments = 0;
    int rooms = 0;
    int lights = 0;
    bool connectivity = false;
    bool heightContinuity = false;
    bool heightRange = false;
    bool valid = false;
};

class Layout
{
public:
    static constexpr int kWidth = 80;
    static constexpr int kHeight = 80;
    static constexpr float kCellSize = 1.0f;
    static constexpr float kCeilingHeight = 3.0f;
    static constexpr float kMaxHeightStep = 0.35f;

    std::vector<CellType> type;
    std::vector<float> floorH;
    std::vector<CorridorSegment> segments;
    std::vector<Room> rooms;
    std::vector<Light> lights;
    glm::ivec2 spawn = glm::ivec2(kWidth / 2, kHeight / 2);
    glm::ivec2 spawnDirection = glm::ivec2(0, 1);
    std::uint32_t requestedSeed = 0;
    std::uint32_t actualSeed = 0;
    int generationAttempts = 0;

    Layout();

    bool Generate(std::uint32_t seed);
    LayoutReport Validate() const;
    void PrintReport(const LayoutReport& report) const;
    float HeightAt(float x, float z) const;
    float HeightAtCellCenter(int x, int z) const;
    float StainAt(float x, float z) const;
    bool IsFloor(int x, int z) const;
    int Index(int x, int z) const { return z * kWidth + x; }
    int CornerIndex(int x, int z) const { return z * (kWidth + 1) + x; }

private:
    std::mt19937 random_;
    std::vector<bool> cornerInitialized_;
    int mainSegmentCount_ = 0;
    int mainTurns_ = 0;
    int branchCount_ = 0;

    void Reset(std::uint32_t seed);
    bool BuildMainPath();
    bool BuildBranches();
    bool TryAddSegment(int startX, int startZ, int dirX, int dirZ, int length,
                       float startHeight, SegmentKind kind, bool branch,
                       CorridorSegment& result);
    bool TryAddRoom(const CorridorSegment& segment);
    bool TryAddSpawnRoom();
    void GenerateLights();
    bool HeightsValid() const;
    float ChooseSlopeDelta(float startHeight, int slopeCells, SegmentKind kind);
    static SegmentKind RandomSegmentKind(std::mt19937& random, int segmentIndex);
};

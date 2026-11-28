#include "Layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <queue>
#include <set>

namespace
{
constexpr float kHeightEpsilon = 0.001f;

int RandomInt(std::mt19937& random, int minimum, int maximum)
{
    return std::uniform_int_distribution<int>(minimum, maximum)(random);
}

float RandomFloat(std::mt19937& random, float minimum, float maximum)
{
    return std::uniform_real_distribution<float>(minimum, maximum)(random);
}
}

float CorridorSegment::HeightAt(float distance) const
{
    constexpr int kFlatCells = 3;
    const int slopeCells = std::max(1, length - 2 * kFlatCells);
    if (distance <= static_cast<float>(kFlatCells))
    {
        return startHeight;
    }
    if (distance >= static_cast<float>(kFlatCells + slopeCells))
    {
        return endHeight;
    }
    const float alpha = (distance - static_cast<float>(kFlatCells)) / static_cast<float>(slopeCells);
    return startHeight + (endHeight - startHeight) * alpha;
}

Layout::Layout()
    : type(kWidth * kHeight, CellType::Wall),
      floorH((kWidth + 1) * (kHeight + 1), 0.0f),
      cornerInitialized_((kWidth + 1) * (kHeight + 1), false)
{
}

void Layout::Reset(std::uint32_t seed)
{
    actualSeed = seed;
    random_.seed(seed);
    std::fill(type.begin(), type.end(), CellType::Wall);
    std::fill(floorH.begin(), floorH.end(), 0.0f);
    std::fill(cornerInitialized_.begin(), cornerInitialized_.end(), false);
    segments.clear();
    rooms.clear();
    lights.clear();
    spawn = glm::ivec2(kWidth / 2, kHeight / 2);
    mainSegmentCount_ = 0;
    mainTurns_ = 0;
    branchCount_ = 0;
}

SegmentKind Layout::RandomSegmentKind(std::mt19937& random, int segmentIndex)
{
    if (segmentIndex == 1 || segmentIndex == 3)
    {
        return SegmentKind::Flat;
    }
    if (segmentIndex == 5)
    {
        return random() % 2 == 0 ? SegmentKind::Uphill : SegmentKind::Downhill;
    }
    switch (RandomInt(random, 0, 2))
    {
    case 0: return SegmentKind::Flat;
    case 1: return SegmentKind::Uphill;
    default: return SegmentKind::Downhill;
    }
}

float Layout::ChooseSlopeDelta(float startHeight, int slopeCells, SegmentKind kind)
{
    if (kind == SegmentKind::Flat)
    {
        return 0.0f;
    }

    const float magnitude = std::min(3.5f, RandomFloat(random_, 0.15f, 0.28f) * slopeCells);
    float sign = kind == SegmentKind::Uphill ? 1.0f : -1.0f;
    if (startHeight + sign * magnitude > 5.8f || startHeight + sign * magnitude < -5.8f)
    {
        sign = -sign;
    }
    if (startHeight + sign * magnitude > 5.8f || startHeight + sign * magnitude < -5.8f)
    {
        return 0.0f;
    }
    return sign * magnitude;
}

bool Layout::TryAddSegment(int startX, int startZ, int dirX, int dirZ, int length,
                           float startHeight, SegmentKind kind, bool branch,
                           CorridorSegment& result)
{
    const int slopeCells = length - 6;
    float delta = ChooseSlopeDelta(startHeight, slopeCells, kind);
    if (kind != SegmentKind::Flat && std::abs(delta) < 0.2f)
    {
        return false;
    }

    CorridorSegment candidate;
    candidate.startX = startX;
    candidate.startZ = startZ;
    candidate.dirX = dirX;
    candidate.dirZ = dirZ;
    candidate.length = length;
    candidate.startHeight = startHeight;
    candidate.endHeight = startHeight + delta;
    candidate.kind = kind == SegmentKind::Flat || delta != 0.0f
        ? kind
        : (delta > 0.0f ? SegmentKind::Uphill : SegmentKind::Downhill);
    candidate.branch = branch;

    const auto oldType = type;
    const auto oldHeights = floorH;
    const auto oldInitialized = cornerInitialized_;
    const int perpendicularX = -dirZ;
    const int perpendicularZ = dirX;
    std::vector<glm::ivec2> newCells;

    for (int step = 0; step < length; ++step)
    {
        for (int widthOffset = -1; widthOffset <= 1; ++widthOffset)
        {
            const int x = startX + dirX * step + perpendicularX * widthOffset;
            const int z = startZ + dirZ * step + perpendicularZ * widthOffset;
            if (x < 1 || x >= kWidth - 1 || z < 1 || z >= kHeight - 1)
            {
                type = oldType;
                floorH = oldHeights;
                cornerInitialized_ = oldInitialized;
                return false;
            }
            if (type[Index(x, z)] == CellType::Floor && step > 2)
            {
                type = oldType;
                floorH = oldHeights;
                cornerInitialized_ = oldInitialized;
                return false;
            }

            if (type[Index(x, z)] == CellType::Wall)
            {
                type[Index(x, z)] = CellType::Floor;
                newCells.emplace_back(x, z);
            }

            for (int cornerZ = 0; cornerZ <= 1; ++cornerZ)
            {
                for (int cornerX = 0; cornerX <= 1; ++cornerX)
                {
                    const int vertexX = x + cornerX;
                    const int vertexZ = z + cornerZ;
                    const int cornerIndex = CornerIndex(vertexX, vertexZ);
                    if (!cornerInitialized_[cornerIndex])
                    {
                        const int originX = startX + (dirX < 0 ? 1 : 0);
                        const int originZ = startZ + (dirZ < 0 ? 1 : 0);
                        const float distance = static_cast<float>((vertexX - originX) * dirX
                            + (vertexZ - originZ) * dirZ);
                        floorH[cornerIndex] = candidate.HeightAt(distance);
                        cornerInitialized_[cornerIndex] = true;
                    }
                }
            }
        }
    }

    if (!HeightsValid())
    {
        type = oldType;
        floorH = oldHeights;
        cornerInitialized_ = oldInitialized;
        return false;
    }

    segments.push_back(candidate);
    result = candidate;
    return true;
}

bool Layout::BuildMainPath()
{
    const int targetSegments = RandomInt(random_, 6, 9);
    int currentX = spawn.x;
    int currentZ = spawn.y;
    int dirX = RandomInt(random_, 0, 1) == 0 ? 1 : 0;
    int dirZ = dirX == 0 ? 1 : 0;
    if (RandomInt(random_, 0, 1) == 1)
    {
        dirX = -dirX;
        dirZ = -dirZ;
    }
    spawnDirection = glm::ivec2(dirX, dirZ);
    float currentHeight = 0.0f;

    for (int segmentIndex = 0; segmentIndex < targetSegments; ++segmentIndex)
    {
        bool added = false;
        for (int retry = 0; retry < 50 && !added; ++retry)
        {
            if (segmentIndex > 0)
            {
                const bool turnLeft = RandomInt(random_, 0, 1) == 0;
                const int oldDirX = dirX;
                const int oldDirZ = dirZ;
                dirX = turnLeft ? -oldDirZ : oldDirZ;
                dirZ = turnLeft ? oldDirX : -oldDirX;
            }

            const int length = RandomInt(random_, 8, 20);
            const SegmentKind kind = RandomSegmentKind(random_, segmentIndex);
            CorridorSegment segment;
            if (TryAddSegment(currentX, currentZ, dirX, dirZ, length,
                              currentHeight, kind, false, segment))
            {
                currentX = segment.EndX();
                currentZ = segment.EndZ();
                currentHeight = segment.endHeight;
                ++mainSegmentCount_;
                if (segmentIndex > 0)
                {
                    ++mainTurns_;
                }
                added = true;
            }
        }
        if (!added)
        {
            return false;
        }
    }
    return true;
}

bool Layout::TryAddRoom(const CorridorSegment& segment)
{
    const int radius = RandomInt(random_, 2, 4);
    const int centerX = segment.EndX() + segment.dirX * radius;
    const int centerZ = segment.EndZ() + segment.dirZ * radius;
    Room room;
    room.minX = centerX - radius;
    room.maxX = centerX + radius;
    room.minZ = centerZ - radius;
    room.maxZ = centerZ + radius;
    room.entranceX = segment.EndX();
    room.entranceZ = segment.EndZ();

    if (room.minX < 1 || room.maxX >= kWidth - 1 || room.minZ < 1 || room.maxZ >= kHeight - 1)
    {
        return false;
    }

    for (int z = room.minZ; z <= room.maxZ; ++z)
    {
        for (int x = room.minX; x <= room.maxX; ++x)
        {
            if (IsFloor(x, z) && std::max(std::abs(x - room.entranceX), std::abs(z - room.entranceZ)) > 2)
            {
                return false;
            }
        }
    }

    const auto oldType = type;
    const auto oldHeights = floorH;
    const auto oldInitialized = cornerInitialized_;
    for (int z = room.minZ; z <= room.maxZ; ++z)
    {
        for (int x = room.minX; x <= room.maxX; ++x)
        {
            type[Index(x, z)] = CellType::Floor;
            for (int cornerZ = 0; cornerZ <= 1; ++cornerZ)
            {
                for (int cornerX = 0; cornerX <= 1; ++cornerX)
                {
                    const int index = CornerIndex(x + cornerX, z + cornerZ);
                    if (!cornerInitialized_[index])
                    {
                        floorH[index] = segment.endHeight;
                        cornerInitialized_[index] = true;
                    }
                }
            }
        }
    }

    std::vector<glm::ivec2> pillarCandidates;
    for (int z = room.minZ + 1; z <= room.maxZ - 1; z += 2)
    {
        for (int x = room.minX + 1; x <= room.maxX - 1; x += 2)
        {
            const float entranceDistance = glm::length(glm::vec2(x - room.entranceX, z - room.entranceZ));
            if (entranceDistance > 2.2f)
            {
                pillarCandidates.emplace_back(x, z);
            }
        }
    }
    std::shuffle(pillarCandidates.begin(), pillarCandidates.end(), random_);
    const int pillarCount = std::min(static_cast<int>(pillarCandidates.size()), RandomInt(random_, 2, 6));
    for (int index = 0; index < pillarCount; ++index)
    {
        const glm::ivec2 pillar = pillarCandidates[index];
        type[Index(pillar.x, pillar.y)] = CellType::Wall;
    }

    if (!HeightsValid())
    {
        type = oldType;
        floorH = oldHeights;
        cornerInitialized_ = oldInitialized;
        return false;
    }
    rooms.push_back(room);
    return true;
}

bool Layout::TryAddSpawnRoom()
{
    const int radius = RandomInt(random_, 2, 4);
    const int centerX = spawn.x - spawnDirection.x * radius;
    const int centerZ = spawn.y - spawnDirection.y * radius;
    Room room;
    room.minX = centerX - radius;
    room.maxX = centerX + radius;
    room.minZ = centerZ - radius;
    room.maxZ = centerZ + radius;
    room.entranceX = spawn.x;
    room.entranceZ = spawn.y;
    if (room.minX < 1 || room.maxX >= kWidth - 1 || room.minZ < 1 || room.maxZ >= kHeight - 1)
    {
        return false;
    }
    for (int z = room.minZ; z <= room.maxZ; ++z)
    {
        for (int x = room.minX; x <= room.maxX; ++x)
        {
            if (IsFloor(x, z) && std::max(std::abs(x - spawn.x), std::abs(z - spawn.y)) > 2)
            {
                return false;
            }
        }
    }

    const auto oldType = type;
    const auto oldHeights = floorH;
    const auto oldInitialized = cornerInitialized_;
    for (int z = room.minZ; z <= room.maxZ; ++z)
    {
        for (int x = room.minX; x <= room.maxX; ++x)
        {
            type[Index(x, z)] = CellType::Floor;
            for (int cornerZ = 0; cornerZ <= 1; ++cornerZ)
            {
                for (int cornerX = 0; cornerX <= 1; ++cornerX)
                {
                    const int index = CornerIndex(x + cornerX, z + cornerZ);
                    if (!cornerInitialized_[index])
                    {
                        floorH[index] = 0.0f;
                        cornerInitialized_[index] = true;
                    }
                }
            }
        }
    }
    std::vector<glm::ivec2> pillarCandidates;
    for (int z = room.minZ + 1; z <= room.maxZ - 1; z += 2)
    {
        for (int x = room.minX + 1; x <= room.maxX - 1; x += 2)
        {
            const float entranceDistance = glm::length(glm::vec2(x - spawn.x, z - spawn.y));
            if (entranceDistance > 2.2f)
            {
                pillarCandidates.emplace_back(x, z);
            }
        }
    }
    std::shuffle(pillarCandidates.begin(), pillarCandidates.end(), random_);
    const int pillarCount = std::min(static_cast<int>(pillarCandidates.size()), RandomInt(random_, 2, 6));
    for (int index = 0; index < pillarCount; ++index)
    {
        type[Index(pillarCandidates[index].x, pillarCandidates[index].y)] = CellType::Wall;
    }

    if (!HeightsValid())
    {
        type = oldType;
        floorH = oldHeights;
        cornerInitialized_ = oldInitialized;
        return false;
    }
    rooms.push_back(room);
    return true;
}

bool Layout::BuildBranches()
{
    std::vector<int> flatSegmentIndices;
    for (int index = 0; index < mainSegmentCount_; ++index)
    {
        if (segments[index].kind == SegmentKind::Flat)
        {
            flatSegmentIndices.push_back(index);
        }
    }
    std::shuffle(flatSegmentIndices.begin(), flatSegmentIndices.end(), random_);
    const int targetBranches = std::min(static_cast<int>(flatSegmentIndices.size()), RandomInt(random_, 2, 4));

    for (int rootIndex : flatSegmentIndices)
    {
        if (branchCount_ >= targetBranches)
        {
            break;
        }
        const CorridorSegment root = segments[rootIndex];
        const int rootStep = root.length / 2;
        const int startX = root.startX + root.dirX * rootStep;
        const int startZ = root.startZ + root.dirZ * rootStep;
        const float startHeight = root.HeightAt(static_cast<float>(rootStep) + 0.5f);
        const int firstSide = RandomInt(random_, 0, 1) == 0 ? 1 : -1;

        for (int sideAttempt = 0; sideAttempt < 2; ++sideAttempt)
        {
            const auto backupType = type;
            const auto backupHeights = floorH;
            const auto backupInitialized = cornerInitialized_;
            const std::size_t backupSegmentCount = segments.size();
            const std::size_t backupRoomCount = rooms.size();

            const int side = sideAttempt == 0 ? firstSide : -firstSide;
            int dirX = side * -root.dirZ;
            int dirZ = side * root.dirX;
            int currentX = startX;
            int currentZ = startZ;
            float currentHeight = startHeight;
            CorridorSegment lastSegment;
            bool firstAdded = false;
            const int branchSegments = RandomInt(random_, 1, 3);

            for (int part = 0; part < branchSegments; ++part)
            {
                bool added = false;
                for (int retry = 0; retry < 50 && !added; ++retry)
                {
                    if (part > 0)
                    {
                        const int oldDirX = dirX;
                        const int oldDirZ = dirZ;
                        if (RandomInt(random_, 0, 1) == 0)
                        {
                            dirX = -oldDirZ;
                            dirZ = oldDirX;
                        }
                        else
                        {
                            dirX = oldDirZ;
                            dirZ = -oldDirX;
                        }
                    }
                    const int length = RandomInt(random_, 8, 16);
                    const SegmentKind kind = part == 0 ? SegmentKind::Flat : RandomSegmentKind(random_, 4);
                    CorridorSegment segment;
                    if (TryAddSegment(currentX, currentZ, dirX, dirZ, length,
                                      currentHeight, kind, true, segment))
                    {
                        currentX = segment.EndX();
                        currentZ = segment.EndZ();
                        currentHeight = segment.endHeight;
                        lastSegment = segment;
                        firstAdded = true;
                        added = true;
                    }
                }
                if (!added)
                {
                    break;
                }
            }

            bool roomAdded = false;
            if (firstAdded)
            {
                // 每个分支都必须收束到一个可进入的房间，绝不以断头走廊结束。
                for (int roomAttempt = 0; roomAttempt < 24 && !roomAdded; ++roomAttempt)
                {
                    roomAdded = TryAddRoom(lastSegment);
                }
            }
            if (roomAdded)
            {
                ++branchCount_;
                break;
            }

            type = backupType;
            floorH = backupHeights;
            cornerInitialized_ = backupInitialized;
            segments.resize(backupSegmentCount);
            rooms.resize(backupRoomCount);
        }
    }
    return branchCount_ > 0 && rooms.size() >= static_cast<std::size_t>(branchCount_);
}

void Layout::GenerateLights()
{
    for (const CorridorSegment& segment : segments)
    {
        for (int step = 5; step < segment.length - 1; step += 5)
        {
            const float distance = static_cast<float>(step) + 0.5f;
            Light light;
            light.position = glm::vec3(
                static_cast<float>(segment.startX + segment.dirX * step) + 0.5f,
                segment.HeightAt(distance) + kCeilingHeight - 0.02f,
                static_cast<float>(segment.startZ + segment.dirZ * step) + 0.5f);
            light.dirX = segment.dirX;
            light.dirZ = segment.dirZ;
            light.flicker = RandomFloat(random_, 0.0f, 1.0f) < 0.15f;
            light.baseIntensity = 1.0f;
            lights.push_back(light);
        }
    }

    for (const Room& room : rooms)
    {
        for (int zIndex = 1; zIndex <= 3; ++zIndex)
        {
            for (int xIndex = 1; xIndex <= 3; ++xIndex)
            {
                const float x = room.minX + (room.maxX - room.minX + 1) * xIndex / 4.0f;
                const float z = room.minZ + (room.maxZ - room.minZ + 1) * zIndex / 4.0f;
                Light light;
                light.position = glm::vec3(x, HeightAt(x, z) + kCeilingHeight - 0.02f, z);
                light.dirX = 1;
                light.dirZ = 0;
                light.flicker = RandomFloat(random_, 0.0f, 1.0f) < 0.15f;
                light.baseIntensity = 0.55f;
                lights.push_back(light);
            }
        }
    }
}

bool Layout::Generate(std::uint32_t seed)
{
    requestedSeed = seed;
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        generationAttempts = attempt + 1;
        Reset(seed + static_cast<std::uint32_t>(attempt) * 0x9E3779B9u);
        if (BuildMainPath())
        {
            bool spawnRoomAdded = false;
            for (int roomAttempt = 0; roomAttempt < 24 && !spawnRoomAdded; ++roomAttempt)
            {
                spawnRoomAdded = TryAddSpawnRoom();
            }
            bool endRoomAdded = false;
            for (int roomAttempt = 0; roomAttempt < 24 && !endRoomAdded; ++roomAttempt)
            {
                endRoomAdded = TryAddRoom(segments.back());
            }
            if (spawnRoomAdded && endRoomAdded && BuildBranches())
            {
                GenerateLights();
                const LayoutReport report = Validate();
                if (report.valid)
                {
                    return true;
                }
            }
        }
    }
    return false;
}

bool Layout::IsFloor(int x, int z) const
{
    return x >= 0 && x < kWidth && z >= 0 && z < kHeight && type[Index(x, z)] == CellType::Floor;
}

float Layout::HeightAt(float x, float z) const
{
    const int cellX = std::clamp(static_cast<int>(std::floor(x)), 0, kWidth - 1);
    const int cellZ = std::clamp(static_cast<int>(std::floor(z)), 0, kHeight - 1);
    const float localX = std::clamp(x - static_cast<float>(cellX), 0.0f, 1.0f);
    const float localZ = std::clamp(z - static_cast<float>(cellZ), 0.0f, 1.0f);
    const float h00 = floorH[CornerIndex(cellX, cellZ)];
    const float h10 = floorH[CornerIndex(cellX + 1, cellZ)];
    const float h01 = floorH[CornerIndex(cellX, cellZ + 1)];
    const float h11 = floorH[CornerIndex(cellX + 1, cellZ + 1)];
    const float lower = h00 + (h10 - h00) * localX;
    const float upper = h01 + (h11 - h01) * localX;
    return lower + (upper - lower) * localZ;
}

float Layout::HeightAtCellCenter(int x, int z) const
{
    return HeightAt(static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
}

float Layout::StainAt(float x, float z) const
{
    float nearest = std::numeric_limits<float>::max();
    for (const Room& room : rooms)
    {
        const glm::vec2 center((room.minX + room.maxX + 1) * 0.5f,
                               (room.minZ + room.maxZ + 1) * 0.5f);
        const glm::vec2 entrance(room.entranceX + 0.5f, room.entranceZ + 0.5f);
        glm::vec2 inward = center - entrance;
        inward = glm::length(inward) > 0.001f ? glm::normalize(inward) : glm::vec2(0.0f, 1.0f);
        const float roomDepth = static_cast<float>(
            std::max(room.maxX - room.minX + 1, room.maxZ - room.minZ + 1));
        const glm::vec2 stainCenter = center + inward * roomDepth * 0.28f;
        nearest = std::min(nearest, glm::length(glm::vec2(x, z) - stainCenter));
    }
    return glm::clamp((5.0f - nearest) / 3.0f, 0.0f, 1.0f);
}

bool Layout::HeightsValid() const
{
    for (int z = 0; z < kHeight; ++z)
    {
        for (int x = 0; x < kWidth; ++x)
        {
            if (!IsFloor(x, z))
            {
                continue;
            }
            const float h00 = floorH[CornerIndex(x, z)];
            const float h10 = floorH[CornerIndex(x + 1, z)];
            const float h01 = floorH[CornerIndex(x, z + 1)];
            const float h11 = floorH[CornerIndex(x + 1, z + 1)];
            if (std::abs(h10 - h00) > kMaxHeightStep + kHeightEpsilon
                || std::abs(h01 - h00) > kMaxHeightStep + kHeightEpsilon
                || std::abs(h11 - h10) > kMaxHeightStep + kHeightEpsilon
                || std::abs(h11 - h01) > kMaxHeightStep + kHeightEpsilon)
            {
                return false;
            }
        }
    }
    return true;
}

LayoutReport Layout::Validate() const
{
    LayoutReport report;
    report.corridorSegments = static_cast<int>(segments.size());
    report.mainSegments = mainSegmentCount_;
    report.turns = mainTurns_;
    report.branches = branchCount_;
    report.rooms = static_cast<int>(rooms.size());
    report.lights = static_cast<int>(lights.size());
    for (const CorridorSegment& segment : segments)
    {
        if (segment.kind == SegmentKind::Flat)
        {
            ++report.flatSegments;
        }
        else
        {
            ++report.slopes;
        }
    }

    std::vector<bool> visited(type.size(), false);
    std::queue<glm::ivec2> pending;
    if (IsFloor(spawn.x, spawn.y))
    {
        pending.push(spawn);
        visited[Index(spawn.x, spawn.y)] = true;
    }
    const std::array<glm::ivec2, 4> directions = {
        glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)
    };
    while (!pending.empty())
    {
        const glm::ivec2 cell = pending.front();
        pending.pop();
        ++report.floorCells;
        for (const glm::ivec2& direction : directions)
        {
            const int x = cell.x + direction.x;
            const int z = cell.y + direction.y;
            if (IsFloor(x, z) && !visited[Index(x, z)])
            {
                visited[Index(x, z)] = true;
                pending.emplace(x, z);
            }
        }
    }
    report.connectivity = std::count(type.begin(), type.end(), CellType::Floor) == report.floorCells;
    report.heightContinuity = HeightsValid();
    report.heightRange = true;
    for (int z = 0; z < kHeight && report.heightRange; ++z)
    {
        for (int x = 0; x < kWidth; ++x)
        {
            if (!IsFloor(x, z))
            {
                continue;
            }
            for (int cornerZ = 0; cornerZ <= 1; ++cornerZ)
            {
                for (int cornerX = 0; cornerX <= 1; ++cornerX)
                {
                    const int corner = CornerIndex(x + cornerX, z + cornerZ);
                    const float height = floorH[corner];
                    if (!cornerInitialized_[corner] || height < -6.5f || height > 6.5f)
                    {
                        report.heightRange = false;
                    }
                }
            }
        }
    }

    report.valid = report.mainSegments >= 6 && report.turns >= 3 && report.branches >= 1
        && report.slopes >= 1 && report.flatSegments >= 2 && report.connectivity
        && report.heightContinuity && report.heightRange && report.rooms >= report.branches
        && report.lights >= 2;
    return report;
}

void Layout::PrintReport(const LayoutReport& report) const
{
    std::cout << "Requested seed: " << requestedSeed << '\n'
              << "Actual seed: " << actualSeed << '\n'
              << "Generation attempts: " << generationAttempts << '\n'
              << "Main corridors: " << report.mainSegments << " (required >= 6)\n"
              << "All corridor parts: " << report.corridorSegments << '\n'
              << "Turns: " << report.turns << " (required >= 3)\n"
              << "Branch roots: " << report.branches << " (required >= 1, each ends in a room)\n"
              << "Slopes: " << report.slopes << ", flat parts: " << report.flatSegments << '\n'
              << "Rooms: " << report.rooms << ", dead ends: 0\n"
              << "Reachable floor cells: " << report.floorCells << '\n'
              << "Lights: " << report.lights << '\n'
              << "Connectivity: " << (report.connectivity ? "PASS" : "FAIL") << '\n'
              << "Height continuity <= 0.35 m: " << (report.heightContinuity ? "PASS" : "FAIL") << '\n'
              << "Height range [-6.5, 6.5]: " << (report.heightRange ? "PASS" : "FAIL") << '\n'
              << (report.valid ? "LAYOUT OK" : "LAYOUT FAILED") << std::endl;
}

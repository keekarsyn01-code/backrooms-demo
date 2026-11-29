#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Camera.h"
#include "AmbientAudio.h"
#include "Horror.h"
#include "Layout.h"
#include "MeshBuilder.h"
#include "Minimap.h"
#include "Screenshot.h"
#include "Shader.h"
#include "TextureGen.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace
{
Camera* gCamera = nullptr;
bool gFirstMouse = true;
float gLastMouseX = 0.0f;
float gLastMouseY = 0.0f;

void FramebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    (void)window;
    glViewport(0, 0, width, height);
}

void MouseMovementCallback(GLFWwindow* window, double x, double y)
{
    (void)window;
    if (!gCamera)
    {
        return;
    }
    const float mouseX = static_cast<float>(x);
    const float mouseY = static_cast<float>(y);
    if (gFirstMouse)
    {
        gLastMouseX = mouseX;
        gLastMouseY = mouseY;
        gFirstMouse = false;
    }
    const float offsetX = mouseX - gLastMouseX;
    const float offsetY = gLastMouseY - mouseY;
    gLastMouseX = mouseX;
    gLastMouseY = mouseY;
    gCamera->ProcessMouseMovement(offsetX, offsetY);
}

bool Collides(const Layout& layout, const glm::vec3& position, float radius)
{
    const int minX = static_cast<int>(std::floor(position.x - radius));
    const int maxX = static_cast<int>(std::floor(position.x + radius));
    const int minZ = static_cast<int>(std::floor(position.z - radius));
    const int maxZ = static_cast<int>(std::floor(position.z + radius));
    for (int z = minZ; z <= maxZ; ++z)
    {
        for (int x = minX; x <= maxX; ++x)
        {
            if (layout.IsFloor(x, z))
            {
                continue;
            }
            const float closestX = std::clamp(position.x, static_cast<float>(x), static_cast<float>(x + 1));
            const float closestZ = std::clamp(position.z, static_cast<float>(z), static_cast<float>(z + 1));
            const float deltaX = position.x - closestX;
            const float deltaZ = position.z - closestZ;
            if (deltaX * deltaX + deltaZ * deltaZ < radius * radius)
            {
                return true;
            }
        }
    }
    return false;
}

bool ProcessMovement(GLFWwindow* window, const Layout& layout, Camera& camera, float deltaTime)
{
    bool moved = false;
    glm::vec3 forward(camera.Front.x, 0.0f, camera.Front.z);
    forward = glm::normalize(forward);
    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::vec3 direction(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) direction += forward;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) direction -= forward;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) direction += right;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) direction -= right;
    if (glm::length(direction) > 0.001f)
    {
        moved = true;
        direction = glm::normalize(direction);
        const float speedMultiplier = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 1.8f : 1.0f;
        const glm::vec3 delta = direction * (3.0f * speedMultiplier * deltaTime);
        glm::vec3 candidate = camera.Position;
        candidate.x += delta.x;
        if (!Collides(layout, candidate, 0.3f))
        {
            camera.Position.x = candidate.x;
        }
        candidate = camera.Position;
        candidate.z += delta.z;
        if (!Collides(layout, candidate, 0.3f))
        {
            camera.Position.z = candidate.z;
        }
    }
    camera.Position.y = layout.HeightAt(camera.Position.x, camera.Position.z) + 1.7f;
    return moved;
}

struct TourScene
{
    std::string fileName;
    glm::vec2 cameraXz = glm::vec2(0.0f);
    float yawDegrees = 0.0f;
    float pitchDegrees = 0.0f;
    float captureTime = 1.0f;
    int forcedLight = -1;
};

float YawForDirection(const glm::vec2& direction)
{
    return glm::degrees(std::atan2(direction.y, direction.x));
}

glm::vec2 InteriorViewpoint(const Layout& layout, const Room& room)
{
    const glm::vec2 entrance(room.entranceX + 0.5f, room.entranceZ + 0.5f);
    glm::vec2 best = entrance;
    float bestScore = -1.0f;
    for (int z = room.minZ + 1; z <= room.maxZ - 1; ++z)
    {
        for (int x = room.minX + 1; x <= room.maxX - 1; ++x)
        {
            if (!layout.IsFloor(x, z))
            {
                continue;
            }
            const glm::vec2 point(x + 0.5f, z + 0.5f);
            float wallClearance = 4.0f;
            for (int nearbyZ = -2; nearbyZ <= 2; ++nearbyZ)
            {
                for (int nearbyX = -2; nearbyX <= 2; ++nearbyX)
                {
                    if (!layout.IsFloor(x + nearbyX, z + nearbyZ))
                    {
                        wallClearance = std::min(wallClearance,
                            static_cast<float>(std::max(std::abs(nearbyX), std::abs(nearbyZ))));
                    }
                }
            }
            const float depth = glm::length(point - entrance);
            const float score = depth + wallClearance * 0.8f;
            if (score > bestScore)
            {
                bestScore = score;
                best = point;
            }
        }
    }
    return best;
}

std::vector<TourScene> BuildTour(const Layout& layout)
{
    std::vector<TourScene> scenes;
    const CorridorSegment* flatSegment = nullptr;
    const CorridorSegment* slopeSegment = nullptr;
    const CorridorSegment* branchSegment = nullptr;
    for (const CorridorSegment& segment : layout.segments)
    {
        if (segment.branch)
        {
            if (!branchSegment)
            {
                branchSegment = &segment;
            }
            continue;
        }
        if (segment.kind == SegmentKind::Flat && (!flatSegment || segment.length > flatSegment->length))
        {
            flatSegment = &segment;
        }
        if (segment.kind != SegmentKind::Flat
            && (!slopeSegment
                || std::abs(segment.endHeight - segment.startHeight)
                    > std::abs(slopeSegment->endHeight - slopeSegment->startHeight)))
        {
            slopeSegment = &segment;
        }
    }

    TourScene flat;
    flat.fileName = "01_flat_corridor";
    if (flatSegment)
    {
        const int step = std::min(4, flatSegment->length - 2);
        flat.cameraXz = glm::vec2(flatSegment->startX + flatSegment->dirX * step + 0.5f,
                                  flatSegment->startZ + flatSegment->dirZ * step + 0.5f);
        flat.yawDegrees = YawForDirection(glm::vec2(flatSegment->dirX, flatSegment->dirZ));
    }
    flat.captureTime = 1.1f;
    scenes.push_back(flat);

    TourScene slope;
    slope.fileName = "02_slope";
    if (slopeSegment)
    {
        const int slopeStart = 3;
        const int slopeCells = std::max(1, slopeSegment->length - 6);
        const int step = std::min(slopeSegment->length - 2, slopeStart + slopeCells / 3);
        slope.cameraXz = glm::vec2(slopeSegment->startX + slopeSegment->dirX * step + 0.5f,
                                   slopeSegment->startZ + slopeSegment->dirZ * step + 0.5f);
        slope.yawDegrees = YawForDirection(glm::vec2(slopeSegment->dirX, slopeSegment->dirZ));
        slope.pitchDegrees = 0.0f;
    }
    slope.captureTime = 1.1f;
    scenes.push_back(slope);

    TourScene corner;
    corner.fileName = "03_corner_branch";
    if (branchSegment)
    {
        const glm::vec2 junction(branchSegment->startX + 0.5f, branchSegment->startZ + 0.5f);
        const CorridorSegment* parent = nullptr;
        for (const CorridorSegment& segment : layout.segments)
        {
            if (segment.branch)
            {
                continue;
            }
            for (int step = 0; step < segment.length; ++step)
            {
                const glm::vec2 center(segment.startX + segment.dirX * step + 0.5f,
                                       segment.startZ + segment.dirZ * step + 0.5f);
                if (glm::length(center - junction) < 0.1f)
                {
                    parent = &segment;
                    break;
                }
            }
            if (parent)
            {
                break;
            }
        }
        const glm::vec2 parentDirection = parent
            ? glm::vec2(parent->dirX, parent->dirZ) : glm::vec2(0.0f, 1.0f);
        const glm::vec2 branchDirection(branchSegment->dirX, branchSegment->dirZ);
        corner.cameraXz = junction - parentDirection * 3.2f;
        const glm::vec2 target = junction + branchDirection * 3.0f;
        corner.yawDegrees = YawForDirection(target - corner.cameraXz);
        corner.pitchDegrees = -1.0f;
    }
    corner.captureTime = 1.1f;
    scenes.push_back(corner);

    TourScene room;
    room.fileName = "04_room_pillars";
    if (!layout.rooms.empty())
    {
        const Room& firstRoom = layout.rooms.front();
        const glm::vec2 center((firstRoom.minX + firstRoom.maxX + 1) * 0.5f,
                               (firstRoom.minZ + firstRoom.maxZ + 1) * 0.5f);
        room.cameraXz = InteriorViewpoint(layout, firstRoom);
        glm::vec2 look = center - room.cameraXz;
        look = glm::length(look) > 0.001f ? look : glm::vec2(0.0f, 1.0f);
        room.yawDegrees = YawForDirection(look);
        room.pitchDegrees = -5.0f;
    }
    room.captureTime = 1.1f;
    scenes.push_back(room);

    TourScene roomFog;
    roomFog.fileName = "05_room_fog";
    if (!layout.rooms.empty())
    {
        const Room& backRoom = layout.rooms.back();
        const glm::vec2 entrance(backRoom.entranceX + 0.5f, backRoom.entranceZ + 0.5f);
        const glm::vec2 target = InteriorViewpoint(layout, backRoom);
        roomFog.cameraXz = entrance + glm::normalize(target - entrance) * 0.8f;
        glm::vec2 look = target - roomFog.cameraXz;
        look = glm::length(look) > 0.001f ? look : glm::vec2(0.0f, 1.0f);
        roomFog.yawDegrees = YawForDirection(look);
        roomFog.pitchDegrees = -7.0f;
    }
    roomFog.captureTime = 4.4f;
    scenes.push_back(roomFog);

    TourScene lightsOut;
    lightsOut.fileName = "06_lights_out";
    int bestLight = -1;
    float bestScore = 1.0e30f;
    const CorridorSegment* selectedSegment = nullptr;
    float selectedLongitudinal = 0.0f;
    for (int segmentIndex = 0; segmentIndex < static_cast<int>(layout.segments.size()); ++segmentIndex)
    {
        const CorridorSegment& segment = layout.segments[segmentIndex];
        if (segment.branch || segment.kind != SegmentKind::Flat || segment.length < 10)
        {
            continue;
        }
        const glm::vec2 direction(segment.dirX, segment.dirZ);
        const glm::vec2 start(segment.startX + 0.5f, segment.startZ + 0.5f);
        for (int lightIndex = 0; lightIndex < static_cast<int>(layout.lights.size()); ++lightIndex)
        {
            const glm::vec2 offset = glm::vec2(layout.lights[lightIndex].position.x,
                                               layout.lights[lightIndex].position.z) - start;
            const float longitudinal = glm::dot(offset, direction);
            const float lateral = std::abs(glm::dot(offset, glm::vec2(-direction.y, direction.x)));
            if (longitudinal > 4.0f && longitudinal < segment.length - 2.0f && lateral < 0.8f)
            {
                const float score = std::abs(longitudinal - segment.length * 0.55f);
                if (score < bestScore)
                {
                    bestScore = score;
                    bestLight = lightIndex;
                    selectedSegment = &segment;
                    selectedLongitudinal = longitudinal;
                }
            }
        }
    }
    if (bestLight >= 0 && selectedSegment)
    {
        const glm::vec2 direction(selectedSegment->dirX, selectedSegment->dirZ);
        const float cameraStep = std::max(1.0f, selectedLongitudinal - 5.0f);
        lightsOut.cameraXz = glm::vec2(selectedSegment->startX + 0.5f,
                                       selectedSegment->startZ + 0.5f) + direction * cameraStep;
        lightsOut.yawDegrees = YawForDirection(direction);
        const glm::vec3 lightPosition = layout.lights[bestLight].position;
        const float horizontal = glm::length(glm::vec2(lightPosition.x, lightPosition.z) - lightsOut.cameraXz);
        const float floorHeight = layout.HeightAt(lightsOut.cameraXz.x, lightsOut.cameraXz.y);
        lightsOut.pitchDegrees = glm::degrees(std::atan2(lightPosition.y - (floorHeight + 1.7f), horizontal));
        lightsOut.forcedLight = bestLight;
    }
    lightsOut.captureTime = 1.5f;
    scenes.push_back(lightsOut);
    return scenes;
}
}

int main(int argc, char** argv)
{
	bool checkOnly = false;
	bool tourMode = false;
	std::uint32_t seed = static_cast<std::uint32_t>(
		std::chrono::high_resolution_clock::now().time_since_epoch().count());
	for (int index = 1; index < argc; ++index)
	{
		const std::string argument = argv[index];
		if (argument == "--check")
		{
			checkOnly = true;
		}
		else if (argument == "--tour")
		{
			tourMode = true;
		}
		else if (argument == "--seed" && index + 1 < argc)
		{
			seed = static_cast<std::uint32_t>(std::stoul(argv[++index]));
		}
		else
		{
			std::cerr << "Usage: backrooms [--seed N] [--check] [--tour]\n";
			return 2;
		}
	}

    Layout layout;
    if (!layout.Generate(seed))
    {
        std::cerr << "Unable to generate a valid layout\n";
        layout.PrintReport(layout.Validate());
        return 2;
    }
    if (checkOnly)
    {
        layout.PrintReport(layout.Validate());
        return 0;
    }
    std::cout << "Layout seed: " << layout.actualSeed << std::endl;

    if (!glfwInit())
    {
        std::cerr << "GLFW initialization failed\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Backrooms", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);
    glfwSwapInterval(1);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    std::cout << "OpenGL " << GLVersion.major << "." << GLVersion.minor
              << " | " << reinterpret_cast<const char*>(glGetString(GL_VERSION)) << std::endl;

    const std::filesystem::path executableDirectory = std::filesystem::absolute(argv[0]).parent_path();
    std::filesystem::path resourceDirectory = executableDirectory;
    if (std::filesystem::exists("shaders/scene.vert"))
    {
        resourceDirectory = std::filesystem::current_path();
    }
    else
    {
        const std::filesystem::path projectRoot = executableDirectory.parent_path().parent_path();
        if (std::filesystem::exists(projectRoot / "shaders/scene.vert"))
        {
            resourceDirectory = projectRoot;
        }
    }
    const std::string vertexPath = (resourceDirectory / "shaders/scene.vert").string();
    const std::string fragmentPath = (resourceDirectory / "shaders/scene.frag").string();
    Shader sceneShader(vertexPath.c_str(), fragmentPath.c_str());
    Minimap minimap;
    minimap.Initialize((resourceDirectory / "shaders/minimap.vert").string(),
                       (resourceDirectory / "shaders/minimap.frag").string());
    SceneMeshes meshes;
    MeshBuilder::Build(layout, meshes);
    if (layout.lights.size() > 128)
    {
        std::cerr << "Too many light panels for the shader uniform array\n";
        meshes.ReleaseAll();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 2;
    }
    GLuint wallpaperTexture = TextureGen::CreateWallpaper();
    GLuint carpetTexture = TextureGen::CreateCarpet();
    GLuint ceilingTexture = TextureGen::CreateCeiling();
    GLuint lightTexture = TextureGen::CreateLightPanel();
    std::vector<float> panelBrightness(128, 1.0f);
    std::vector<int> nearestLights(layout.lights.size());
    std::iota(nearestLights.begin(), nearestLights.end(), 0);
    std::vector<bool> visited(static_cast<std::size_t>(Layout::kWidth * Layout::kHeight), false);
    visited[static_cast<std::size_t>(layout.Index(layout.spawn.x, layout.spawn.y))] = true;

    const float spawnHeight = layout.HeightAtCellCenter(layout.spawn.x, layout.spawn.y);
    Camera camera(glm::vec3(layout.spawn.x + 0.5f, spawnHeight + 1.7f, layout.spawn.y + 0.5f),
                  glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::degrees(std::atan2(static_cast<float>(layout.spawnDirection.y),
                                          static_cast<float>(layout.spawnDirection.x))), 0.0f);
    gCamera = &camera;
    if (!tourMode)
    {
        glfwSetCursorPosCallback(window, MouseMovementCallback);
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    }
    glEnable(GL_DEPTH_TEST);
    HorrorSystem horror;
    horror.Initialize(layout, layout.actualSeed);
    AmbientAudio ambientAudio;
    ambientAudio.Start(layout.actualSeed);
    const std::vector<TourScene> tourScenes = BuildTour(layout);
    std::size_t tourIndex = 0;
    float tourSceneTime = 0.0f;
    bool tourPoseApplied = false;
    bool tourLightForced = false;

    float previousTime = static_cast<float>(glfwGetTime());
    float lastTitleUpdate = previousTime;
    int titleFrameCount = 0;
    int lastFps = 0;
    bool f2WasPressed = false;
    while (!glfwWindowShouldClose(window))
    {
        if (tourMode && tourIndex >= tourScenes.size())
        {
            break;
        }
        const float currentTime = static_cast<float>(glfwGetTime());
        const float deltaTime = std::min(currentTime - previousTime, 0.05f);
        previousTime = currentTime;
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        if (tourMode && !tourPoseApplied)
        {
            const TourScene& scene = tourScenes[tourIndex];
            camera.Position = glm::vec3(scene.cameraXz.x,
                layout.HeightAt(scene.cameraXz.x, scene.cameraXz.y) + 1.7f,
                scene.cameraXz.y);
            camera.Yaw = scene.yawDegrees;
            camera.Pitch = scene.pitchDegrees;
            camera.ProcessMouseMovement(0.0f, 0.0f);
            tourSceneTime = 0.0f;
            tourLightForced = false;
            tourPoseApplied = true;
        }
        const bool moving = tourMode ? false : ProcessMovement(window, layout, camera, deltaTime);
        horror.Update(layout, camera, deltaTime, moving);
        if (tourMode)
        {
            tourSceneTime += deltaTime;
            const TourScene& scene = tourScenes[tourIndex];
            if (!tourLightForced && scene.forcedLight >= 0 && tourSceneTime >= 0.15f)
            {
                horror.ForceLightOutForCapture(scene.forcedLight);
                tourLightForced = true;
            }
        }
        Camera viewCamera = camera;
        viewCamera.Position.y += horror.ViewOffset().height;
        viewCamera.Position += viewCamera.Right * horror.ViewOffset().lateral;
        const int playerCellX = std::clamp(static_cast<int>(std::floor(camera.Position.x)), 0, Layout::kWidth - 1);
        const int playerCellZ = std::clamp(static_cast<int>(std::floor(camera.Position.z)), 0, Layout::kHeight - 1);
        visited[static_cast<std::size_t>(layout.Index(playerCellX, playerCellZ))] = true;

        ++titleFrameCount;
        const float titleElapsed = currentTime - lastTitleUpdate;
        const bool titlePeriodic = titleElapsed >= 0.25f;
        if (titlePeriodic)
        {
            lastFps = static_cast<int>(std::round(
                static_cast<float>(titleFrameCount) / std::max(titleElapsed, 0.001f)));
            titleFrameCount = 0;
            lastTitleUpdate = currentTime;
        }
        if (titlePeriodic || horror.TitleGlitchActive())
        {
            std::ostringstream title;
            title << std::fixed << std::setprecision(1)
                  << "Backrooms | FPS: " << lastFps
                  << " | Pos: (" << camera.Position.x << ", " << camera.Position.y
                  << ", " << camera.Position.z << ") | Seed: " << layout.requestedSeed;
            glfwSetWindowTitle(window, horror.ModifyTitle(title.str()).c_str());
        }

        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        width = std::max(width, 1);
        height = std::max(height, 1);
        glViewport(0, 0, width, height);
        glClearColor(0.05f, 0.045f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        sceneShader.use();
        const glm::mat4 projection = glm::perspective(glm::radians(60.0f),
            static_cast<float>(width) / static_cast<float>(height), 0.1f, 100.0f);
        sceneShader.setMat4("uProjection", projection);
        sceneShader.setMat4("uView", viewCamera.GetViewMatrix());

        sceneShader.setVec3("uCameraPosition", viewCamera.Position);
        sceneShader.setFloat("uFogDensity", horror.FogDensity());
        sceneShader.setVec2("uViewport", static_cast<float>(width), static_cast<float>(height));
        sceneShader.setVec3("uFogColor", 0.05f, 0.045f, 0.03f);
        std::sort(nearestLights.begin(), nearestLights.end(), [&](int left, int right) {
            const glm::vec3 leftDelta = camera.Position - layout.lights[left].position;
            const glm::vec3 rightDelta = camera.Position - layout.lights[right].position;
            return glm::dot(leftDelta, leftDelta) < glm::dot(rightDelta, rightDelta);
        });
        const int lightCount = std::min(static_cast<int>(nearestLights.size()), 16);
        sceneShader.setInt("uLightCount", lightCount);
        for (int rank = 0; rank < lightCount; ++rank)
        {
            const int lightIndex = nearestLights[rank];
            const glm::vec3 lightPosition = layout.lights[lightIndex].position - glm::vec3(0.0f, 0.12f, 0.0f);
            sceneShader.setVec3("uLightPositions[" + std::to_string(rank) + "]", lightPosition);
            sceneShader.setFloat("uLightBrightness[" + std::to_string(rank) + "]",
                                 horror.LightBrightness(lightIndex));
        }
        for (std::size_t index = 0; index < layout.lights.size(); ++index)
        {
            panelBrightness[index] = horror.LightBrightness(static_cast<int>(index));
        }
        glUniform1fv(glGetUniformLocation(sceneShader.ID, "uPanelBrightness"), 128, panelBrightness.data());
        sceneShader.setInt("uTexture", 0);
        glActiveTexture(GL_TEXTURE0);

        sceneShader.setInt("uSurface", 0);
        glBindTexture(GL_TEXTURE_2D, carpetTexture);
        meshes.floor.Draw();
        sceneShader.setInt("uSurface", 1);
        glBindTexture(GL_TEXTURE_2D, ceilingTexture);
        meshes.ceiling.Draw();
        sceneShader.setInt("uSurface", 2);
        glBindTexture(GL_TEXTURE_2D, wallpaperTexture);
        meshes.wall.Draw();
        sceneShader.setInt("uSurface", 3);
        glBindTexture(GL_TEXTURE_2D, lightTexture);
        meshes.light.Draw();

        minimap.Render(layout, viewCamera, visited, width, height);
        if (tourMode && tourSceneTime >= tourScenes[tourIndex].captureTime)
        {
            const TourScene& scene = tourScenes[tourIndex];
            std::string savedPath;
            float averageBrightness = 0.0f;
            const std::filesystem::path capturePath = resourceDirectory / "screenshots" / (scene.fileName + ".bmp");
            if (Screenshot::SaveBmpNamed(capturePath, width, height, savedPath, averageBrightness))
            {
                std::cout << std::fixed << std::setprecision(4)
                          << "Screenshot saved: " << savedPath
                          << " | average brightness: " << averageBrightness << std::endl;
            }
            else
            {
                std::cerr << "Screenshot failed: " << capturePath.string() << std::endl;
            }
            ++tourIndex;
            tourPoseApplied = false;
        }
        const bool f2Pressed = glfwGetKey(window, GLFW_KEY_F2) == GLFW_PRESS;
        if (f2Pressed && !f2WasPressed)
        {
            std::string savedPath;
            float averageBrightness = 0.0f;
            if (Screenshot::SaveBmp(resourceDirectory / "screenshots", width, height,
                                    savedPath, averageBrightness))
            {
                std::cout << std::fixed << std::setprecision(4)
                          << "Screenshot saved: " << savedPath
                          << " | average brightness: " << averageBrightness << std::endl;
            }
            else
            {
                std::cerr << "Screenshot failed" << std::endl;
            }
        }
        f2WasPressed = f2Pressed;

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    TextureGen::Release(wallpaperTexture);
    TextureGen::Release(carpetTexture);
    TextureGen::Release(ceilingTexture);
    TextureGen::Release(lightTexture);
    ambientAudio.Stop();
    minimap.Release();
    meshes.ReleaseAll();
    gCamera = nullptr;
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

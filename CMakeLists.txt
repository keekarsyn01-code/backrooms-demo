cmake_minimum_required(VERSION 3.20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(BackroomsDemo LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw-3.4)

add_library(glm INTERFACE)
target_include_directories(glm INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glm)

add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include)

add_executable(backrooms
    src/main.cpp
    src/Layout.cpp
    src/MeshBuilder.cpp
    src/TextureGen.cpp
    src/Minimap.cpp
    src/Screenshot.cpp
    src/Horror.cpp
    src/AmbientAudio.cpp
)
target_include_directories(backrooms PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(backrooms PRIVATE glfw glad glm opengl32)
if(WIN32)
    target_link_libraries(backrooms PRIVATE winmm)
endif()

if(MSVC)
    target_compile_options(backrooms PRIVATE /W4 /permissive- /utf-8)
    set_property(TARGET backrooms PROPERTY VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

add_custom_command(TARGET backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/shaders
        $<TARGET_FILE_DIR:backrooms>/shaders
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:backrooms>/screenshots
)

cmake_minimum_required(VERSION 3.16)
project(ZombieTowerDefense LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Lets older dependency CMakeLists files configure under CMake 4.x.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

include(FetchContent)

# ---------------------------------------------------------------------------
# Dependencies (downloaded on first configure)
# ---------------------------------------------------------------------------
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE)

FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
    GIT_SHALLOW    TRUE)

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE)

# stb has no release tags; pin a commit so every clone builds the same code.
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        6b5799bae8a1fe3792691ef4b72ae26434c3e799)

# miniaudio is header-only. SOURCE_SUBDIR points at a folder without a
# CMakeLists.txt so FetchContent only downloads it (no extra targets).
FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.21
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  header-only-no-build)

FetchContent_MakeAvailable(glfw glm imgui stb miniaudio)

# GLAD (vendored, generated for OpenGL 3.3 core) -----------------------------
add_library(glad STATIC third_party/glad/src/gl.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# Dear ImGui (no CMakeLists upstream, so build it here) ----------------------
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

# stb and miniaudio (header-only) --------------------------------------------
add_library(stb INTERFACE)
target_include_directories(stb INTERFACE ${stb_SOURCE_DIR})
add_library(miniaudio INTERFACE)
target_include_directories(miniaudio INTERFACE ${miniaudio_SOURCE_DIR})

# ---------------------------------------------------------------------------
# Game executable
# ---------------------------------------------------------------------------
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/src/*.cpp
    ${CMAKE_SOURCE_DIR}/src/*.h)

add_executable(ZombieTD ${GAME_SOURCES})
target_include_directories(ZombieTD PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ZombieTD PRIVATE glad glfw glm::glm imgui stb miniaudio)

# Shaders/textures are loaded straight from the source tree, so edits to
# shaders take effect without rebuilding. A copy also goes next to the
# executable so the Release folder can be moved or shared (see core/Paths.h).
add_custom_command(TARGET ZombieTD POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:ZombieTD>/assets
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZombieTD>/assets/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf $<TARGET_FILE_DIR:ZombieTD>/assets/fonts
    VERBATIM)
target_compile_definitions(ZombieTD PRIVATE
    ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets/"
    UI_FONT_PATH="${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf"  # bundled with Dear ImGui
    GLFW_INCLUDE_NONE)  # GLAD provides the GL headers, not GLFW

if(MSVC)
    target_compile_options(ZombieTD PRIVATE /W4 /permissive-)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ZombieTD)
else()
    target_compile_options(ZombieTD PRIVATE -Wall -Wextra)
endif()

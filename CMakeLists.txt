cmake_minimum_required(VERSION 3.16)
project(ProjectSelene LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Build the C++ runtime into the program, so it runs on PCs without the Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(/utf-8 /permissive-)
  # Put Selene first in the Visual Studio solution so F5 runs it.
  set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT selene)
endif()

# ----------------------------------------------------------------------------
# Third-party libraries (all vendored in thirdparty/, no downloads needed)
# ----------------------------------------------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
add_subdirectory(thirdparty/glfw EXCLUDE_FROM_ALL)

add_library(glad STATIC thirdparty/glad/src/gl.c)
target_include_directories(glad PUBLIC thirdparty/glad/include)

add_library(imgui STATIC
  thirdparty/imgui/imgui.cpp
  thirdparty/imgui/imgui_draw.cpp
  thirdparty/imgui/imgui_tables.cpp
  thirdparty/imgui/imgui_widgets.cpp
  thirdparty/imgui/imgui_demo.cpp
  thirdparty/imgui/backends/imgui_impl_glfw.cpp
  thirdparty/imgui/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC thirdparty/imgui thirdparty/imgui/backends)
target_link_libraries(imgui PUBLIC glfw)
target_compile_definitions(imgui PUBLIC GLFW_INCLUDE_NONE)

add_library(glm INTERFACE)
target_include_directories(glm SYSTEM INTERFACE thirdparty/glm)

find_package(OpenGL REQUIRED)

# ----------------------------------------------------------------------------
# Selene core: geometry and fitting code with no OpenGL dependency.
# Kept separate so it can be unit-tested headlessly.
# ----------------------------------------------------------------------------
add_library(selene_core STATIC
  src/spline/BSpline.cpp
  src/spline/BSplineSurface.cpp
  src/spline/LeastSquaresFit.cpp
  src/spline/Refinement.cpp
  src/spline/Multires.cpp
  src/site/Site.cpp
  src/site/TerrainEdit.cpp
  src/terrain/HeightGrid.cpp
  src/site/RoadCheck.cpp)
target_include_directories(selene_core PUBLIC src)
target_link_libraries(selene_core PUBLIC glm)
if(MSVC)
  target_compile_options(selene_core PRIVATE /W4)
else()
  target_compile_options(selene_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ----------------------------------------------------------------------------
# Selene application
# ----------------------------------------------------------------------------
add_executable(selene
  src/main.cpp
  src/app/App.cpp
  src/app/Camera.cpp
  src/gfx/Shader.cpp
  src/gfx/Mesh.cpp
  src/gfx/TerrainRenderer.cpp
  src/gfx/SiteRenderer.cpp
  src/gfx/ShadowMap.cpp
  src/gfx/Texture.cpp
  src/gfx/Sky.cpp
  src/gfx/Frame.cpp)
target_include_directories(selene PRIVATE thirdparty/stb)
target_link_libraries(selene PRIVATE selene_core imgui glad glfw OpenGL::GL)
# Shaders and data are loaded from the project folder, so the app runs from any build directory.
target_compile_definitions(selene PRIVATE SELENE_ROOT="${CMAKE_SOURCE_DIR}")
set_target_properties(selene PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# ----------------------------------------------------------------------------
# Unit tests (headless)
# ----------------------------------------------------------------------------
enable_testing()
add_executable(selene_tests tests/test_bspline.cpp)
target_link_libraries(selene_tests PRIVATE selene_core)
target_compile_definitions(selene_tests PRIVATE SELENE_ROOT="${CMAKE_SOURCE_DIR}")
add_test(NAME selene_tests COMMAND selene_tests)
add_executable(selene_site_tests tests/test_site.cpp)
target_link_libraries(selene_site_tests PRIVATE selene_core)
add_test(NAME selene_site_tests COMMAND selene_site_tests)

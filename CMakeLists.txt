cmake_minimum_required(VERSION 3.25)

project(Aerowright
    VERSION 1.0.4
    DESCRIPTION "Wind tunnel simulator for airfoils and airframes"
    LANGUAGES C CXX)

# "-rc1", "-rc3" for release candidates; empty for the release itself.
set(AEROWRIGHT_VERSION_SUFFIX "")
set(AEROWRIGHT_VERSION_FULL "${PROJECT_VERSION}${AEROWRIGHT_VERSION_SUFFIX}")

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(AEROWRIGHT_BUILD_TESTS "Build the unit and validation tests" ON)
option(AEROWRIGHT_BUILD_APP "Build the Aerowright app (needs a desktop OpenGL 4.6 driver to run)" ON)

# One self-contained .exe: link the GCC runtime statically so the zip needs no extra DLLs.
if(MINGW)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

include(cmake/Dependencies.cmake)

# ---------------------------------------------------------------------------
# aerowright_core: physics, geometry and maths. No window, no OpenGL, so the
# tests (and later a command-line solver) can use it on their own.
# ---------------------------------------------------------------------------
add_library(aerowright_core STATIC
    src/core/Atmosphere.cpp
    src/core/Parallel.cpp
    src/geometry/Naca.cpp
    src/geometry/WingMesh.cpp
    src/geometry/BodyMesh.cpp
    src/geometry/EngineMesh.cpp
    src/solvers/lbm/LbmDomain.cpp
    src/solvers/lbm/LbmCpu.cpp
    src/solvers/lbm/CylinderBenchmark.cpp
    src/solvers/lbm/MeshShape.cpp
    src/solvers/lbm/WingTunnel.cpp
    src/solvers/aero/Airfoil2d.cpp
    src/solvers/aero/Vlm.cpp
    src/solvers/structure/Beam.cpp
)
target_include_directories(aerowright_core PUBLIC src)
target_link_libraries(aerowright_core PUBLIC glm::glm)
target_compile_options(aerowright_core PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->)

configure_file(src/app/Version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/app/Version.h @ONLY)

# ---------------------------------------------------------------------------
# aerowright_project: the design being edited, its .awproj file and the
# app settings file. Also no window, so the tests cover saving and opening.
# ---------------------------------------------------------------------------
add_library(aerowright_project STATIC
    src/platform/Paths.cpp
    src/app/Autosave.cpp
    src/app/Mass.cpp
    src/app/Balance.cpp
    src/app/Envelope.cpp
    src/app/Structure.cpp
    src/app/Project.cpp
    src/app/Aero.cpp
    src/app/TunnelTest.cpp
    src/app/WingLibrary.cpp
    src/app/Flight.cpp
    src/app/FlowLines.cpp
    src/app/Guide.cpp
    src/app/Summary.cpp
    src/app/SectionPicture.cpp
    src/app/ProjectFile.cpp
    src/app/Settings.cpp
    src/app/DisplayUnits.cpp
    src/platform/FileIO.cpp
)
# Lets the compiler add up long lists several numbers at a time. Only for the picture of the air.
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(src/app/FlowLines.cpp PROPERTIES COMPILE_OPTIONS
        "-O3;-fno-math-errno;-fno-trapping-math;-fno-signed-zeros;-fassociative-math")
endif()
target_include_directories(aerowright_project PUBLIC src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(aerowright_project PUBLIC aerowright_core PRIVATE nlohmann_json::nlohmann_json miniz)
if(WIN32)
    target_link_libraries(aerowright_project PRIVATE shell32 ole32 uuid)
endif()
target_compile_options(aerowright_project PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->)

# ---------------------------------------------------------------------------
# The app itself.
# ---------------------------------------------------------------------------
if(AEROWRIGHT_BUILD_APP)
configure_file(resources/Aerowright.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/Aerowright.rc @ONLY)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/generated/Aerowright.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/Aerowright.ico;${CMAKE_CURRENT_SOURCE_DIR}/resources/AerowrightTitle.ttf")

add_executable(Aerowright WIN32
    src/main.cpp
    src/app/App.cpp
    src/app/AppFiles.cpp
    src/app/Log.cpp
    src/app/Screenshot.cpp
    src/app/Validate.cpp
    src/app/Tunnel.cpp
    src/platform/FileDialog.cpp
    src/render/Shader.cpp
    src/render/Camera.cpp
    src/render/Framebuffer.cpp
    src/render/ModelPicture.cpp
    src/render/SceneRenderer.cpp
    src/solvers/lbm/LbmGpu.cpp
    src/ui/Theme.cpp
    src/ui/Panels.cpp
    src/ui/Layout.cpp
    src/ui/Home.cpp
    src/ui/ViewCube.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/Aerowright.rc
)
target_include_directories(Aerowright PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(Aerowright PRIVATE aerowright_project glad glfw imgui implot stb)
if(WIN32)
    target_link_libraries(Aerowright PRIVATE shell32 ole32 uuid)
endif()
if(MSVC)
    target_link_options(Aerowright PRIVATE /ENTRY:mainCRTStartup)  # keep int main() with the WIN32 subsystem
endif()
target_compile_options(Aerowright PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wshadow>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->)

# Shaders live next to the .exe so they can be tweaked without a rebuild.
add_custom_command(TARGET Aerowright POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:Aerowright>/shaders)
endif()

if(AEROWRIGHT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

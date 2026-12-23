cmake_minimum_required(VERSION 3.24)
project(obs-plexus-fx VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(OBS_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps/obs" CACHE PATH "OBS 33 headers and import libs")
set(RUST_STATIC_LIB "${CMAKE_SOURCE_DIR}/target/x86_64-pc-windows-msvc/release/obs_fx_ffi.lib" CACHE FILEPATH "Rust staticlib")

add_library(obs-plexus-fx MODULE
    src/FxCommon.cpp
    src/Transform3DFilter.cpp
    src/ShapeMaskFilter.cpp
    src/SdfEffectsFilter.cpp
    src/ColorGradeFilter.cpp
    src/ChromaKeyFilter.cpp
    src/SourceMirror.cpp
    src/RetroFxFilter.cpp
    src/CustomShaderFilter.cpp
    src/plugin-main.cpp
)

target_include_directories(obs-plexus-fx PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/src"
    "${OBS_DEPS_DIR}/include"
)

if(MSVC)
    target_compile_options(obs-plexus-fx PRIVATE /W3 /permissive- /utf-8 /EHsc)
    target_link_options(obs-plexus-fx PRIVATE
        /NODEFAULTLIB:LIBCMT
        /NODEFAULTLIB:LIBCMTD
    )
endif()

target_link_libraries(obs-plexus-fx PRIVATE
    "${RUST_STATIC_LIB}"
    "${OBS_DEPS_DIR}/lib/obs.lib"
    ws2_32
    userenv
    bcrypt
    ntdll
    advapi32
    gdi32
    shell32
    synchronization
)

set_target_properties(obs-plexus-fx PROPERTIES
    OUTPUT_NAME "obs-plexus-fx"
    PREFIX ""
)

# Headless real-D3D11 libobs verifier (never bundled into release ZIP/installer).
add_executable(fx_check
    tools/fx_check.cpp
)

target_include_directories(fx_check PRIVATE
    "${OBS_DEPS_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include"
)

if(MSVC)
    target_compile_options(fx_check PRIVATE /W3 /permissive- /utf-8 /EHsc)
endif()

target_link_libraries(fx_check PRIVATE
    "${OBS_DEPS_DIR}/lib/obs.lib"
)

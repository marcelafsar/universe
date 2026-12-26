cmake_minimum_required(VERSION 3.24)

project(UniverseAi
    VERSION 1.0.0
    DESCRIPTION "Universe AI - object detection vision assist"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    add_compile_options(/EHsc)
endif()

set(UA_THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

# ============================================================
# Options
# ============================================================
option(UA_USE_TENSORRT "Build TensorRT inference backend (requires TensorRT SDK)" OFF)
option(UA_USE_CUDA_EP "Enable ONNX Runtime CUDA execution provider" OFF)
option(UA_USE_DIRECTML "Use ONNX Runtime DirectML GPU execution on Windows" ON)
# Licensing flavor: ON links the official KeyAuth SDK and gates the app
# behind a license key. OFF builds a no-auth flavor where the client stub
# authenticates locally (dev / personal builds). Selected by
# scripts/build-keyauth.bat vs scripts/build-nokeyauth.bat.
option(UA_USE_KEYAUTH "Build with KeyAuth licensing (requires KeyAuth SDK in third_party/keyauth)" ON)

# ============================================================
# ImGui
# ============================================================
set(IMGUI_DIR ${UA_THIRD_PARTY}/imgui)
add_library(ua_imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/imgui_impl_win32.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/imgui_impl_dx11.cpp
)
target_include_directories(ua_imgui PUBLIC ${IMGUI_DIR})
target_compile_definitions(ua_imgui PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
if(MSVC)
    target_compile_options(ua_imgui PRIVATE /W3)
endif()

# ============================================================
# ViGEm client (MIT, nefarius/ViGEmClient) - feeds the virtual Xbox pad.
# The bus driver itself (ViGEmBus 1.22.0, production-signed) installs from
# its official setup; this is only the user-mode client.
# ============================================================
add_library(ua_vigem STATIC
    ${UA_THIRD_PARTY}/vigem/src/ViGEmClient.cpp
)
target_include_directories(ua_vigem PUBLIC
    ${UA_THIRD_PARTY}/vigem/include
    ${UA_THIRD_PARTY}/vigem/src)
if(MSVC)
    target_compile_options(ua_vigem PRIVATE /W1 /utf-8)
endif()

# ============================================================
# nlohmann json
# ============================================================
add_library(ua_json INTERFACE)
target_include_directories(ua_json INTERFACE ${UA_THIRD_PARTY})

# ============================================================
# Interception (header only, dll loaded at runtime)
# ============================================================
add_library(ua_interception INTERFACE)
target_include_directories(ua_interception INTERFACE ${UA_THIRD_PARTY}/interception)

# ============================================================
# KeyAuth API 1.3 (official C++ SDK) - only for the KeyAuth flavor.
# The no-KeyAuth flavor skips this entirely; src/auth/keyauth_client.cpp
# compiles to a local stub in that case (see UA_USE_KEYAUTH below).
# ============================================================
if(UA_USE_KEYAUTH)
set(KEYAUTH_DIR ${UA_THIRD_PARTY}/keyauth)
add_library(ua_keyauth STATIC
    ${KEYAUTH_DIR}/auth.cpp
    ${KEYAUTH_DIR}/utils.cpp
    ${KEYAUTH_DIR}/QRCode/pingout.cpp
    ${KEYAUTH_DIR}/QRCode/qr.png.cpp
    ${KEYAUTH_DIR}/QRCode/qrcode.cpp
)
target_include_directories(ua_keyauth PUBLIC
    ${KEYAUTH_DIR}
    ${KEYAUTH_DIR}/curl
    ${KEYAUTH_DIR}/libsodium
    ${KEYAUTH_DIR}/nlohmann)
target_compile_definitions(ua_keyauth PRIVATE
    CURL_STATICLIB SODIUM_STATIC _CRT_SECURE_NO_WARNINGS)
target_link_libraries(ua_keyauth PUBLIC
    ${KEYAUTH_DIR}/curl/libcurl.lib
    ${KEYAUTH_DIR}/curl/zlib.lib
    ${KEYAUTH_DIR}/libsodium/libsodium.lib
    advapi32 normaliz wldap32 crypt32 ws2_32 winhttp
    rpcrt4 httpapi psapi wintrust dnsapi bcrypt)
if(MSVC)
    target_compile_options(ua_keyauth PRIVATE /W1 /bigobj)
endif()
endif()

# ============================================================
# ONNX Runtime
# ============================================================
add_library(ua_onnxruntime INTERFACE)
if(WIN32 AND UA_USE_DIRECTML AND EXISTS "${UA_THIRD_PARTY}/onnxruntime-directml/build/native/include/dml_provider_factory.h")
    set(UA_ORT_INCLUDE ${UA_THIRD_PARTY}/onnxruntime-directml/build/native/include)
    set(UA_ORT_NATIVE ${UA_THIRD_PARTY}/onnxruntime-directml/runtimes/win-x64/native)
    target_include_directories(ua_onnxruntime INTERFACE
        ${UA_ORT_INCLUDE}
        ${UA_THIRD_PARTY}/directml/include)
    target_link_libraries(ua_onnxruntime INTERFACE ${UA_ORT_NATIVE}/onnxruntime.lib)
    target_compile_definitions(ua_onnxruntime INTERFACE UA_ORT_DIRECTML=1)
    message(STATUS "ONNX Runtime DirectML GPU backend enabled")
else()
    set(UA_ORT_NATIVE ${UA_THIRD_PARTY}/onnxruntime/bin)
    target_include_directories(ua_onnxruntime INTERFACE ${UA_THIRD_PARTY}/onnxruntime/include)
    target_link_libraries(ua_onnxruntime INTERFACE ${UA_THIRD_PARTY}/onnxruntime/lib/onnxruntime.lib)
endif()
target_compile_definitions(ua_onnxruntime INTERFACE UA_HAVE_ONNX_RUNTIME=1)
if(UA_USE_CUDA_EP)
    target_compile_definitions(ua_onnxruntime INTERFACE UA_ORT_CUDA_EP=1)
endif()

# ============================================================
# TensorRT (optional)
# ============================================================
if(UA_USE_TENSORRT)
    find_path(UA_TRT_INCLUDE nvinfer.h
        PATHS ${UA_THIRD_PARTY}/tensorrt/include
              ${UA_TRT_ROOT}/include
        NO_DEFAULT_PATH)
    find_library(UA_TRT_LIB nvinfer
        PATHS ${UA_THIRD_PARTY}/tensorrt/lib
              ${UA_TRT_ROOT}/lib
        NO_DEFAULT_PATH)
    if(UA_TRT_INCLUDE AND UA_TRT_LIB)
        add_library(ua_tensorrt INTERFACE)
        target_include_directories(ua_tensorrt INTERFACE ${UA_TRT_INCLUDE})
        target_link_libraries(ua_tensorrt INTERFACE ${UA_TRT_LIB})
        target_compile_definitions(ua_tensorrt INTERFACE UA_HAVE_TENSORRT=1)
        message(STATUS "TensorRT backend enabled: ${UA_TRT_INCLUDE}")
    else()
        message(WARNING "UA_USE_TENSORRT=ON but TensorRT SDK not found - building without TensorRT")
        add_library(ua_tensorrt INTERFACE)
    endif()
else()
    add_library(ua_tensorrt INTERFACE)
endif()

# ============================================================
# Main executable
# ============================================================
add_executable(UniverseAi WIN32
    src/main.cpp

    src/core/config.h        src/core/config.cpp
    src/core/logger.h        src/core/logger.cpp
    src/core/timer.h
    src/core/detection.h     src/core/detection.cpp
    src/core/frame.h

    src/capture/icapture.h
    src/capture/game_capture.h   src/capture/game_capture.cpp
    src/capture/dxgi_capture.h   src/capture/dxgi_capture.cpp
    src/capture/capture_factory.h src/capture/capture_factory.cpp

    src/vision/preprocess.h  src/vision/preprocess.cpp
    src/vision/postprocess.h src/vision/postprocess.cpp
    src/vision/overlay.h     src/vision/overlay.cpp
    src/vision/crosshair.h   src/vision/crosshair.cpp

    src/inference/iengine.h
    src/inference/onnx_engine.h   src/inference/onnx_engine.cpp
    src/inference/tensorrt_engine.h src/inference/tensorrt_engine.cpp
    src/inference/engine_factory.h src/inference/engine_factory.cpp

    src/input/iinput.h
    src/input/interception_input.h src/input/interception_input.cpp
    src/input/sendinput_input.h src/input/sendinput_input.cpp
    src/input/gamepad_input.h src/input/gamepad_input.cpp
    src/input/pimouse_input.h src/input/pimouse_input.cpp
    src/input/interception_manager.h src/input/interception_manager.cpp
    src/input/input_factory.h      src/input/input_factory.cpp

    src/aim/aim_controller.h  src/aim/aim_controller.cpp

    src/auth/sk_crypt.h
    src/auth/keyauth_client.h src/auth/keyauth_client.cpp

    src/pipeline/vision_pipeline.h src/pipeline/vision_pipeline.cpp

    src/gui/app.h        src/gui/app.cpp
    src/gui/ui.h         src/gui/ui.cpp
    src/gui/ui_theme.h   src/gui/ui_theme.cpp
    src/gui/ui_widgets.h src/gui/ui_widgets.cpp
    src/gui/ui_icons.h   src/gui/ui_icons.cpp
    src/gui/sound_fx.h   src/gui/sound_fx.cpp
)

target_include_directories(UniverseAi PRIVATE src)
# KeyAuth flavor links the SDK; the no-KeyAuth flavor compiles the auth
# client as a local stub instead (no network, no key prompt).
if(UA_USE_KEYAUTH)
    target_link_libraries(UniverseAi PRIVATE ua_keyauth)
    target_compile_definitions(UniverseAi PRIVATE UA_USE_KEYAUTH=1)
endif()
target_link_libraries(UniverseAi PRIVATE
    ua_imgui
    ua_json
    ua_interception
    ua_vigem
    ua_onnxruntime
    ua_tensorrt
    d3d11
    dxgi
    dcomp
    dwmapi
    winmm
    comdlg32
    hid
    setupapi
)

target_compile_definitions(UniverseAi PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UA_APP_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_options(UniverseAi PRIVATE /W3)
endif()

# ============================================================
# Post-build: copy runtime DLLs next to the exe
# ============================================================
add_custom_command(TARGET UniverseAi POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_ORT_NATIVE}/onnxruntime.dll
        $<TARGET_FILE_DIR:UniverseAi>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/interception/interception.dll
        $<TARGET_FILE_DIR:UniverseAi>
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:UniverseAi>/interception
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/interception/interception.dll
        $<TARGET_FILE_DIR:UniverseAi>/interception
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/install-interception.exe
        $<TARGET_FILE_DIR:UniverseAi>/interception
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/INSTALLER.exe
        $<TARGET_FILE_DIR:UniverseAi>/interception
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/interception.dll
        $<TARGET_FILE_DIR:UniverseAi>/interception/interception-reference.dll
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/models/best.onnx
        $<TARGET_FILE_DIR:UniverseAi>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/models/best.onnx
        $<TARGET_FILE_DIR:UniverseAi>/reference-best.onnx
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/best.fp16.onnx
        $<TARGET_FILE_DIR:UniverseAi>/reference-best.fp16.onnx
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/models/best.engine
        $<TARGET_FILE_DIR:UniverseAi>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf
        $<TARGET_FILE_DIR:UniverseAi>
)

if(WIN32 AND UA_USE_DIRECTML)
    add_custom_command(TARGET UniverseAi POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${UA_ORT_NATIVE}/onnxruntime_providers_shared.dll
            $<TARGET_FILE_DIR:UniverseAi>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${UA_THIRD_PARTY}/directml/bin/x64-win/DirectML.dll
            $<TARGET_FILE_DIR:UniverseAi>)
endif()

# Developer smoke tests + the distribution inference check. These are
# verification tools only and are NEVER staged into the release package.
# Configure with -DUA_BUILD_TESTS=OFF for a production tree that does not
# even build them.
option(UA_BUILD_TESTS "Build developer smoke tests and dist_check" ON)
if(UA_BUILD_TESTS)
# Lightweight regression test for semantic aim zones and direct pixel offsets.
add_executable(aim_controller_smoke
    tests/aim_controller_smoke.cpp
    src/aim/aim_controller.cpp
    src/core/logger.cpp)
target_include_directories(aim_controller_smoke PRIVATE src)
target_link_libraries(aim_controller_smoke PRIVATE ua_json)
target_compile_definitions(aim_controller_smoke PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# Regression test for the enhanced low-FOV detection path (context math,
# lock eligibility, temporal confirmation, hysteresis, settings round-trip).
add_executable(low_fov_smoke
    tests/low_fov_smoke.cpp
    src/aim/aim_controller.cpp
    src/vision/overlay.cpp
    src/vision/crosshair.cpp
    src/core/config.cpp
    src/core/logger.cpp)
target_include_directories(low_fov_smoke PRIVATE src)
target_link_libraries(low_fov_smoke PRIVATE ua_json)
target_compile_definitions(low_fov_smoke PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# Crosshair settings/math regression (defaults, clamps, presets, geometry,
# config round-trip). Developer-only, never packaged.
add_executable(crosshair_smoke
    tests/crosshair_smoke.cpp
    src/vision/crosshair.cpp
    src/core/config.cpp
    src/core/logger.cpp)
target_include_directories(crosshair_smoke PRIVATE src)
target_link_libraries(crosshair_smoke PRIVATE ua_json)
target_compile_definitions(crosshair_smoke PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# Proves the staged release files can load the production model and run one
# inference on the normal user backend. Runs against dist/, never shipped.
add_executable(dist_check
    tests/dist_check.cpp
    src/inference/onnx_engine.cpp
    src/core/logger.cpp)
target_include_directories(dist_check PRIVATE src)
target_link_libraries(dist_check PRIVATE ua_onnxruntime)
target_compile_definitions(dist_check PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

# ============================================================
# Release packaging: dist/UniverseAi/ holds ONLY audited runtime files.
# The development build/ tree is never modified or distributed.
# ============================================================
set(UA_DIST_DIR ${CMAKE_CURRENT_SOURCE_DIR}/dist/UniverseAi)
set(UA_DIST_FILES_NOTE "allowlist: exe + load-time/delay-load DLLs + staged interception payload + production models")

add_custom_target(package_universe DEPENDS UniverseAi
    COMMENT "Staging clean release package in dist/UniverseAi (${UA_DIST_FILES_NOTE})"
    # Fresh deterministic staging directory.
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${UA_DIST_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${UA_DIST_DIR}/interception
    # Executable (Release).
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:UniverseAi>
        ${UA_DIST_DIR}/
    # ONNX Runtime: load-time import of UniverseAi.exe.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_ORT_NATIVE}/onnxruntime.dll
        ${UA_DIST_DIR}/
    # Driver-level mouse input: LoadLibrary'd at runtime, exe folder first.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/interception/interception.dll
        ${UA_DIST_DIR}/
    # Staged interception payload: dll the input backend prefers, plus the
    # two installer binaries the driver manager can elevate on demand.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/interception/interception.dll
        ${UA_DIST_DIR}/interception/
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/install-interception.exe
        ${UA_DIST_DIR}/interception/
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/INSTALLER.exe
        ${UA_DIST_DIR}/interception/
    # Production models: FP16 primary + validated FP32 fallback the engine
    # factory actually opens. best.onnx is a byte-duplicate of
    # reference-best.onnx and best.engine needs an absent TensorRT SDK.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/refrence/best.fp16.onnx
        ${UA_DIST_DIR}/reference-best.fp16.onnx
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${UA_THIRD_PARTY}/models/best.onnx
        ${UA_DIST_DIR}/reference-best.onnx
)

if(WIN32 AND UA_USE_DIRECTML)
    # DirectML execution provider: delay-loaded by onnxruntime.dll on the
    # normal GPU path. (onnxruntime_providers_shared.dll was audited by
    # actually running inference without it: identical directml-gpu result,
    # so it is deliberately NOT distributed.)
    add_custom_command(TARGET package_universe PRE_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${UA_THIRD_PARTY}/directml/bin/x64-win/DirectML.dll
            ${UA_DIST_DIR}/)
endif()

# Zip sibling: dist/UniverseAi.zip containing exactly dist/UniverseAi/.
add_custom_target(package_universe_zip DEPENDS package_universe
    COMMENT "Zipping dist/UniverseAi.zip"
    COMMAND ${CMAKE_COMMAND} -E chdir ${CMAKE_CURRENT_SOURCE_DIR}/dist
        ${CMAKE_COMMAND} -E tar "cf" "UniverseAi.zip" --format=zip "UniverseAi")

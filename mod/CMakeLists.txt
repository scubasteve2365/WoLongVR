cmake_minimum_required(VERSION 3.20)
project(WoLongVR LANGUAGES C CXX)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Configure with -A x64. The game is 64-bit.")
endif()
add_library(minhook STATIC
  third_party/minhook/src/buffer.c
  third_party/minhook/src/hook.c
  third_party/minhook/src/trampoline.c
  third_party/minhook/src/hde/hde64.c)
target_include_directories(minhook PUBLIC third_party/minhook/include)
# The mod loads as XINPUT1_4.dll: the game imports it statically, it is not a KnownDLL, and the menu needs XInput anyway.
set(IMGUI_DIR "C:/VRLab/bin/imgui/imgui-1.93.0" CACHE PATH "Dear ImGui")
add_library(xinput1_4 SHARED src/main.cpp src/proxy.cpp src/wlxr.cpp src/menudraw.cpp src/uiart.cpp src/xinput1_4.def
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
target_compile_features(xinput1_4 PRIVATE cxx_std_17)
target_compile_definitions(xinput1_4 PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(xinput1_4 PRIVATE minhook ws2_32 d3d11 d3d12 dxgi dinput8 dxguid windowscodecs ole32 oleaut32 winmm)
set(OPENXR_DIR "C:/VRLab/bin/openxr_loader_1.1.65" CACHE PATH "Khronos OpenXR loader")
set(FONT_FILE "C:/VRLab/bin/fonts/ebgaramond/EBGaramond.ttf" CACHE FILEPATH "EB Garamond font for the mod menu")
target_include_directories(xinput1_4 PRIVATE ${OPENXR_DIR}/include ${IMGUI_DIR} ${IMGUI_DIR}/backends)
set_property(TARGET xinput1_4 minhook PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_custom_command(TARGET xinput1_4 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:xinput1_4> ${CMAKE_CURRENT_SOURCE_DIR}/../build/xinput1_4.dll
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OPENXR_DIR}/x64/bin/openxr_loader.dll ${CMAKE_CURRENT_SOURCE_DIR}/../build/openxr_loader.dll
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FONT_FILE} ${CMAKE_CURRENT_SOURCE_DIR}/../build/fonts/EBGaramond.ttf)
target_link_options(xinput1_4 PRIVATE "/MAP")

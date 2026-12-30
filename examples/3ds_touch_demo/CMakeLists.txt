# imgui_touch's touch demo on the Nintendo 3DS: citro3d draws, libctru gives the finger. Needs devkitPro's 3ds-dev group.
#   cmake -S . -B build_3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake -DCMAKE_BUILD_TYPE=Release
#         -DIMGUI_TOUCH_BUILD_EXAMPLES=ON -DIMGUI_TOUCH_BUILD_TESTS=OFF
#   cmake --build build_3ds
#   then run build_3ds/examples/3ds_touch_demo/3ds_touch_demo.3dsx from the Homebrew Launcher.
enable_language(C ASM)  # the embedded shader
set(CMAKE_CXX_STANDARD 20)  # the renderer

# Dear ImGui has no 3DS renderer: ftpd's is fetched (MIT). A commit, because no tag of ftpd has its renderer for this
# version of Dear ImGui yet. SOURCE_SUBDIR names no folder: ftpd itself is not built.
include(FetchContent)
FetchContent_Declare(ftpd GIT_REPOSITORY https://github.com/mtheall/ftpd.git
    GIT_TAG 8cd5e109fedcdc087744338ce73aea5266650a0b SOURCE_SUBDIR none)
FetchContent_MakeAvailable(ftpd)
set(renderer_dir ${ftpd_SOURCE_DIR}/source/3ds)

# ftpd's code for the console's own font (Japanese included) is GPL-3.0: so is a .3dsx built with it. Without it, Dear
# ImGui keeps its default font, and shows no Japanese.
option(IMGUI_TOUCH_3DS_SYSTEM_FONT "The 3DS touch demo draws its text with the console's font (GPL-3.0 code of ftpd)" ON)

ctr_add_shader_library(vshader ${renderer_dir}/vshader.v.pica)
dkp_add_embedded_binary_library(vshader_data vshader)

add_executable(3ds_touch_demo main.cpp ${renderer_dir}/imgui_citro3d.cpp)
target_include_directories(3ds_touch_demo PRIVATE ${renderer_dir})
target_link_libraries(3ds_touch_demo PRIVATE imgui_touch vshader_data citro3d ctru m)
if (IMGUI_TOUCH_3DS_SYSTEM_FONT)
    target_sources(3ds_touch_demo PRIVATE ${renderer_dir}/imgui_font.cpp)
    target_include_directories(3ds_touch_demo PRIVATE ${ftpd_SOURCE_DIR}/include)  # the font's log.h
    target_compile_definitions(3ds_touch_demo PRIVATE IMGUI_TOUCH_3DS_SYSTEM_FONT)
endif()
ctr_create_3dsx(3ds_touch_demo)

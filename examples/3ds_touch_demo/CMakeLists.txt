# imgui_touch's touch demo on the Nintendo 3DS: citro3d draws, libctru gives the finger. Needs devkitPro's 3ds-dev group.
#   cmake -S . -B build_3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake -DCMAKE_BUILD_TYPE=Release
#         -DIMGUI_TOUCH_BUILD_EXAMPLES=ON -DIMGUI_TOUCH_BUILD_TESTS=OFF
#   cmake --build build_3ds
#   then run build_3ds/examples/3ds_touch_demo/3ds_touch_demo.3dsx from the Homebrew Launcher.
enable_language(C ASM)  # the embedded shader
set(CMAKE_CXX_STANDARD 20)  # the renderer

# Dear ImGui has no 3DS renderer: ftpd's is fetched. Only these files of ftpd are MIT. The rest is GPL-3.0, including
# its imgui_font.h: the one in this folder replaces it.
set(renderer_dir ${CMAKE_CURRENT_BINARY_DIR}/renderer)
function(fetch_renderer_file name sha256)
    file(DOWNLOAD https://raw.githubusercontent.com/mtheall/ftpd/8cd5e109fedcdc087744338ce73aea5266650a0b/source/3ds/${name}
        ${renderer_dir}/${name} EXPECTED_HASH SHA256=${sha256})
endfunction()
fetch_renderer_file(imgui_citro3d.cpp 794dc00d34b04bc5f1cd08ca695232489941a71ee6a02bc259876f36a70cfd62)
fetch_renderer_file(imgui_citro3d.h 4fd35bed02993798bc93edd03be7295c868a9e3fb39a6353c537dfe608421a3b)
fetch_renderer_file(vshader.v.pica ad6a0db0bc0a10d806333e988ceacf8cf161f923765d9786fc896cec4d4a9e61)
ctr_add_shader_library(vshader ${renderer_dir}/vshader.v.pica)
dkp_add_embedded_binary_library(vshader_data vshader)

add_executable(3ds_touch_demo main.cpp ${renderer_dir}/imgui_citro3d.cpp)
target_include_directories(3ds_touch_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${renderer_dir})
target_link_libraries(3ds_touch_demo PRIVATE imgui_touch vshader_data citro3d ctru m)
ctr_create_3dsx(3ds_touch_demo)

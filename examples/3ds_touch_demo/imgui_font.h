// Replaces the header of the same name that ftpd's Dear ImGui renderer (imgui_citro3d.cpp) includes. ftpd's own loads
// the system font into Dear ImGui, and is GPL-3.0; the renderer is MIT. With this one, Dear ImGui keeps its own font.
#pragma once

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>

namespace imgui
{
namespace ctru
{
// Maps the system font: the renderer looks up its textures right after this call
inline void initSystemFont()
{
    Result result = fontEnsureMapped();
    if (R_FAILED(result))
    {
        fprintf(stderr, "fontEnsureMapped: 0x%08lX\n", (unsigned long)result);
        abort();
    }
}
} // namespace ctru
} // namespace imgui

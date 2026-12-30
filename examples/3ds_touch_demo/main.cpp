// imgui_touch's touch demo on the Nintendo 3DS: the demo on the bottom screen, the time per frame on the top one.
// Dear ImGui has no backend for it: ftpd's citro3d renderer draws, and libctru gives the finger here.
// https://github.com/pthom/imgui_touch (MIT license)
//
// The screen reports one finger only: no pinch. The text fields open the system's software keyboard.

#include "imgui.h"
#include "imgui_citro3d.h"
#include "imgui_font.h"
#include "imgui_touch.h"
#include "imgui_internal.h"  // ImGuiInputTextState
#include <3ds.h>
#include <citro3d.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef IMGUI_TOUCH_3DS_SYSTEM_FONT  // else ftpd's imgui_font.cpp gives the system font to Dear ImGui
// The renderer calls this, then takes the system font's textures. Dear ImGui keeps its own font.
void imgui::ctru::initSystemFont()
{
    Result result = fontEnsureMapped();
    if (R_FAILED(result))
    {
        fprintf(stderr, "fontEnsureMapped: 0x%08lX\n", (unsigned long)result);
        abort();
    }
}
#endif

static const ImVec2 BOTTOM_SCREEN_SIZE(320.0f, 240.0f);

// The finger, to Dear ImGui (as the mouse) and to the touch layer
static void ForwardFinger()
{
    static bool was_down = false;
    static ImVec2 pos;
    bool down = (hidKeysHeld() & KEY_TOUCH) != 0;
    if (!down && !was_down)
        return;
    if (down)  // once the finger lifted, the screen gives no position: the last one stays
    {
        touchPosition touch;
        hidTouchRead(&touch);
        pos = ImVec2(touch.px, touch.py);
    }
    ImGuiTouchPhase phase = !was_down ? ImGuiTouchPhase_Began : down ? ImGuiTouchPhase_Moved : ImGuiTouchPhase_Ended;
    ImGuiTouch::AddFingerEvent(0, pos, phase);  // imgui_touch

    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(pos.x, pos.y);
    io.AddMouseButtonEvent(0, down);
    if (!down)
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);  // no finger: nothing stays hovered
    was_down = down;
}

// The system's software keyboard, for the active text field: it covers both screens, and returns once the user is done.
// Call between two frames. Returns true if the keyboard was shown.
static bool UpdateKeyboard()
{
    static bool closing = false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGuiIO& io = ImGui::GetIO();
    if (io.MouseDown[0] || g.InputEventsQueue.Size > 0)  // the tap, or the keyboard's text, is still on its way
        return false;
    if (closing)  // the field took the text: leave it, so that the next tap opens the keyboard again
    {
        ImGui::ClearActiveID();
        closing = false;
        return false;
    }
    ImGuiInputTextState* state = ImGui::GetInputTextState(ImGui::GetActiveID());
    if (!io.WantTextInput || state == nullptr)
        return false;

    // The limit is in UTF-16 units, at most 3 bytes each in UTF-8. The result needs room for all of them:
    // swkbdInputText() writes its final zero past the end of a shorter buffer.
    const int max_length = state->BufCapacity - 1;
    ImVector<char> text;
    text.resize(max_length * 3 + 1);
    SwkbdState keyboard;
    swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, max_length);
    swkbdSetInitialText(&keyboard, state->GetText());
    u32 features = SWKBD_DARKEN_TOP_SCREEN | SWKBD_PREDICTIVE_INPUT;
    if (state->Flags & ImGuiInputTextFlags_Multiline)
        features |= SWKBD_MULTILINE;
    swkbdSetFeatures(&keyboard, features);
    if (state->Flags & ImGuiInputTextFlags_Password)
        swkbdSetPasswordMode(&keyboard, SWKBD_PASSWORD_HIDE_DELAY);
    SwkbdButton button = swkbdInputText(&keyboard, text.Data, text.Size);
    if (swkbdGetResult(&keyboard) < 0)
        printf("\x1b[9;1HswkbdInputText: error %d\n", swkbdGetResult(&keyboard));

    if (button == SWKBD_BUTTON_CONFIRM)  // replaces the field's text, as if typed over it
    {
        state->SelectAll();
        if (text[0] != 0)
            io.AddInputCharactersUTF8(text.Data);
        else
        {
            io.AddKeyEvent(ImGuiKey_Backspace, true);
            io.AddKeyEvent(ImGuiKey_Backspace, false);
        }
    }
    closing = true;
    return true;
}

// The renderer takes both screens as one display: the top one (400x240), and the bottom one centered below it. Dear
// ImGui only knows the bottom one here, so that the popups stay where a finger reaches them: move what it drew.
static void MoveToBottomScreen(ImDrawData* draw_data)
{
    const ImVec2 offset(40.0f, 240.0f);
    for (ImDrawList* draw_list : draw_data->CmdLists)
    {
        for (ImDrawVert& vertex : draw_list->VtxBuffer)
        {
            vertex.pos.x += offset.x;
            vertex.pos.y += offset.y;
        }
        for (ImDrawCmd& cmd : draw_list->CmdBuffer)
        {
            cmd.ClipRect.x += offset.x;
            cmd.ClipRect.y += offset.y;
            cmd.ClipRect.z += offset.x;
            cmd.ClipRect.w += offset.y;
        }
    }
    draw_data->DisplaySize = ImVec2(400.0f, 480.0f);
}

int main(int, char**)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    printf("imgui_touch %s, Dear ImGui %s\n\nSTART: exit\n", IMGUI_TOUCH_VERSION, IMGUI_VERSION);

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C3D_RenderTarget* target = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(target, GFX_BOTTOM, GFX_LEFT,
                              GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = BOTTOM_SCREEN_SIZE;
    io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;  // thin scroll bars
    ImGui::StyleColorsDark();
    imgui::citro3d::init();

    ImGuiTouch::Setup();  // imgui_touch: the touch layer (swipe, long press)

    u64 last_tick = svcGetSystemTick();
    while (aptMainLoop())
    {
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
        ForwardFinger();

        u64 tick = svcGetSystemTick();
        io.DeltaTime = (float)((tick - last_tick) / (CPU_TICKS_PER_MSEC * 1000.0));
        last_tick = tick;
        ImGui::NewFrame();

        // The touch layer's demo, in a window that fills the bottom screen
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(BOTTOM_SCREEN_SIZE);
        ImGui::Begin("imgui_touch", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        ImGuiTouch::ShowDemoContents();
        ImGui::End();

        ImGui::Render();
        MoveToBottomScreen(ImGui::GetDrawData());
        double imgui_ms = (svcGetSystemTick() - tick) / CPU_TICKS_PER_MSEC;

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        imgui::citro3d::render(nullptr, nullptr, target);  // clears the target too
        C3D_FrameEnd(0);

        printf("\x1b[5;1HFrame:     %6.2f ms\nDear ImGui:%6.2f ms (CPU)\n", io.DeltaTime * 1000.0f, imgui_ms);

        if (UpdateKeyboard())
            last_tick = svcGetSystemTick();  // the time in the keyboard is not a frame's
    }

    imgui::citro3d::exit();
    ImGui::DestroyContext();
    C3D_Fini();
    gfxExit();
    return 0;
}

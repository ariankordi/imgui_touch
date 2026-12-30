// imgui_touch's touch demo on the Nintendo 3DS: the demo on the bottom screen, the time per frame on the top one.
// Dear ImGui has no backend for it: ftpd's citro3d renderer draws, and libctru gives the finger here.
// https://github.com/pthom/imgui_touch (MIT license)
//
// The screen reports one finger only: no pinch. The text fields open the system's software keyboard.

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_citro3d.h"
#include "imgui_font.h"
#include "imgui_touch.h"
#include "imgui_internal.h"  // the active text field, ImVec4's operators
#include <3ds.h>
#include <citro3d.h>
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

// A tap, or the A button: the active text field may open the keyboard. Not after a hold (it selects text) or a long press.
static bool keyboard_requested = false;

// The finger, to Dear ImGui (as the mouse) and to the touch layer
static void ForwardFinger()
{
    static bool was_down = false;
    static ImVec2 pos, start_pos;
    static double start_time;
    bool down = (hidKeysHeld() & KEY_TOUCH) != 0;
    if (!down && !was_down)
        return;
    if (down)  // once the finger lifted, the screen gives no position: the last one stays
    {
        touchPosition touch;
        hidTouchRead(&touch);
        pos = ImVec2(touch.px, touch.py);
    }
    if (!was_down)
    {
        start_pos = pos;
        start_time = ImGui::GetTime();
    }
    const float tap_max_move = 10.0f;  // pixels
    keyboard_requested = !down && ImLengthSqr(pos - start_pos) <= tap_max_move * tap_max_move
                         && ImGui::GetTime() - start_time < ImGuiTouch::GetConfig().LongPressSeconds;

    ImGuiTouchPhase phase = !was_down ? ImGuiTouchPhase_Began : down ? ImGuiTouchPhase_Moved : ImGuiTouchPhase_Ended;
    ImGuiTouch::AddFingerEvent(0, pos, phase);  // imgui_touch

    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(pos.x, pos.y);
    io.AddMouseButtonEvent(0, down);
    was_down = down;
}

// The Circle Pad or a New 3DS's C-Stick, whichever is pushed further: -1 to 1 on each axis, y up
static ImVec2 ReadStick()
{
    circlePosition stick, c_stick;
    hidCircleRead(&stick);
    hidCstickRead(&c_stick);  // centered on the other consoles
    if (abs(c_stick.dx) + abs(c_stick.dy) > abs(stick.dx) + abs(stick.dy))
        stick = c_stick;
    auto axis = [](float value)
    {
        const float dead_zone = 0.3f, full = 0.9f, range = 156.0f;
        float amount = ImSaturate((ImFabs(value) / range - dead_zone) / (full - dead_zone));
        return value < 0.0f ? -amount : amount;
    };
    return ImVec2(axis(stick.dx), axis(stick.dy));
}

// The buttons and the stick, to Dear ImGui's navigation. The mapping is ftpd's:
// https://github.com/mtheall/ftpd/blob/master/source/3ds/imgui_ctru.cpp
static void ForwardGamepad(ImVec2 stick)
{
    static const struct { u32 buttons; ImGuiKey key; } mapping[] = {
        {KEY_A, ImGuiKey_GamepadFaceRight},
        {KEY_B, ImGuiKey_GamepadFaceDown},
        {KEY_X, ImGuiKey_GamepadFaceUp},
        {KEY_Y, ImGuiKey_GamepadFaceLeft},
        {KEY_L | KEY_ZL, ImGuiKey_GamepadL1},
        {KEY_R | KEY_ZR, ImGuiKey_GamepadR1},
        {KEY_DUP, ImGuiKey_GamepadDpadUp},
        {KEY_DDOWN, ImGuiKey_GamepadDpadDown},
        {KEY_DLEFT, ImGuiKey_GamepadDpadLeft},
        {KEY_DRIGHT, ImGuiKey_GamepadDpadRight},
    };
    ImGuiIO& io = ImGui::GetIO();
    for (const auto& button : mapping)
        io.AddKeyEvent(button.key, (hidKeysHeld() & button.buttons) != 0);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, stick.x < 0.0f, ImMax(-stick.x, 0.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, stick.x > 0.0f, ImMax(stick.x, 0.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, stick.y > 0.0f, ImMax(stick.y, 0.0f));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, stick.y < 0.0f, ImMax(-stick.y, 0.0f));
    if (hidKeysDown() & KEY_A)
        keyboard_requested = true;
}

// The keyboard counts characters, and a text field bytes: Japanese takes 3 per character
static SwkbdCallbackResult CheckTextLength(void* max_length, const char** message, const char*, size_t length)
{
    if (length <= *(const size_t*)max_length)
        return SWKBD_CALLBACK_OK;
    *message = "This text is too long for the field.";
    return SWKBD_CALLBACK_CONTINUE;
}

// The system's software keyboard, for the active text field: it covers both screens, and returns once the user is done.
// Call between two frames. As ftpd does: https://github.com/mtheall/ftpd/blob/master/source/3ds/imgui_ctru.cpp
static void UpdateKeyboard()
{
    static bool closing = false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGuiIO& io = ImGui::GetIO();
    if (closing)  // the last frame gave the field its text: leave it
    {
        ImGui::ClearActiveID();
        closing = false;
        return;
    }
    if (!keyboard_requested || io.MouseDown[0] || g.InputEventsQueue.Size > 0)  // the tap may still be on its way
        return;
    ImGuiInputTextState* state = ImGui::GetInputTextState(ImGui::GetActiveID());
    if (!io.WantTextInput || state == nullptr)
        return;

    // Room for max_length characters of 3 bytes: a cancelled text is not checked, and swkbdInputText() writes its final
    // zero past the end of a shorter buffer
    size_t max_length = state->BufCapacity - 1;
    ImVector<char> text;
    text.resize(max_length * 3 + 1);
    SwkbdState keyboard;
    swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, max_length);
    swkbdSetInitialText(&keyboard, state->GetText());
    swkbdSetFilterCallback(&keyboard, CheckTextLength, &max_length);
    u32 features = SWKBD_DARKEN_TOP_SCREEN | SWKBD_PREDICTIVE_INPUT;
    if (state->Flags & ImGuiInputTextFlags_Multiline)
        features |= SWKBD_MULTILINE;
    swkbdSetFeatures(&keyboard, features);
    if (state->Flags & ImGuiInputTextFlags_Password)
        swkbdSetPasswordMode(&keyboard, SWKBD_PASSWORD_HIDE_DELAY);
    SwkbdButton button = swkbdInputText(&keyboard, text.Data, text.Size);
    if (swkbdGetResult(&keyboard) < 0)
        printf("\x1b[10;1HswkbdInputText: error %d\n", swkbdGetResult(&keyboard));

    if (button == SWKBD_BUTTON_CONFIRM)  // replaces the field's text
    {
        state->ClearText();
        io.AddInputCharactersUTF8(text.Data);
    }
    keyboard_requested = false;
    closing = true;

    do  // what closed the keyboard is not for the demo
    {
        gspWaitForVBlank();
        hidScanInput();
    } while (hidKeysHeld() & (KEY_TOUCH | KEY_START | KEY_A));
}

// The renderer takes both screens as one display: the top one (400x240), and the bottom one centered below it. Dear
// ImGui only knows the bottom one here, so that the popups stay where a finger reaches them: move what it drew.
static void MoveToBottomScreen(ImDrawData* draw_data)
{
    const ImVec2 offset(40.0f, 240.0f);
    for (ImDrawList* draw_list : draw_data->CmdLists)
    {
        for (ImDrawVert& vertex : draw_list->VtxBuffer)
            vertex.pos += offset;
        for (ImDrawCmd& cmd : draw_list->CmdBuffer)
            cmd.ClipRect += ImVec4(offset.x, offset.y, offset.x, offset.y);
    }
    draw_data->DisplaySize = ImVec2(400.0f, 480.0f);
}

int main(int, char**)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    printf("imgui_touch %s, Dear ImGui %s\n\n"
           "D-Pad, A, B: navigate   Circle Pad: scroll\n"
           "START: exit\n", IMGUI_TOUCH_VERSION, IMGUI_VERSION);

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
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigNavSwapGamepadButtons = true;  // A activates, B cancels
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
        ForwardGamepad(ReadStick());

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

        printf("\x1b[7;1HFrame:     %6.2f ms\nDear ImGui:%6.2f ms (CPU)\n", io.DeltaTime * 1000.0f, imgui_ms);

        UpdateKeyboard();
    }

    imgui::citro3d::exit();
    ImGui::DestroyContext();
    C3D_Fini();
    gfxExit();
    return 0;
}

#pragma once
#include <cstdint>

namespace input {

// the console controller's report, analog buttons are 0-255
struct Pad {
    bool connected = false;
    uint16_t buttons = 0;  // dpad up/down/left/right, start, back, left thumb, right thumb
    uint8_t analog[8] = {};  // A B X Y black white left trigger right trigger
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

void Init();  // window thread, before boot; the game code window starts it earlier
uint16_t HeldOnAnyController();  // face buttons as XINPUT_GAMEPAD_A/B/X/Y masks, GameInfo::pad left out
// the controller on that port, then GameInfo::pad
Pad Poll(int port);
void Rumble(int port, uint16_t left, uint16_t right);

// Physical gamepad remapping for the 16 Xbox digital/analog inputs:
//   0..7  = DPad Up, Down, Left, Right, Start, Back, L3, R3
//   8..15 = A, B, X, Y, Black, White, LT, RT
// Values: 0..14 = SDL_GamepadButton (South=0, East=1, West=2, North=3, Back=4, Guide=5, Start=6,
//         L3=7, R3=8, LB=9, RB=10, DUp=11, DDown=12, DLeft=13, DRight=14), 15 = LT axis, 16 = RT axis.
constexpr int kGamepadLT = 15;
constexpr int kGamepadRT = 16;
void SetGamepadMap(const int map[16]);
void GetDefaultGamepadMap(int map[16]);
int PollAnyPhysicalGamepadInput(int port = 0);  // returns 0..16 (skipping Guide=5) or -1
const char* PhysicalGamepadInputName(int code);

}  // namespace input

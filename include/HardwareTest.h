#pragma once
// What only a real PSP can tell: how long it takes to decode, whether the sound
// holds, how smooth the screen is. Needs no account and no Wi-Fi. Results are
// shown and written to hardware-test.json next to the program.
namespace HardwareTest {
void run(bool ask=true);                     // ask: wait for the listener's answer, then for Circle
}

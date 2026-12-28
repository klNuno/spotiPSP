#pragma once
// The buttons as the program reads them, from the other ways the console has
// to press them. The values are those of pspctrl.h and psphprm.h.
namespace Keys {
constexpr unsigned Circle=0x2000,Cross=0x4000,Start=0x8,R=0x200,L=0x100;
// On a console where Circle confirms, as in Japan, the two change places here:
// everything else knows only that Cross confirms.
inline unsigned confirm(unsigned pressed,bool circle){
    if(!circle)return pressed;
    return (pressed&~(Circle|Cross))|(pressed&Circle?Cross:0)|(pressed&Cross?Circle:0);
}
// The remote on the wire of the headphones: play, next, previous, once a press.
inline unsigned remote(unsigned keys,unsigned &before){
    constexpr unsigned Play=0x1,Forward=0x4,Back=0x8,Hold=0x80;
    unsigned now=keys&Hold?0:keys,fresh=now&~before;before=now;
    return (fresh&Play?Start:0)|(fresh&Forward?R:0)|(fresh&Back?L:0);
}
}

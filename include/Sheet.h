#pragma once
#include <cstdint>
// Written by tools/ui/bake.py with assets/ui/icons.t4. Do not edit.
namespace Draw {
enum Icon { Home, HomeOn, Search, Library, Queue, Settings, Cross, Circle, Square, Triangle, KeyL, KeyR, Play, Pause, Next, Previous, Shuffle, Repeat, RepeatOne, Heart, Note, Person, Disc, Device, Pin, Order, Expand, Back, Down, Up, Check, Add, Minus, Mic, PlayBig, PauseBig, NextBig, PreviousBig, ShuffleBig, RepeatBig, RepeatOneBig, HeartLine, HeartSmall, Liked, Unliked, HeartBig, NoteBig, Logo, LogoBig };
struct Cell { uint8_t u,v,w,h; };
constexpr Cell iconCells[]={{17,99,16,16},{34,99,16,16},{51,116,16,16},{85,99,16,16},{0,116,16,16},{68,116,16,16},{148,78,16,16},{131,78,16,16},{102,116,16,16},{119,116,16,16},{51,99,16,16},{68,99,16,16},{221,99,16,16},{187,99,16,16},{136,99,16,16},{238,99,16,16},{85,116,16,16},{17,116,16,16},{34,116,16,16},{233,78,16,16},{153,99,16,16},{204,99,16,16},{182,78,16,16},{165,78,16,16},{179,116,12,12},{170,99,16,16},{216,78,16,16},{97,78,16,16},{199,78,16,16},{136,116,16,16},{114,78,16,16},{80,78,16,16},{119,99,16,16},{102,99,16,16},{150,49,22,22},{127,49,22,22},{54,49,24,24},{79,49,24,24},{42,78,20,20},{0,78,20,20},{21,78,20,20},{0,99,16,16},{166,116,12,12},{104,49,22,22},{173,49,22,22},{94,0,40,40},{135,0,40,40},{217,49,20,20},{0,0,48,48}};
// Full discs: circles, and the corners of rounded rectangles.
struct DiscCell { int radius; Cell cell; };
constexpr DiscCell discCells[]={{2,{215,116,4,4}},{3,{201,116,6,6}},{4,{192,116,8,8}},{6,{153,116,12,12}},{8,{63,78,16,16}},{10,{196,49,20,20}},{12,{29,49,24,24}},{14,{0,49,28,28}},{16,{213,0,32,32}},{18,{176,0,36,36}},{22,{49,0,44,44}}};
constexpr int SheetHeight=256,WhiteU=209,WhiteV=117;
}

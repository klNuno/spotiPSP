#pragma once
#include <cstdint>
// Written by tools/ui/bake.py with assets/ui/icons.t4. Do not edit.
namespace Draw {
enum Icon { Home, HomeOn, Search, Library, Queue, Settings, Cross, Circle, Square, Triangle, KeyL, KeyR, Play, Pause, Next, Previous, Shuffle, Repeat, RepeatOne, Heart, Note, Person, Disc, Device, Pin, Order, Expand, Back, Down, Up, Check, Add, Mic, PlayBig, PauseBig, NextBig, PreviousBig, ShuffleBig, RepeatBig, RepeatOneBig, HeartBig, NoteBig, Logo, LogoBig };
struct Cell { uint8_t u,v,w,h; };
constexpr Cell iconCells[]={{187,78,16,16},{204,78,16,16},{204,95,16,16},{0,95,16,16},{153,95,16,16},{221,95,16,16},{85,78,16,16},{68,78,16,16},{0,112,16,16},{17,112,16,16},{221,78,16,16},{238,78,16,16},{119,95,16,16},{85,95,16,16},{34,95,16,16},{136,95,16,16},{238,95,16,16},{170,95,16,16},{187,95,16,16},{170,78,16,16},{51,95,16,16},{102,95,16,16},{119,78,16,16},{102,78,16,16},{64,112,12,12},{68,95,16,16},{153,78,16,16},{34,78,16,16},{136,78,16,16},{34,112,16,16},{51,78,16,16},{17,78,16,16},{17,95,16,16},{127,49,22,22},{104,49,22,22},{54,49,24,24},{79,49,24,24},{234,49,20,20},{192,49,20,20},{213,49,20,20},{94,0,40,40},{135,0,40,40},{171,49,20,20},{0,0,48,48}};
// Full discs: circles, and the corners of rounded rectangles.
struct DiscCell { int radius; Cell cell; };
constexpr DiscCell discCells[]={{2,{100,112,4,4}},{3,{86,112,6,6}},{4,{77,112,8,8}},{6,{51,112,12,12}},{8,{0,78,16,16}},{10,{150,49,20,20}},{12,{29,49,24,24}},{14,{0,49,28,28}},{16,{213,0,32,32}},{18,{176,0,36,36}},{22,{49,0,44,44}}};
constexpr int SheetHeight=256,WhiteU=94,WhiteV=113;
}

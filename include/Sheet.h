#pragma once
#include <cstdint>
// Written by tools/ui/bake.py with assets/ui/icons.t4. Do not edit.
namespace Draw {
enum Icon { Home, HomeOn, Search, Library, Queue, Settings, Cross, Circle, Square, Triangle, KeyL, KeyR, Play, Pause, Next, Previous, Shuffle, Repeat, RepeatOne, Heart, Note, Person, Disc, Device, Pin, Order, Expand, Back, Down, Up, Check, Add, Minus, Mic, PlayBig, PauseBig, NextBig, PreviousBig, ShuffleBig, RepeatBig, RepeatOneBig, HeartLine, HeartSmall, Liked, Unliked, HeartBig, NoteBig, Logo };
struct Cell { uint8_t u,v,w,h; };
constexpr Cell iconCells[]={{204,70,16,16},{221,70,16,16},{238,87,16,16},{17,87,16,16},{187,87,16,16},{0,104,16,16},{85,70,16,16},{68,70,16,16},{34,104,16,16},{51,104,16,16},{238,70,16,16},{0,87,16,16},{153,87,16,16},{119,87,16,16},{68,87,16,16},{170,87,16,16},{17,104,16,16},{204,87,16,16},{221,87,16,16},{170,70,16,16},{85,87,16,16},{136,87,16,16},{119,70,16,16},{102,70,16,16},{111,104,12,12},{102,87,16,16},{153,70,16,16},{34,70,16,16},{136,70,16,16},{68,104,16,16},{51,70,16,16},{17,70,16,16},{51,87,16,16},{34,87,16,16},{96,45,22,22},{73,45,22,22},{0,45,24,24},{25,45,24,24},{205,45,20,20},{163,45,20,20},{184,45,20,20},{187,70,16,16},{98,104,12,12},{50,45,22,22},{119,45,22,22},{45,0,40,40},{86,0,40,40},{226,45,28,18}};
// Full discs: circles, and the corners of rounded rectangles.
struct DiscCell { int radius; Cell cell; };
constexpr DiscCell discCells[]={{2,{147,104,4,4}},{3,{133,104,6,6}},{4,{124,104,8,8}},{6,{85,104,12,12}},{8,{0,70,16,16}},{10,{142,45,20,20}},{12,{226,0,24,24}},{14,{197,0,28,28}},{16,{164,0,32,32}},{18,{127,0,36,36}},{22,{0,0,44,44}}};
constexpr int SheetHeight=128,WhiteU=141,WhiteV=105;
}

// The loudspeaker's side of the browser version: app/ClockBridge.cpp for web/sound.js to call.
#include "ClockBridge.h"

#include <emscripten/emscripten.h>

#define FOR_JAVASCRIPT extern "C" EMSCRIPTEN_KEEPALIVE

namespace
{
constexpr int largest = 1 << 14;
ClockBridge bridge;
float in[2][largest], out[2][256];
}

FOR_JAVASCRIPT int most()                                           { return largest; }
FOR_JAVASCRIPT float* input (int side)                              { return in[side]; }
FOR_JAVASCRIPT float* output (int side)                             { return out[side]; }

FOR_JAVASCRIPT void setInput (double rate, int block)               { bridge.setInput (rate, block); }
FOR_JAVASCRIPT void setOutput (double rate, int block)              { bridge.setOutput (rate, block, false); }
FOR_JAVASCRIPT void push (int samples, double now)                  { bridge.push (in[0], in[1], samples, now); }
FOR_JAVASCRIPT void pull (int samples, double now)                  { bridge.pull (out[0], out[1], samples, now); }

FOR_JAVASCRIPT double delay()                                       { return bridge.delay(); }
FOR_JAVASCRIPT double drift()                                       { return bridge.drift(); }
FOR_JAVASCRIPT int dropouts()                                       { return bridge.dropouts(); }

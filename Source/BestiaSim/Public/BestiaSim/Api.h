// Makes a symbol visible to the other engine modules. Not BESTIASIM_API from the engine build: that one expands to
// DLLEXPORT, which only engine headers define. Mac and Linux both build with clang.
#pragma once
#define BESTIA_API __attribute__((visibility("default")))

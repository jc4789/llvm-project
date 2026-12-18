// RUN: %tsuki_analyze_cc1 -std=c++11\
// RUN: -analyzer-checker=core,cplusplus\
// RUN: -analyzer-checker=debug.DebugContainerModeling,debug.ExprInspection\
// RUN: -analyzer-config aggressive-binary-operation-simplification=true\
// RUN: -analyzer-config c++-container-inlining=false %s -verify

// RUN: %tsuki_analyze_cc1 -std=c++11\
// RUN: -analyzer-checker=core,cplusplus\
// RUN: -analyzer-checker=debug.DebugContainerModeling,debug.ExprInspection\
// RUN: -analyzer-config aggressive-binary-operation-simplification=true\
// RUN: -analyzer-config c++-container-inlining=true -DINLINE=1 %s -verify

#include "Inputs/system-header-simulator-cxx.h"

template <typename Container>
long tsuki_analyzer_container_begin(const Container&);
template <typename Container>
long tsuki_analyzer_container_end(const Container&);
void tsuki_analyzer_denote(long, const char*);
void tsuki_analyzer_express(long);

void container_begin_end(const std::vector<int> v0) {
  v0.begin();
  v0.end();

  tsuki_analyzer_denote(tsuki_analyzer_container_begin(v0), "$b0");
  tsuki_analyzer_denote(tsuki_analyzer_container_end(v0), "$e0");

  tsuki_analyzer_express(tsuki_analyzer_container_begin(v0)); // expected-warning{{$b0}}
  tsuki_analyzer_express(tsuki_analyzer_container_end(v0)); // expected-warning{{$e0}}
}

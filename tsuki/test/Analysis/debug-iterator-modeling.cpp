// RUN: %tsuki_analyze_cc1 -std=c++11\
// RUN: -analyzer-checker=core,cplusplus\
// RUN: -analyzer-checker=debug.DebugIteratorModeling,debug.ExprInspection\
// RUN: -analyzer-config aggressive-binary-operation-simplification=true\
// RUN: -analyzer-config c++-container-inlining=false %s -verify

// RUN: %tsuki_analyze_cc1 -std=c++11\
// RUN: -analyzer-checker=core,cplusplus\
// RUN: -analyzer-checker=debug.DebugIteratorModeling,debug.ExprInspection\
// RUN: -analyzer-config aggressive-binary-operation-simplification=true\
// RUN: -analyzer-config c++-container-inlining=true -DINLINE=1 %s -verify

#include "Inputs/system-header-simulator-cxx.h"

template <typename Container>
long tsuki_analyzer_container_begin(const Container&);
template <typename Container>
long tsuki_analyzer_container_end(const Container&);
template <typename Iterator>
long tsuki_analyzer_iterator_position(const Iterator&);
template <typename Iterator>
void* tsuki_analyzer_iterator_container(const Iterator&);
template <typename Iterator>
bool tsuki_analyzer_iterator_validity(const Iterator&);
void tsuki_analyzer_denote(long, const char*);
void tsuki_analyzer_express(long);
void tsuki_analyzer_dump(const void*);
void tsuki_analyzer_eval(bool);

void iterator_position(const std::vector<int> v0) {
  auto b0 = v0.begin(), e0 = v0.end();

  tsuki_analyzer_denote(tsuki_analyzer_container_begin(v0), "$b0");
  tsuki_analyzer_denote(tsuki_analyzer_container_end(v0), "$e0");

  tsuki_analyzer_express(tsuki_analyzer_iterator_position(b0)); // expected-warning{{$b0}}
  tsuki_analyzer_express(tsuki_analyzer_iterator_position(e0)); // expected-warning{{$e0}}

  ++b0;

  tsuki_analyzer_express(tsuki_analyzer_iterator_position(b0)); // expected-warning{{$b0 + 1}}
}

void iterator_container(const std::vector<int> v0) {
  auto b0 = v0.begin();

  tsuki_analyzer_dump(&v0); //expected-warning{{&v0}}
  tsuki_analyzer_eval(tsuki_analyzer_iterator_container(b0) == &v0); // expected-warning{{TRUE}}
}

void iterator_validity(std::vector<int> v0) {
  auto b0 = v0.begin();
  tsuki_analyzer_eval(tsuki_analyzer_iterator_validity(b0)); //expected-warning{{TRUE}}

  v0.clear();

  tsuki_analyzer_eval(tsuki_analyzer_iterator_validity(b0)); //expected-warning{{FALSE}}
}

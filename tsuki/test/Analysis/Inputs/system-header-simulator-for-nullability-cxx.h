#pragma tsuki system_header

struct S {
  ~S(){}
};

void foo() {
  S s;
}

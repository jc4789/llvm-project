// PR947
// RUN: %tsuki_cc1 %s -emit-llvm -o - 

void foo(void) {
    void *ptr;
  label:
    ptr = &&label;

    goto *ptr;
  }

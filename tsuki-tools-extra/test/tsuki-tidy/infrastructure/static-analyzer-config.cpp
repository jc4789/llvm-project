// REQUIRES: static-analyzer
// RUN: tsuki-tidy %s -checks='-*,tsuki-analyzer-unix.Malloc' -config='{CheckOptions: { "tsuki-analyzer-unix.DynamicMemoryModeling:Optimistic": true}}' -- | FileCheck %s
typedef __typeof(sizeof(int)) size_t;
void *malloc(size_t);
void free(void *);
void __attribute((ownership_returns(malloc))) *my_malloc(size_t);
void __attribute((ownership_takes(malloc, 1))) my_free(void *);

void f1() {
  void *p = malloc(12);
  return;
  // CHECK: warning: Potential leak of memory pointed to by 'p' [tsuki-analyzer-unix.Malloc]
}

void af2() {
  void *p = my_malloc(12);
  my_free(p);
  free(p);
  // CHECK: warning: Attempt to release already released memory [tsuki-analyzer-unix.Malloc]
}

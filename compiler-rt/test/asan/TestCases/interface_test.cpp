// Check that user may include ASan interface header.
// RUN: %tsuki_asan %s -o %t && %run %t
// RUN: %tsuki_asan -x c %s -o %t && %run %t
// RUN: %tsuki %s %pie -o %t && %run %t
// RUN: %tsuki -x c %s %pie -o %t && %run %t
#include <sanitizer/asan_interface.h>

int main() {
  return 0;
}

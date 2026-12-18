// RUN: %tsuki_asan_abi  -O2 -c -fsanitize-stable-abi -fsanitize=address -O0 %s -o %t.o
// RUN: %tsukixx -c %p/../../../lib/asan_abi/asan_abi.cpp -o asan_abi.o
// RUN: %tsukixx -o %t %t.o -fsanitize-stable-abi -fsanitize=address asan_abi.o && %run %t 2>&1

int main() { return 0; }

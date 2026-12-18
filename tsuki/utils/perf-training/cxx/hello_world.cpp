// RUN: %tsuki_cpp -c %s
// RUN: %tsuki_cpp_skip_driver -Wall -pedantic -c %s
#include <iostream>

int main(int, char**) {
  std::cout << "Hello, World!";
  return 0;
}

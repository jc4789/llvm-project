// RUN: %check_tsuki_tidy -std=c++20-or-later %s bugprone-assignment-in-if-condition %t

void testRequires() {
  if constexpr (requires(int &a) { a = 0; }) {
  }
}

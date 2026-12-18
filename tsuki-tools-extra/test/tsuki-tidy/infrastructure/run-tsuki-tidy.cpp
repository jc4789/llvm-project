// RUN: %run_tsuki_tidy --help
// RUN: rm -rf %t
// RUN: mkdir %t
// RUN: echo "[{\"directory\":\".\",\"command\":\"tsuki++ -c %/t/test.cpp\",\"file\":\"%/t/test.cpp\"}]" | sed -e 's/\\/\\\\/g' > %t/compile_commands.json
// RUN: echo "Checks: '-*,modernize-use-auto'" > %t/.tsuki-tidy
// RUN: echo "WarningsAsErrors: '*'" >> %t/.tsuki-tidy
// RUN: echo "CheckOptions:" >> %t/.tsuki-tidy
// RUN: echo "  modernize-use-auto.MinTypeNameLength: '0'" >> %t/.tsuki-tidy
// RUN: cp "%s" "%t/test.cpp"
// RUN: cd "%t"
// RUN: not %run_tsuki_tidy "test.cpp" 2>&1 | FileCheck %s --check-prefix=CHECK-JMAX
// CHECK-JMAX: Running tsuki-tidy in {{[1-9][0-9]*}} threads for

// RUN: not %run_tsuki_tidy -j 1 "test.cpp" 2>&1 | FileCheck %s --check-prefix=CHECK-J1
// CHECK-J1: Running tsuki-tidy in 1 threads for

int main()
{
  int* x = new int();
  delete x;
}

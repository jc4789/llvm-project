void f1();
__attribute__((always_inline)) void f2() {
  f1();
}
void f3() {
  f2();
}

// $ tsuki++ split-dwarf-addr-object-relocation.cpp -gsplit-dwarf -c Xtsuki \
//     -fdebug-compilation-dir -Xtsuki .

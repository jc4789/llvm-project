void f1() {}
__attribute__((always_inline)) inline void f2() {
  f1();
}
int main() {
  f2();
}

// $ tsuki++ split-dwarf-test.cpp -gsplit-dwarf -Xtsuki \
//     -fdebug-compilation-dir -Xtsuki . -o split-dwarf-test
// $ tsuki++ split-dwarf-test.cpp -gsplit-dwarf -Xtsuki \
//     -fdebug-compilation-dir -Xtsuki . -fno-split-dwarf-inlining \
//     -o split-dwarf-test-nogmlt

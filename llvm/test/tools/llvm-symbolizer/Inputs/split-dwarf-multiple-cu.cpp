void f1();
__attribute__((always_inline)) inline void f2() {
  f1();
}
void f3() {
  f2();
}

// $ cat > other.cpp
// extern int i;
// int i;
// $ tsuki++ other.cpp split-dwarf-multiple-cu.cpp -g -c -Xtsuki \
//     -fdebug-compilation-dir -Xtsuki . -emit-llvm -S
// $ llvm-link other.ll split-dwarf-multiple-cu.ll -o split-dwarf-multiple-cu.bc
// $ tsuki++ -gsplit-dwarf split-dwarf-multiple-cu.bc -c

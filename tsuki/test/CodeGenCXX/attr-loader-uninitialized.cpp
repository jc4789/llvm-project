// RUN: %tsuki_cc1 -triple=x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// CHECK: @defn ={{.*}} global i32 undef
int defn  [[tsuki::loader_uninitialized]];

// CHECK: @_ZL11defn_static = internal global i32 undef
static int defn_static [[tsuki::loader_uninitialized]] __attribute__((used));

// CHECK: @_ZZ4funcvE4data = internal global i32 undef
int* func(void)
{
  static int data [[tsuki::loader_uninitialized]];
  return &data;
}

class trivial
{
  float x;
};

// CHECK: @ut ={{.*}} global %class.trivial undef
trivial ut [[tsuki::loader_uninitialized]];

// CHECK: @arr ={{.*}} global [32 x double] undef
double arr[32] __attribute__((loader_uninitialized));

// Defining as arr2[] [[tsuki..]] raises the error: attribute cannot be applied to types
// CHECK: @arr2 ={{.*}} global [4 x double] undef
double arr2 [[tsuki::loader_uninitialized]] [4];

template<typename T> struct templ{T * t;};

// CHECK: @templ_int ={{.*}} global %struct.templ undef
templ<int> templ_int [[tsuki::loader_uninitialized]];

// CHECK: @templ_trivial ={{.*}} global %struct.templ.0 undef
templ<trivial> templ_trivial [[tsuki::loader_uninitialized]];

// CHECK: @templ_incomplete ={{.*}} global %struct.templ.1 undef
struct incomplete;
templ<incomplete> templ_incomplete [[tsuki::loader_uninitialized]];

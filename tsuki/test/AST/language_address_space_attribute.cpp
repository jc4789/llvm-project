// Test without serialization:
// RUN: %tsuki_cc1 %s -ast-dump | FileCheck %s
//
// Test with serialization:
// RUN: %tsuki_cc1 -emit-pch -o %t %s
// RUN: %tsuki_cc1 -x c++ -include-pch %t -ast-dump-all /dev/null \
// RUN: | sed -e "s/ <undeserialized declarations>//" -e "s/ imported//" \
// RUN: | FileCheck %s

// Verify that the language address space attribute is
// understood correctly by tsuki.

void langas() {
  // CHECK: VarDecl {{.*}} x_global '__global int *'
  __attribute__((opencl_global)) int *x_global;

  // CHECK: VarDecl {{.*}} y_global '__global int *'
  int [[tsuki::opencl_global]] *y_global;

  // CHECK: VarDecl {{.*}} z_global '__global int *'
  [[tsuki::opencl_global]] int *z_global;

  // CHECK: VarDecl {{.*}} x_global_device '__global_device int *'
  __attribute__((opencl_global_device)) int *x_global_device;

  // CHECK: VarDecl {{.*}} y_global_device '__global_device int *'
  int [[tsuki::opencl_global_device]] *y_global_device;

  // CHECK: VarDecl {{.*}} z_global_device '__global_device int *'
  [[tsuki::opencl_global_device]] int *z_global_device;

  // CHECK: VarDecl {{.*}} x_global_host '__global_host int *'
  __attribute__((opencl_global_host)) int *x_global_host;

  // CHECK: VarDecl {{.*}} y_global_host '__global_host int *'
  int [[tsuki::opencl_global_host]] *y_global_host;

  // CHECK: VarDecl {{.*}} z_global_host '__global_host int *'
  [[tsuki::opencl_global_host]] int *z_global_host;

  // CHECK: VarDecl {{.*}} x_local '__local int *'
  __attribute__((opencl_local)) int *x_local;

  // CHECK: VarDecl {{.*}} y_local '__local int *'
  int [[tsuki::opencl_local]] *y_local;

  // CHECK: VarDecl {{.*}} z_local '__local int *'
  [[tsuki::opencl_local]] int *z_local;

  // CHECK: VarDecl {{.*}} x_constant '__constant int *'
  __attribute__((opencl_constant)) int *x_constant;

  // CHECK: VarDecl {{.*}} y_constant '__constant int *'
  int [[tsuki::opencl_constant]] *y_constant;

  // CHECK: VarDecl {{.*}} z_constant '__constant int *'
  [[tsuki::opencl_constant]] int *z_constant;

  // CHECK: VarDecl {{.*}} x_private '__private int *'
  __attribute__((opencl_private)) int *x_private;

  // CHECK: VarDecl {{.*}} y_private '__private int *'
  int [[tsuki::opencl_private]] *y_private;

  // CHECK: VarDecl {{.*}} z_private '__private int *'
  [[tsuki::opencl_private]] int *z_private;

  // CHECK: VarDecl {{.*}} x_generic '__generic int *'
  __attribute__((opencl_generic)) int *x_generic;

  // CHECK: VarDecl {{.*}} y_generic '__generic int *'
  int [[tsuki::opencl_generic]] *y_generic;

  // CHECK: VarDecl {{.*}} z_generic '__generic int *'
  [[tsuki::opencl_generic]] int *z_generic;
}

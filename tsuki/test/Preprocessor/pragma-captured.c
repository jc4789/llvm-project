// RUN: %tsuki_cc1 -E %s | FileCheck %s

// Test pragma tsuki __debug captured, for Captured Statements

void test1()
{
  #pragma tsuki __debug captured
  {
  }
// CHECK: void test1()
// CHECK: {
// CHECK: #pragma tsuki __debug captured
}

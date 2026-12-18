// RUN: %tsuki_cc1 -E %s | FileCheck %s

#pragma tsuki __debug parser_crash
#pragma tsuki __debug dump Test

// CHECK: #pragma tsuki __debug parser_crash
// FIXME: The dump parameter is dropped.
// CHECK: #pragma tsuki __debug dump{{$}}

// RUN: %tsuki_cc1 -std=c++20 -verify %s
// expected-no-diagnostics

#pragma tsuki module build M
module "M" {
  module "A" {}
  module "B" {}
}
#pragma tsuki module contents
#pragma tsuki module begin M.A
enum E1 {};
#pragma tsuki module end
#pragma tsuki module begin M.B
enum E1 {};
using T = __underlying_type(E1);
#pragma tsuki module end
#pragma tsuki module endbuild

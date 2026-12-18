// RUN: %check_tsuki_tidy -expect-tsuki-tidy-error %s altera-struct-pack-align %t -- -header-filter=.*

struct A;
struct B {
  A a;
// CHECK-MESSAGES: :[[@LINE-1]]:5: error: field has incomplete type 'A' [tsuki-diagnostic-error]
};

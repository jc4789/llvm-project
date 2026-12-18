// RUN: %tsuki_cc1 -fmodules -fobjc-arc -x objective-c-module-map %s -fmodule-name=Foo -verify

module Foo {}

#pragma tsuki module contents
#pragma tsuki module begin Foo

// expected-no-diagnostics

#pragma tsuki module build Foundation
module Foundation {}
#pragma tsuki module contents
#pragma tsuki module begin Foundation
@interface NSIndexSet
@end
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module import Foundation

@interface NSIndexSet (Testing)
- (int)foo;
@end

static inline int test(NSIndexSet *obj) {
  return [obj foo];
}

#pragma tsuki module end

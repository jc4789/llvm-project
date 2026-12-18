#pragma tsuki assume_nonnull start // expected-error{{expected 'begin' or 'end'}}

#pragma tsuki assume_nonnull begin // expected-note{{#pragma entered here}}

#include "nullability-pragmas-3.h" // expected-error{{cannot #include files inside '#pragma tsuki assume_nonnull'}}

#pragma tsuki assume_nonnull begin // expected-note{{#pragma entered here}}
#pragma tsuki assume_nonnull begin // expected-error{{already inside '#pragma tsuki assume_nonnull'}}
#pragma tsuki assume_nonnull end

#pragma tsuki assume_nonnull begin // expected-error{{'#pragma tsuki assume_nonnull' was not ended within this file}}


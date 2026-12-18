// RUN: %tsuki_cc1 -fsyntax-only -std=c99 -Wno-nullability-declspec -pedantic %s -verify

_Nonnull int *ptr; // expected-warning{{type nullability specifier '_Nonnull' is a Tsuki extension}}

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wnullability-extension"
_Nonnull int *ptr2; // no-warning
#pragma tsuki diagnostic pop

#if !__has_feature(nullability)
#  error Nullability should always be supported
#endif

#if !__has_feature(nullability_on_arrays)
#  error Nullability on array parameters should always be supported
#endif

#if !__has_extension(nullability)
#  error Nullability should always be supported as an extension
#endif

#if !__has_extension(nullability_on_arrays)
#  error Nullability on array parameters should always be supported as an extension
#endif

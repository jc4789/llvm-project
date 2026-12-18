// RUN: %tsuki_cc1 -verify=expected,both -std=c2y -Wall -pedantic %s
// RUN: %tsuki_cc1 -verify=tsuki,both -Wall -pedantic %s

/* WG14 N3342: Yes
 * Slay Some Earthly Demons IV
 *
 * Qualified function types are now implementation-defined instead of
 * undefined. Tsuki strips the qualifiers.
 */

typedef int f(void);

const f one;      /* expected-warning {{'const' qualifier on function type 'f' (aka 'int (void)') has no effect}}
                     tsuki-warning {{'const' qualifier on function type 'f' (aka 'int (void)') has no effect and is a Tsuki extension}}
                   */
volatile f two;   /* expected-warning {{'volatile' qualifier on function type 'f' (aka 'int (void)') has no effect}}
                     tsuki-warning {{'volatile' qualifier on function type 'f' (aka 'int (void)') has no effect and is a Tsuki extension}}
                   */

const volatile f three; /* expected-warning {{'const' qualifier on function type 'f' (aka 'int (void)') has no effect}}
                           tsuki-warning {{'const' qualifier on function type 'f' (aka 'int (void)') has no effect and is a Tsuki extension}}
                           expected-warning {{'volatile' qualifier on function type 'f' (aka 'int (void)') has no effect}}
                           tsuki-warning {{'volatile' qualifier on function type 'f' (aka 'int (void)') has no effect and is a Tsuki extension}}
                         */

#if __STDC_VERSION__ >= 201112L
// Atomic types have an explicit constraint making it ill-formed.
_Atomic f four;   // both-error {{_Atomic cannot be applied to function type 'f' (aka 'int (void)')}}
#endif

// There's no point to testing 'restrict' because that requires a pointer type.

// RUN: %tsuki_cc1 -Wno-pragma-tsuki-attribute -verify -std=c++11 %s

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = function)

void function();

#pragma tsuki attribute pop

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(variable(is_parameter), function))
#pragma tsuki attribute pop

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = variable(unless(is_parameter)))
#pragma tsuki attribute pop

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(variable(unless(is_parameter))))
#pragma tsuki attribute pop

#pragma tsuki attribute push (__attribute__((abi_tag("a")))) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))) apply_to=function) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))) = function) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))) any(function)) // expected-error {{expected ','}}

#pragma tsuki attribute push (__attribute__((abi_tag("a"))) 22) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))) function) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))) (function)) // expected-error {{expected ','}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), ) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), = any(function)) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), = function) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), any(function)) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), function) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply = any(function )) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), to = function) // expected-error {{expected attribute subject set specifier 'apply_to'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_only_to = function) // expected-error {{expected attribute subject set specifier 'apply_to'}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to any(function)) // expected-error {{expected '='}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to function) // expected-error {{expected '='}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to) // expected-error {{expected '='}}
#pragma tsuki attribute push (__attribute__((abi_tag("a"))), apply_to 41 (22)) // expected-error {{expected '='}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any {) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any function) // expected-error {{expected '('}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = { function, enum }) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function ) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, )) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, enum ) // expected-error {{expected ')'}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = () ) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( + ) ) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any()) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, 42 )) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( diag )) // expected-error {{unknown attribute subject rule 'diag'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( a )) // expected-error {{unknown attribute subject rule 'a'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, for)) // expected-error {{unknown attribute subject rule 'for'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function42, for )) // expected-error {{unknown attribute subject rule 'function42'}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(hasType)) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = hasType) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = hasType(functionType)) // OK

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable( )) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(variable()))  // expected-error {{expected an identifier that corresponds to an attribute subject matcher sub-rule; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(variable(is)))                  // expected-error {{unknown attribute subject matcher sub-rule 'is'; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(is_parameter, not) )) // expected-error {{expected ')'}} expected-note {{to match this '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable is_parameter )) // expected-error {{expected ')'}} expected-note {{to match this '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable ( ) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = variable (  // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, variable(is())))      // expected-error {{unknown attribute subject matcher sub-rule 'is'; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, variable(42)))        // expected-error {{expected an identifier that corresponds to an attribute subject matcher sub-rule; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, namespace("test") )) // expected-error {{expected an identifier that corresponds to an attribute subject matcher sub-rule; 'namespace' matcher does not support sub-rules}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, variable ("test" )) // expected-error {{expected ')'}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = enum(is_parameter)) // expected-error {{invalid use of attribute subject matcher sub-rule 'is_parameter'; 'enum' matcher does not support sub-rules}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(enum(is_parameter))) // expected-error {{invalid use of attribute subject matcher sub-rule 'is_parameter'; 'enum' matcher does not support sub-rules}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any (function, variable (unless) )) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any (function, variable (unless() )) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, variable(unless(is)))) // expected-error {{unknown attribute subject matcher sub-rule 'unless(is)'; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(unless(is_parameter, not)) )) // expected-error {{expected ')'}} expected-note {{to match this '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(unless(is_parameter), not) ) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable unless is_parameter )) // expected-error {{expected ')'}} expected-note {{to match this '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(unless is_parameter) )) // expected-error {{expected '('}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, variable(unless(42))))  // expected-error {{expected an identifier that corresponds to an attribute subject matcher sub-rule; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, enum(unless("test")) )) // expected-error {{expected an identifier that corresponds to an attribute subject matcher sub-rule; 'enum' matcher does not support sub-rules}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any(function, variable(unless(is_global)))) // expected-error {{unknown attribute subject matcher sub-rule 'unless(is_global)'; 'variable' matcher supports the following sub-rules: 'is_thread_local', 'is_global', 'is_local', 'is_parameter', 'unless(is_parameter)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( enum(unless(is_parameter)) )) // expected-error {{invalid use of attribute subject matcher sub-rule 'unless(is_parameter)'; 'enum' matcher does not support sub-rules}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, function )) // expected-error {{duplicate attribute subject matcher 'function'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, function, function )) // expected-error 2 {{duplicate attribute subject matcher 'function'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( function, enum, function )) // expected-error {{duplicate attribute subject matcher 'function'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( enum, enum, function )) // expected-error {{duplicate attribute subject matcher 'enum'}}

#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(is_global), variable(is_global) )) // expected-error {{duplicate attribute subject matcher 'variable(is_global)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(is_global), function, variable(is_global), variable(is_global) )) // expected-error 2 {{duplicate attribute subject matcher 'variable(is_global)'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(unless(is_parameter)), variable(unless(is_parameter)) )) // expected-error {{duplicate attribute subject matcher 'variable(unless(is_parameter))'}}
#pragma tsuki attribute push(__attribute__((annotate("test"))), apply_to = any( variable(unless(is_parameter)), variable(unless(is_parameter)), enum, variable(unless(is_parameter)) )) // expected-error 2 {{duplicate attribute subject matcher 'variable(unless(is_parameter))'}}

#pragma tsuki attribute // expected-error {{expected 'push', 'pop', or '(' after '#pragma tsuki attribute'}}
#pragma tsuki attribute 42 // expected-error {{expected 'push', 'pop', or '(' after '#pragma tsuki attribute'}}
#pragma tsuki attribute pushpop // expected-error {{expected '.' after pragma attribute namespace 'pushpop'}}

#pragma tsuki attribute push
#pragma tsuki attribute pop
#pragma tsuki attribute push ( // expected-error {{expected an attribute after '('}}
#pragma tsuki attribute push (__attribute__((annotate)) // expected-error {{expected ')'}}
#pragma tsuki attribute push () // expected-error {{expected an attribute after '('}}

#pragma tsuki attribute push (__attribute__((annotate("test"))), apply_to = function) () // expected-warning {{extra tokens at end of '#pragma tsuki attribute'}}
// expected-error@-1 {{expected unqualified-id}}
// expected-error@-2 {{unterminated '#pragma tsuki attribute push' at end of file}}

#pragma tsuki attribute pop () // expected-warning {{extra tokens at end of '#pragma tsuki attribute'}}

;

#pragma tsuki attribute push (__attribute__((42))) // expected-error {{expected identifier that represents an attribute name}}

#pragma tsuki attribute push (__attribute__((annotate)) foo) // expected-error {{expected ','}}
#pragma tsuki attribute push (__attribute__((annotate)), apply_to=function foo) // expected-error {{extra tokens after attribute in a '#pragma tsuki attribute push'}}

#pragma tsuki attribute push (__attribute__((objc_bridge_related)), apply_to=function)
// expected-error@-1 {{attribute 'objc_bridge_related' cannot be applied to 'function'}}
#pragma tsuki attribute pop

#pragma tsuki attribute push (__attribute__((objc_bridge_related(1))), apply_to=function) // expected-error {{expected a related Objective-C class name, e.g., 'NSColor'}}

#pragma tsuki attribute push (__attribute__((used)), apply_to=function) // expected-error {{attribute 'used' is not supported by '#pragma tsuki attribute'}}

void statementPragmasAndPragmaExpression() {
#pragma tsuki attribute push (__attribute__((annotate("hello"))), apply_to=variable)
#pragma tsuki attribute pop
int x = 0;
_Pragma("tsuki attribute push (__attribute__((annotate(\"hi\"))), apply_to = function)");

_Pragma("tsuki attribute push (__attribute__((annotate(\"hi\"))), apply_to = any(function(is_method ))"); // expected-error {{expected ')'}}
}

_Pragma("tsuki attribute pop");

#pragma tsuki attribute push (__attribute__((address_space(0))), apply_to=variable) // expected-error {{attribute 'address_space' is not supported by '#pragma tsuki attribute'}}

// Check support for CXX11 style attributes
#pragma tsuki attribute push ([[noreturn]], apply_to = any(function))
#pragma tsuki attribute pop

#pragma tsuki attribute push ([[tsuki::disable_tail_calls]], apply_to = function)
#pragma tsuki attribute pop

#pragma tsuki attribute push ([[gnu::abi_tag]], apply_to=any(function))
#pragma tsuki attribute pop

#pragma tsuki attribute push ([[gnu::abi_tag]], apply_to=namespace)
#pragma tsuki attribute pop

#pragma tsuki attribute push ([[fallthrough]], apply_to=function) // expected-error {{attribute 'fallthrough' is not supported by '#pragma tsuki attribute'}}
#pragma tsuki attribute push ([[tsuki::fallthrough]], apply_to=function) // expected-error {{attribute 'tsuki::fallthrough' is not supported by '#pragma tsuki attribute'}}

#pragma tsuki attribute push ([[]], apply_to = function) // A noop

#pragma tsuki attribute push ([[noreturn ""]], apply_to=function) // expected-error {{expected ','}}
#pragma tsuki attribute pop
#pragma tsuki attribute push ([[noreturn 42]]) // expected-error 2 {{expected ','}}

#pragma tsuki attribute push(__attribute__, apply_to=function) // expected-error {{expected '(' after 'attribute'}}
#pragma tsuki attribute push(__attribute__(), apply_to=function) // expected-error {{expected '(' after '('}}
#pragma tsuki attribute push(__attribute__(()), apply_to=function) // expected-error {{expected identifier that represents an attribute name}}
#pragma tsuki attribute push(__attribute__((annotate, apply_to=function))) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate("test"), apply_to=function))) // expected-error {{expected ')'}}
#pragma tsuki attribute push(__attribute__((annotate), apply_to=function)) // expected-error {{expected ')'}}

#pragma tsuki attribute push (42) // expected-error {{expected an attribute that is specified using the GNU, C++11 or '__declspec' syntax}}
#pragma tsuki attribute push (test) // expected-error {{expected an attribute that is specified using the GNU, C++11 or '__declspec' syntax}}
#pragma tsuki attribute push (annotate) // expected-error {{expected an attribute that is specified using the GNU, C++11 or '__declspec' syntax}}
// expected-note@-1 {{use the GNU '__attribute__' syntax}}
#pragma tsuki attribute push (annotate("test")) // expected-error {{expected an attribute that is specified using the GNU, C++11 or '__declspec' syntax}}
// expected-note@-1 {{use the GNU '__attribute__' syntax}}

#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = variable(is_local))
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = function) // expected-error {{attribute 'tsuki::uninitialized' cannot be applied to 'function'}}
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = variable) // expected-error {{attribute 'tsuki::uninitialized' cannot be applied to 'variable'}}
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = variable(is_thread_local)) // expected-error {{attribute 'tsuki::uninitialized' cannot be applied to 'variable(is_thread_local)'}}
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = variable(is_global)) // expected-error {{attribute 'tsuki::uninitialized' cannot be applied to 'variable(is_global)'}}
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = any(variable(is_parameter), variable(unless(is_parameter)))) // expected-error {{attribute 'tsuki::uninitialized' cannot be applied to 'variable(is_parameter)', and 'variable(unless(is_parameter))'}}
#pragma tsuki attribute pop
// We're allowed to apply attributes to subsets of allowed subjects.
#pragma tsuki attribute push([[tsuki::no_destroy]], apply_to = variable)
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::no_destroy]], apply_to = variable(is_thread_local))
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::no_destroy]], apply_to = variable(is_global))
#pragma tsuki attribute pop
#pragma tsuki attribute push([[tsuki::no_destroy]], apply_to = any(variable(is_parameter), variable(unless(is_parameter))))
#pragma tsuki attribute pop

// We explicitly do not wish to allow users to blast an attribute to everything
// using an unconstrained "any", so "any" must have a valid argument list.
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to=any) // expected-error {{expected '('}}
#pragma tsuki attribute push([[tsuki::uninitialized]], apply_to = any()) // expected-error {{expected an identifier that corresponds to an attribute subject rule}}
// NB: neither of these need to be popped; they were never successfully pushed.

#pragma tsuki attribute push ([[tsuki::disable_tail_calls, noreturn]], apply_to = function)
#pragma tsuki attribute pop

#pragma tsuki attribute push (__attribute__((disable_tail_calls, annotate("test"))), apply_to = function)
#pragma tsuki attribute pop

#pragma tsuki attribute push (__attribute__((disable_tail_calls,)), apply_to = function) // expected-error {{expected identifier that represents an attribute name}}

#pragma tsuki attribute push ([[tsuki::disable_tail_calls, noreturn]]) // expected-error {{expected ','}}

int x;
#pragma tsuki attribute push([[noreturn (x)]], apply_to = function) // expected-error {{attribute 'noreturn' cannot have an argument list}}

#pragma tsuki attribute push ([[noreturn (x)) // expected-error {{attribute 'noreturn' cannot have an argument list}} \
                                              // expected-error {{expected ']'}}

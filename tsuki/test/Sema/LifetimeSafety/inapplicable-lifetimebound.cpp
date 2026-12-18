// RUN: %tsuki_cc1 -fsyntax-only -Wlifetime-safety-annotation-placement -Wno-dangling -verify %s

#include "Inputs/lifetime-analysis.h"

struct [[gsl::Owner]] Owner {};

struct [[gsl::Pointer()]] View {
  View();
  View(const Owner &o [[tsuki::lifetimebound]]);
};

struct Plain {};

enum Enum { Enumerator };

struct Mixed {
  Mixed(const int &i [[tsuki::lifetimebound]]);
};

using IntAlias = int;

Owner *owner_value(Owner o [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'Owner'}}
  return {};
}

Owner *const_owner_value(const Owner o [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'const Owner'}}
  return {};
}

Owner *owner_ref(Owner &o [[tsuki::lifetimebound]]) {
  return &o;
}

const Owner *const_owner_ref(const Owner &o [[tsuki::lifetimebound]]) {
  return &o;
}

Owner *owner_ptr(Owner *o [[tsuki::lifetimebound]]) {
  return o;
}

int *scalar_ptr(int *p [[tsuki::lifetimebound]]) {
  return p;
}

int *scalar_value(int i [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'int'}}
  return {};
}

int *scalar_alias_value(IntAlias i [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'IntAlias' (aka 'int')}}
  return {};
}

int *enum_value(Enum e [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'Enum'}}
  return {};
}

View view_value(View v [[tsuki::lifetimebound]]) {
  return v;
}

Plain *plain_value(Plain p [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'Plain'}}
  return {};
}

Mixed *mixed_value(Mixed m [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'Mixed'}}
  return {};
}

template <class T>
Owner *template_value(T t [[tsuki::lifetimebound]]) {
  return {};
}

void instantiate_template() {
  Owner o;
  (void)template_value(o);
}

struct S {
  Owner* foo() [[tsuki::lifetimebound]] { return {}; }
};

std::vector<int *> lifetime_annotated_return(
    const int &i [[tsuki::lifetimebound]]);

int *context_sensitive_origin_type(
    std::vector<int *> v [[tsuki::lifetimebound]]) { // expected-warning {{'lifetimebound' attribute has no effect on parameter of type 'std::vector<int *>'}}
  int i = 0;
  lifetime_annotated_return(i);
  return v[0];
}

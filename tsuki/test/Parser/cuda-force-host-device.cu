// RUN: %tsuki_cc1 -fsyntax-only -verify %s

// Check the force_cuda_host_device pragma.

#pragma tsuki force_cuda_host_device begin
void f();
#pragma tsuki force_cuda_host_device begin
void g();
#pragma tsuki force_cuda_host_device end
void h();
#pragma tsuki force_cuda_host_device end

void i(); // expected-note {{not viable}}

void host() {
  f();
  g();
  h();
  i();
}

__attribute__((device)) void device() {
  f();
  g();
  h();
  i(); // expected-error {{no matching function}}
}

#pragma tsuki force_cuda_host_device foo
// expected-warning@-1 {{incorrect use of #pragma tsuki force_cuda_host_device begin|end}}

#pragma tsuki force_cuda_host_device
// expected-warning@-1 {{incorrect use of #pragma tsuki force_cuda_host_device begin|end}}

#pragma tsuki force_cuda_host_device begin foo
// expected-warning@-1 {{incorrect use of #pragma tsuki force_cuda_host_device begin|end}}

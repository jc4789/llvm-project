// RUN: %tsuki_cc1 -verify %s

void test1(void)
{
  #pragma tsuki __debug captured x // expected-warning {{extra tokens at end of #pragma tsuki __debug captured directive}}
  {
  }
}

void test2(void)
{
  #pragma tsuki __debug captured
  int x; // expected-error {{expected '{'}}
}

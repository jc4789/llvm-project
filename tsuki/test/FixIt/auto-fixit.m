/* RUN: cp %s %t
   RUN: %tsuki_cc1 -x objective-c -fixit %t
   RUN: %tsuki_cc1 -x objective-c -Werror %t
 */

int main(void) {
  auto int i = 0;
  return i;
}

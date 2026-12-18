// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s

typedef typeof(sizeof(int)) size_t;
size_t tsuki_analyzer_getExtent(const void *p);
void tsuki_analyzer_dump(size_t n);

extern const unsigned char extern_redecl[];
const unsigned char extern_redecl[] = { 1,2,3,4 };
const unsigned char tentative_redecl[];
const unsigned char tentative_redecl[] = { 1,2,3,4 };

const unsigned char direct_decl[] = { 1,2,3,4 };

void test_redeclaration_extent(void) {
  tsuki_analyzer_dump(tsuki_analyzer_getExtent(direct_decl));      // expected-warning {{4 S64b}}
  tsuki_analyzer_dump(tsuki_analyzer_getExtent(extern_redecl));    // expected-warning {{4 S64b}}
  tsuki_analyzer_dump(tsuki_analyzer_getExtent(tentative_redecl)); // expected-warning {{4 S64b}}
}

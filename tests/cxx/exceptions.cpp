extern "C" int printf(const char *, ...);
struct A { int n; A(int n) : n(n) { printf("A%d\n", n); } ~A() { printf("~A%d\n", n); } };
struct E { virtual ~E() {} virtual int code() const { return 1; } }; struct F : E { int c; F(int c) : c(c) {} int code() const override { return c; } };
int f(int k) { A a(k); if (k == 1) throw 42; if (k == 2) throw F(7); if (k == 3) throw "str"; if (k == 4) throw 2.5; return k; }
int g(int k) { A b(k + 100); try { return f(k) + 1; } catch (int x) { printf("int %d\n", x); return -1; } catch (const char *s) { printf("%s\n", s); throw; } }
struct M { A x, y; M() : x(50), y(51) { throw 9; } };
void h() noexcept(false) { M m; }
int main() {
  for (int i = 0; i < 5; i++) {
    try { printf("g=%d\n", g(i)); } catch (const E &e) { printf("E %d\n", e.code()); } catch (const char *) { printf("again\n"); } catch (...) { printf("other\n"); }
  }
  try { h(); } catch (int i) { printf("h %d\n", i); }
  try { A arr[3] = {1, 2, 3}; f(2); } catch (F &f) { printf("F %d\n", f.c); }
  try { try { throw 1; } catch (int) { A z(77); throw 2L; } } catch (long l) { printf("long %ld\n", l); }
  int n = 0; for (int i = 0; i < 1000; i++) try { if (i % 3 == 0) throw i; n += i; } catch (int j) { n -= j; } printf("%d\n", n);
}

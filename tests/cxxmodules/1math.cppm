module;
#include <vector>
#include <cstdio>
#define SQ(x) ((x) * (x))
export module math;
import <string>;
int hidden(int x) { return SQ(x); }
export int twice(int x) { return hidden(x) + x; }
export template <class T> T add(T a, T b) { return a + b; }
export namespace geo { struct Point { int x, y; int sum() const { return x + y; } virtual ~Point(); virtual int area(); }; inline int k = 3; }
geo::Point::~Point() {} int geo::Point::area() { return x * y; }
export { enum Color { red, green = 5 }; constexpr int size = 7; extern int counter; }
int counter = hidden(4);
template <class T> int helper(T) { return 100; }
export int f(int); int f(char) { return -1; } int f(int) { return 11; }
struct Secret { int s = 9; }; export Secret reveal() { return {}; } export using Alias = Secret;
export std::string name() { return "math"; }
struct Init { Init() { printf("math init\n"); } } init;
export std::vector<int> vec(int n) { return std::vector<int>(n, size); }
module :private;
int priv() { return 1; }

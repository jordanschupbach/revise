export module shape.core;
export import :part;
import base;
export struct Circle : Base { int id() override; int r = initorder; };
export int use(Box<int> b); int priv();
export int both() { return priv() + partpriv(); }
namespace ops { export struct V { int x; }; export V operator+(V a, V b) { return {a.x + b.x}; } }
export namespace ops { V make(int i); }
export extern "C" int cfun(int x) { return x * 3; }
export extern "C++" int cppfun() { return 77; }
export inline auto lam = [](int x) { return x * 5; };
export int fam(int = 4);
export enum class E { a, b = 9 };

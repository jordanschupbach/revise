/* virtual calls through a tree of small objects */
#include <cstdio>
#include <memory>
#include <vector>
struct Node { virtual ~Node() = default; virtual double eval(double x) const = 0; };
struct Const final : Node { double v; explicit Const(double v) : v(v) {} double eval(double) const override { return v; } };
struct Var final : Node { double eval(double x) const override { return x; } };
struct Add final : Node { std::unique_ptr<Node> a, b; Add(std::unique_ptr<Node> a, std::unique_ptr<Node> b) : a(std::move(a)), b(std::move(b)) {} double eval(double x) const override { return a->eval(x) + b->eval(x); } };
struct Mul final : Node { std::unique_ptr<Node> a, b; Mul(std::unique_ptr<Node> a, std::unique_ptr<Node> b) : a(std::move(a)), b(std::move(b)) {} double eval(double x) const override { return a->eval(x) * b->eval(x); } };
static std::unique_ptr<Node> build(int depth, unsigned &s) {
    s = s * 1664525u + 1013904223u;
    if (!depth) { if (s >> 31) return std::make_unique<Var>(); return std::make_unique<Const>((s >> 16 & 255) / 256.0); }
    auto l = build(depth - 1, s), r = build(depth - 1, s);
    if (s >> 30 & 1) return std::make_unique<Add>(std::move(l), std::move(r));
    return std::make_unique<Mul>(std::move(l), std::move(r));
}
int main() {
    unsigned s = 5;
    auto t = build(10, s);
    double sum = 0;
    for (int i = 0; i < 4000; i++) sum += t->eval(i / 4000.0);
    std::printf("%.6g\n", sum);
}

/* a small vector class with overloaded operators, passed by value */
#include <cmath>
#include <cstdio>
#include <vector>
struct Vec { double x, y, z; };
static inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec operator*(Vec a, double k) { return {a.x * k, a.y * k, a.z * k}; }
static inline double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
struct Ray { Vec from, dir; };
struct Ball { Vec c; double r; };
static double hit(const Ray &r, const Ball &b) {
    Vec d = r.from - b.c;
    double p = dot(d, r.dir), q = dot(d, d) - b.r * b.r, e = p * p - q;
    return e < 0 ? -1 : -p - std::sqrt(e);
}
int main() {
    std::vector<Ball> balls;
    for (int i = 0; i < 24; i++) balls.push_back({{i % 5 - 2.0, i % 7 - 3.0, 6.0 + i % 3}, 0.4 + i % 4 * 0.1});
    double sum = 0;
    for (int y = 0; y < 300; y++) for (int x = 0; x < 300; x++) {
        Vec d{(x - 150) / 150.0, (y - 150) / 150.0, 1};
        Ray r{{0, 0, 0}, d * (1 / std::sqrt(dot(d, d)))};
        double best = 1e9;
        const Ball *on = nullptr;
        for (const Ball &b : balls) { double t = hit(r, b); if (t > 0 && t < best) { best = t; on = &b; } }
        if (on) { Vec p = r.from + r.dir * best, n = (p - on->c) * (1 / on->r); sum += dot(n, Vec{0.6, -0.6, -0.5}); }
    }
    std::printf("%.6f\n", sum);
}

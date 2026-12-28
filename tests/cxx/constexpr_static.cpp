extern "C" int printf(const char *, ...);
template <class R> struct dur {
    R r;
    constexpr dur() = default;
    dur(const dur &) = default;
    template <class R2> constexpr explicit dur(const R2 &x) : r(static_cast<R>(x)) {}
    constexpr R count() const { return r; }
    static constexpr dur min() noexcept { return dur(-5); }
    static constexpr dur zero() noexcept { return dur(0); }
};
template <class A, class B> constexpr bool operator<(const dur<A> &a, const dur<B> &b) {
    typedef dur<A> ct;
    return ct(a).count() < ct(b).count();
}
struct S {
    typedef dur<long> d;
    static_assert(S::d::min() < S::d::zero(), "x");
};
int main() { printf("%d\n", dur<int>::min() < dur<int>::zero()); }

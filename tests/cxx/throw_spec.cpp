extern "C" int printf(const char *, ...);
struct loc {
    int z;
};
template <class F> bool has(const loc &) throw();
template <class F> const F &use(const loc &);
template <class F> bool has(const loc &l) throw() { return l.z; }
extern template bool has<int>(const loc &);
template bool has<char>(const loc &);
int main() {
    loc l{3};
    printf("%d\n", has<char>(l));
}

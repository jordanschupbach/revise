/* One C++ source file from beginning to end, and the options of r++. */

static const char RCC_cxxdefs[] =
    "#undef __STDC_VERSION__\n#undef __GNUC_STDC_INLINE__\n#define __has_feature(x) 0\n#define __has_extension(x) 0\n#undef __GNUC__\n#undef __GNUC_MINOR__\n#undef __GNUC_PATCHLEVEL__\n#define __GNUC__ 9\n#define __GNUC_MINOR__ 4\n#define __GNUC_PATCHLEVEL__ 0\n#define __GNUG__ 9\n#define __null 0L\n#define __BIGGEST_ALIGNMENT__ 16\n#define __GXX_EXPERIMENTAL_CXX0X__ 1\n#define __GXX_RTTI 1\n#define __GXX_WEAK__ 1\n"
    "#define __GXX_ABI_VERSION 1002\n#define __EXCEPTIONS 1\n#define __DEPRECATED 1\n#define __VERSION__ \"9.4.0 compatible r++\"\n"
    "#define __FLT_HAS_INFINITY__ 1\n#define __FLT_HAS_QUIET_NAN__ 1\n#define __FLT_HAS_DENORM__ 1\n#define __FLT_DENORM_MIN__ (__FLT_MIN__ * __FLT_EPSILON__)\n#define __DBL_DENORM_MIN__ (__DBL_MIN__ * __DBL_EPSILON__)\n#define __LDBL_DENORM_MIN__ (__LDBL_MIN__ * __LDBL_EPSILON__)\n#define __DBL_HAS_INFINITY__ 1\n#define __DBL_HAS_QUIET_NAN__ 1\n#define __DBL_HAS_DENORM__ 1\n"
    "#define __LDBL_HAS_INFINITY__ 1\n#define __LDBL_HAS_QUIET_NAN__ 1\n#define __LDBL_HAS_DENORM__ 1\n"
    "#define __GCC_ATOMIC_BOOL_LOCK_FREE 2\n#define __GCC_ATOMIC_CHAR_LOCK_FREE 2\n#define __GCC_ATOMIC_SHORT_LOCK_FREE 2\n"
    "#define __GCC_ATOMIC_INT_LOCK_FREE 2\n#define __GCC_ATOMIC_LONG_LOCK_FREE 2\n#define __GCC_ATOMIC_LLONG_LOCK_FREE 2\n#define __GCC_ATOMIC_POINTER_LOCK_FREE 2\n"
    "#define __GCC_ATOMIC_CHAR16_T_LOCK_FREE 2\n#define __GCC_ATOMIC_CHAR32_T_LOCK_FREE 2\n#define __GCC_ATOMIC_WCHAR_T_LOCK_FREE 2\n#define __GCC_ATOMIC_TEST_AND_SET_TRUEVAL 1\n"
    "#define __GCC_HAVE_SYNC_COMPARE_AND_SWAP_1 1\n#define __GCC_HAVE_SYNC_COMPARE_AND_SWAP_2 1\n#define __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4 1\n#define __GCC_HAVE_SYNC_COMPARE_AND_SWAP_8 1\n"
    /* what every C++ file knows without a header */
    "namespace std { typedef decltype(nullptr) nullptr_t; enum class align_val_t : __SIZE_TYPE__; class type_info; }\n"
    "template<template<class T, T...> class S, class T, T N> class __make_integer_seq;\ntemplate<__SIZE_TYPE__ N, class... T> class __type_pack_element;\n"
    /* _Complex. As in g++, the library multiplies and divides, to get infinities
       right; but not long double, whose results have a convention of their own. */
    "struct __rxx_f16 { private: short __x; };\n"
    "template<class T> struct __rxx_complex;\n"
    "extern \"C\" { __rxx_complex<float> __mulsc3(float, float, float, float) noexcept; __rxx_complex<float> __divsc3(float, float, float, float) noexcept;\n"
    "__rxx_complex<double> __muldc3(double, double, double, double) noexcept; __rxx_complex<double> __divdc3(double, double, double, double) noexcept; }\n"
    "template<class T> struct __rxx_complex {\n"
    "typedef __rxx_complex X; T __re, __im;\n"
    "__rxx_complex() = default; constexpr __rxx_complex(T r, T i = T()) : __re(r), __im(i) {}\n"
    "template<class U> constexpr __rxx_complex(const __rxx_complex<U> &z) : __re(z.__re), __im(z.__im) {}\n"
    "static X __mul(float a, float b, float c, float d) { return __mulsc3(a, b, c, d); } static X __mul(double a, double b, double c, double d) { return __muldc3(a, b, c, d); }\n"
    "static X __mul(long double a, long double b, long double c, long double d) { return X(a * c - b * d, a * d + b * c); }\n"
    "static X __div(float a, float b, float c, float d) { return __divsc3(a, b, c, d); } static X __div(double a, double b, double c, double d) { return __divdc3(a, b, c, d); }\n"
    "static constexpr X __div(long double a, long double b, long double c, long double d) { return X((a * c + b * d) / (c * c + d * d), (b * c - a * d) / (c * c + d * d)); }\n"
    "constexpr X operator+() const { return *this; } constexpr X operator-() const { return X(-__re, -__im); } constexpr X operator~() const { return X(__re, -__im); }\n"
    "friend constexpr X operator+(X a, X b) { return X(a.__re + b.__re, a.__im + b.__im); } friend constexpr X operator-(X a, X b) { return X(a.__re - b.__re, a.__im - b.__im); }\n"
    "friend constexpr X operator*(X a, X b) { T r = a.__re * b.__re - a.__im * b.__im, i = a.__re * b.__im + a.__im * b.__re; if (r != r && i != i) return __mul(a.__re, a.__im, b.__re, b.__im); return X(r, i); }\n"
    "friend constexpr X operator/(X a, X b) { if (__builtin_is_constant_evaluated()) return __div((long double)a.__re, (long double)a.__im, (long double)b.__re, (long double)b.__im); return __div(a.__re, a.__im, b.__re, b.__im); }\n"
    "friend constexpr X operator+(X a, T b) { return X(a.__re + b, a.__im); } friend constexpr X operator-(X a, T b) { return X(a.__re - b, a.__im); }\n"
    "friend constexpr X operator*(X a, T b) { return X(a.__re * b, a.__im * b); } friend constexpr X operator/(X a, T b) { return X(a.__re / b, a.__im / b); }\n"
    "friend constexpr X operator+(T a, X b) { return X(a + b.__re, b.__im); } friend constexpr X operator-(T a, X b) { return X(a - b.__re, -b.__im); } friend constexpr X operator*(T a, X b) { return X(a * b.__re, a * b.__im); }\n"
    "friend constexpr bool operator==(X a, X b) { return a.__re == b.__re && a.__im == b.__im; } friend constexpr bool operator!=(X a, X b) { return !(a == b); }\n"
    "template<class U> constexpr X &operator+=(const U &b) { return *this = *this + b; } template<class U> constexpr X &operator-=(const U &b) { return *this = *this - b; }\n"
    "template<class U> constexpr X &operator*=(const U &b) { return *this = *this * b; } template<class U> constexpr X &operator/=(const U &b) { return *this = *this / b; } };\n"
    "void *operator new(__SIZE_TYPE__); void *operator new[](__SIZE_TYPE__); void operator delete(void *) noexcept; void operator delete[](void *) noexcept;\n"
    "void operator delete(void *, __SIZE_TYPE__) noexcept; void operator delete[](void *, __SIZE_TYPE__) noexcept;\n"
    "void *operator new(__SIZE_TYPE__, std::align_val_t); void *operator new[](__SIZE_TYPE__, std::align_val_t);\n"
    "void operator delete(void *, std::align_val_t) noexcept; void operator delete[](void *, std::align_val_t) noexcept;\n"
    "void operator delete(void *, __SIZE_TYPE__, std::align_val_t) noexcept; void operator delete[](void *, __SIZE_TYPE__, std::align_val_t) noexcept;\n";

/* 128-bit integers: also a class, in a namespace where only its own uses find the
   operators. res is the type that the operands are converted to. As in g++, the
   library divides; it does not where the arguments are passed differently. */
static const char RCC_cxxint128[] =
    "#undef __uint128_t\n"
    "namespace __rxx {\n"
    "typedef __UINT64_TYPE__ U; typedef __INT64_TYPE__ I;\n"
    "template<bool S> struct __rxx_int128;\n"
    "template<bool> struct en {}; template<> struct en<true> { typedef int type; };\n"
    "template<class T> struct kind { static const int k = __is_floating_point(T) ? 3 : __is_integral(T) || (__is_enum(T) && !__is_scoped_enum(T)) ? 1 : 0; };\n"
    "template<bool S> struct kind<__rxx_int128<S>> { static const int k = S ? 4 : 5; };\n"
    "template<bool S> struct wide { typedef __rxx_int128<S> type; }; template<class T> struct same { typedef T type; };\n"
    "template<class A, class B, int K = kind<A>::k * 8 + kind<B>::k> struct res {};\n"
    "template<class A, class B> struct res<A, B, 33> : wide<true> {}; template<class A, class B> struct res<A, B, 12> : wide<true> {}; template<class A, class B> struct res<A, B, 36> : wide<true> {};\n"
    "template<class A, class B> struct res<A, B, 41> : wide<false> {}; template<class A, class B> struct res<A, B, 13> : wide<false> {}; template<class A, class B> struct res<A, B, 44> : wide<false> {};\n"
    "template<class A, class B> struct res<A, B, 37> : wide<false> {}; template<class A, class B> struct res<A, B, 45> : wide<false> {};\n"
    "template<class A, class B> struct res<A, B, 35> : same<B> {}; template<class A, class B> struct res<A, B, 43> : same<B> {};\n"
    "template<class A, class B> struct res<A, B, 28> : same<A> {}; template<class A, class B> struct res<A, B, 29> : same<A> {};\n"
    "template<bool S> struct __attribute__((aligned(16))) __rxx_int128 {\n"
    "typedef __rxx_int128 X; U lo, hi;\n"
    "__rxx_int128() = default; constexpr __rxx_int128(U h, U l) : lo(l), hi(h) {}\n"
    "template<class T> static constexpr X from(T v) { if constexpr (__is_floating_point(T)) { T m = v < 0 ? -v : v; U h = (U)(m / 18446744073709551616.0L); X r(h, (U)(m - (T)h * (T)18446744073709551616.0L)); return v < 0 ? -r : r; } else return X(v < 0 ? ~(U)0 : 0, (U)v); }\n"
    "template<class T, class = typename en<kind<T>::k == 1 || kind<T>::k == 3>::type> constexpr __rxx_int128(T v) : __rxx_int128(from(v)) {}\n"
    "constexpr __rxx_int128(const __rxx_int128<!S> &v) : lo(v.lo), hi(v.hi) {}\n"
    "template<class T> static constexpr T real(U h, U l) { if constexpr (sizeof(T) > 8) return (T)h * 18446744073709551616.0L + (T)l; else { if (!h) return (T)l; int n = __builtin_clzll(h); if (n) { h = h << n | l >> (64 - n); l <<= n; } T r = (T)(h | (l != 0)); for (n = 64 - n; n; n--) r *= 2; return r; } }\n"
    "template<class T, class = typename en<__is_arithmetic(T)>::type> constexpr operator T() const { if constexpr (__is_floating_point(T)) { if (S && (I)hi < 0) { X r = -*this; return -real<T>(r.hi, r.lo); } return real<T>(hi, lo); } else if constexpr (__is_same(T, bool)) return (lo | hi) != 0; else return (T)lo; }\n"
    "constexpr X operator+() const { return *this; } constexpr X operator~() const { return X(~hi, ~lo); } constexpr X operator-() const { return X(~hi + !lo, 0 - lo); }\n"
    "constexpr X &operator++() { hi += !++lo; return *this; } constexpr X &operator--() { hi -= !lo--; return *this; }\n"
    "constexpr X operator++(int) { X r = *this; ++*this; return r; } constexpr X operator--(int) { X r = *this; --*this; return r; } };\n"
    "extern \"C\" { __rxx_int128<false> __udivti3(__rxx_int128<false>, __rxx_int128<false>) noexcept; __rxx_int128<false> __umodti3(__rxx_int128<false>, __rxx_int128<false>) noexcept; }\n"
    "template<class T> constexpr T add(T a, T b) { return a + b; } template<class T> constexpr T sub(T a, T b) { return a - b; } template<class T> constexpr T mul(T a, T b) { return a * b; } template<class T> constexpr T div(T a, T b) { return a / b; }\n"
    "template<class T> constexpr bool lt(T a, T b) { return a < b; } template<class T> constexpr bool eq(T a, T b) { return a == b; }\n"
    "#define T(n) template<bool S> constexpr __rxx_int128<S> n(__rxx_int128<S> a, __rxx_int128<S> b)\n"
    "#define X __rxx_int128<S>\n"
    "#define Y __rxx_int128<false>\n"
    "T(add) { U l = a.lo + b.lo; return X(a.hi + b.hi + (l < b.lo), l); } T(sub) { return X(a.hi - b.hi - (a.lo < b.lo), a.lo - b.lo); }\n"
    "T(band) { return X(a.hi & b.hi, a.lo & b.lo); } T(bor) { return X(a.hi | b.hi, a.lo | b.lo); } T(bxor) { return X(a.hi ^ b.hi, a.lo ^ b.lo); }\n"
    "T(mul) { U m = 0xffffffff, p = a.lo & m, q = a.lo >> 32, r = b.lo & m, s = b.lo >> 32, x = p * r, y = q * r + (x >> 32), z = p * s + (y & m); return X(q * s + (y >> 32) + (z >> 32) + a.lo * b.hi + a.hi * b.lo, a.lo * b.lo); }\n"
    "template<bool S> constexpr bool lt(X a, X b) { return a.hi == b.hi ? a.lo < b.lo : S ? (I)a.hi < (I)b.hi : a.hi < b.hi; } template<bool S> constexpr bool eq(X a, X b) { return a.lo == b.lo && a.hi == b.hi; }\n"
    "template<bool S> constexpr X shl(X a, int n) { return n & 64 ? X(a.lo << (n & 63), 0) : n ? X(a.hi << n | a.lo >> (64 - n), a.lo << n) : a; }\n"
    "template<bool S> constexpr X shr1(X a, int n) { U s = S && (I)a.hi < 0 ? ~(U)0 : 0, h = S ? (U)((I)a.hi >> (n & 63)) : a.hi >> (n & 63); return n & 64 ? X(s, h) : n ? X(h, a.lo >> n | a.hi << (64 - n)) : a; }\n"
    "constexpr Y slowdiv(Y a, Y b, bool rem) { Y q(0, 0), r(0, 0); for (int i = 127; i >= 0; i--) { r = shl(r, 1); r.lo |= shr1(a, i).lo & 1; q = shl(q, 1); if (!lt(r, b)) { r = sub(r, b); q.lo |= 1; } } return rem ? r : q; }\n"
    "constexpr Y udiv(Y a, Y b, bool rem) { if (!(a.hi | b.hi)) return Y(0, rem ? a.lo % b.lo : a.lo / b.lo);\n"
    "#ifndef _WIN32\n"
    "if (!__builtin_is_constant_evaluated()) return rem ? __umodti3(a, b) : __udivti3(a, b);\n"
    "#endif\n"
    "return slowdiv(a, b, rem); }\n"
    "T(div) { bool n = S && (I)a.hi < 0, m = S && (I)b.hi < 0; X r(udiv(Y(n ? -a : a), Y(m ? -b : b), false)); return n != m ? -r : r; }\n"
    "T(mod) { bool n = S && (I)a.hi < 0; X r(udiv(Y(n ? -a : a), Y(S && (I)b.hi < 0 ? -b : b), true)); return n ? -r : r; }\n"
    "#undef T\n"
    "#undef X\n"
    "#undef Y\n"
    "#define T template<class A, class B, class R = typename res<A, B>::type> constexpr\n"
    "#define O(o, f) T R operator o(A a, B b) { return f((R)a, (R)b); } T A &operator o##=(A &a, B b) { return a = (A)f((R)a, (R)b); }\n"
    "O(+, add) O(-, sub) O(*, mul) O(/, div) O(%, mod) O(&, band) O(|, bor) O(^, bxor)\n"
    "T bool operator==(A a, B b) { return eq((R)a, (R)b); } T bool operator!=(A a, B b) { return !eq((R)a, (R)b); } T bool operator<(A a, B b) { return lt((R)a, (R)b); } T bool operator>(A a, B b) { return lt((R)b, (R)a); }\n"
    "T bool operator<=(A a, B b) { return kind<R>::k == 3 ? (lt((R)a, (R)b) || eq((R)a, (R)b)) : !lt((R)b, (R)a); } T bool operator>=(A a, B b) { return b <= a; }\n"
    "T auto operator<<(A a, B b) { if constexpr (kind<A>::k > 3) return shl(a, (int)b); else return a << (int)b; } T auto operator>>(A a, B b) { if constexpr (kind<A>::k > 3) return shr1(a, (int)b); else return a >> (int)b; }\n"
    "T A &operator<<=(A &a, B b) { return a = (A)(a << (int)b); } T A &operator>>=(A &a, B b) { return a = (A)(a >> (int)b); }\n"
    "#undef T\n"
    "#undef O\n"
    "}\n"
    "typedef __rxx::__rxx_int128<true> __int128, __int128_t; typedef __rxx::__rxx_int128<false> __uint128_t;\n";

/* The feature macros, without __cpp_: first version, name, value. Later
   lines replace earlier ones. */
static const struct { short year; const char *def; } RCC_cxxfeat[] = {
    {1998, "binary_literals 201304L"}, {1998, "runtime_arrays 198712L"}, {1998, "exceptions 199711L"}, {1998, "hex_float 201603L"}, {1998, "rtti 199711L"}, {1998, "threadsafe_static_init 200806L"},
    {2011, "alias_templates 200704L"}, {2011, "attributes 200809L"}, {2011, "constexpr 200704L"}, {2011, "decltype 200707L"}, {2011, "delegating_constructors 200604L"},
    {2011, "inheriting_constructors 201511L"}, {2011, "initializer_lists 200806L"}, {2011, "lambdas 200907L"}, {2011, "nsdmi 200809L"}, {2011, "range_based_for 200907L"},
    {2011, "raw_strings 200710L"}, {2011, "ref_qualifiers 200710L"}, {2011, "rvalue_reference 200610L"}, {2011, "rvalue_references 200610L"}, {2011, "static_assert 200410L"},
    {2011, "unicode_characters 200704L"}, {2011, "unicode_literals 200710L"}, {2011, "user_defined_literals 200809L"}, {2011, "variadic_templates 200704L"},
    {2014, "aggregate_nsdmi 201304L"}, {2014, "constexpr 201304L"}, {2014, "decltype_auto 201304L"}, {2014, "digit_separators 201309L"}, {2014, "generic_lambdas 201304L"},
    {2014, "init_captures 201304L"}, {2014, "return_type_deduction 201304L"}, {2014, "sized_deallocation 201309L"}, {2014, "variable_templates 201304L"},
    {2017, "aggregate_bases 201603L"}, {2017, "aligned_new 201606L"}, {2017, "capture_star_this 201603L"}, {2017, "constexpr 201603L"}, {2017, "deduction_guides 201703L"},
    {2017, "enumerator_attributes 201411L"}, {2017, "fold_expressions 201603L"}, {2017, "guaranteed_copy_elision 201606L"}, {2017, "if_constexpr 201606L"}, {2017, "inline_variables 201606L"},
    {2017, "namespace_attributes 201411L"}, {2017, "nested_namespace_definitions 201411L"}, {2017, "noexcept_function_type 201510L"}, {2017, "nontype_template_args 201411L"},
    {2017, "nontype_template_parameter_auto 201606L"}, {2017, "range_based_for 201603L"}, {2017, "static_assert 201411L"}, {2017, "structured_bindings 201606L"}, {2017, "template_auto 201606L"},
    {2017, "template_template_args 201611L"}, {2017, "unicode_characters 201411L"}, {2017, "variadic_using 201611L"},
    {2020, "char8_t 202207L"}, {2020, "concepts 202002L"}, {2020, "conditional_explicit 201806L"}, {2020, "consteval 202211L"}, {2020, "constexpr 202002L"},
    {2020, "constexpr_dynamic_alloc 201907L"}, {2020, "constexpr_in_decltype 201711L"}, {2020, "constinit 201907L"}, {2020, "designated_initializers 201707L"},
    {2020, "generic_lambdas 201707L"}, {2020, "aggregate_paren_init 201902L"}, {2020, "deduction_guides 201907L"}, {2020, "init_captures 201803L"},
    {2020, "nontype_template_args 201911L"}, {2020, "nontype_template_parameter_class 201806L"}, {2020, "impl_coroutine 201902L"}, {2020, "impl_destroying_delete 201806L"}, {2020, "modules 201907L"}, {2023, "implicit_move 202207L"}, {2023, "deduction_guides 202207L"}, {2020, "impl_three_way_comparison 201907L"}, {2020, "using_enum 201907L"},
    {2023, "auto_cast 202110L"}, {2023, "constexpr 202211L"}, {2023, "explicit_this_parameter 202110L"}, {2023, "if_consteval 202106L"}, {2023, "multidimensional_subscript 202211L"},
    {2023, "range_based_for 202211L"}, {2023, "size_t_suffix 202011L"}, {2023, "static_call_operator 202207L"},
    {2026, "constexpr 202406L"}, {2026, "contracts 202502L"}, {2026, "constexpr_exceptions 202411L"}, {2026, "constexpr_virtual_inheritance 202506L"}, {2026, "deleted_function 202403L"},
    {2026, "expansion_statements 202506L"}, {2026, "impl_reflection 202603L"}, {2026, "pack_indexing 202311L"}, {2026, "placeholder_variables 202306L"}, {2026, "pp_embed 202502L"},
    {2026, "static_assert 202306L"}, {2026, "structured_bindings 202411L"}, {2026, "variadic_friend 202403L"}};

/* __has_cpp_attribute */
static int RCC_xhasattr(const RCC_Sym *y) {
    static const struct { const char *name; int v; } at[] = {{"noreturn", 200809}, {"deprecated", 201309}, {"fallthrough", 201603}, {"nodiscard", 201907}, {"maybe_unused", 201603},
        {"likely", 201803}, {"unlikely", 201803}, {"no_unique_address", 201803}, {"assume", 202207}, {"indeterminate", 202403}};
    size_t i;
    for (i = 0; i < sizeof at / sizeof *at; i++) if (RCC_attrname(y, at[i].name)) return at[i].v;
    return 0;
}

/* Predefined macros, added to those of C. */
static void RCC_xdefs(RCC_State *S, RCC_Buf *b) {
    static const struct { short year; const char *def; } vs[] = {{1998, "199711L"}, {2003, "199711L"}, {2011, "201103L"}, {2014, "201402L"}, {2017, "201703L"}, {2020, "202002L"}, {2023, "202302L"}, {2026, "202400L"}};
    size_t i;
    for (i = 0; i < sizeof vs / sizeof *vs; i++) if (S->std == vs[i].year) { RCC_puts(S, b, "#define __cplusplus "); RCC_puts(S, b, vs[i].def); RCC_puts(S, b, "\n"); }
    for (i = 0; i < sizeof RCC_cxxfeat / sizeof *RCC_cxxfeat; i++) {
        const char *d = RCC_cxxfeat[i].def;
        if (S->std < RCC_cxxfeat[i].year) continue;
        RCC_puts(S, b, "#undef __cpp_");
        RCC_put(S, b, d, strcspn(d, " "));
        RCC_puts(S, b, "\n#define __cpp_");
        RCC_puts(S, b, d);
        RCC_puts(S, b, "\n");
    }
    S->id_has_cattr = RCC_intern(S, "__has_cpp_attribute");
    if (S->std >= 2017) RCC_puts(S, b, "#define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 16\n");
    RCC_puts(S, b, RCC_cxxdefs);
    RCC_puts(S, b, RCC_cxxint128);
    if (S->os == RCC_WINDOWS) RCC_puts(S, b, "#define _INT128_DEFINED\n#define __int8 char\n#define __int16 short\n#define __int32 int\n#define __int64 long long\n"); /* or mingw's headers declare __int128 */
    RCC_puts(S, b, "#pragma __rxx_begin\n");
    if (S->os == RCC_LINUX) RCC_puts(S, b, "#define _GNU_SOURCE 1\n");
    if (S->std >= 2026) RCC_puts(S, b, "#define _Float16 __rxx_f16\n"); /* only a name, which <simd> asks about */
    if (S->os == RCC_LINUX && S->arch == RCC_ARM64) RCC_puts(S, b, "#define __Float32x4_t struct __rxx_f32x4\n#define __Float64x2_t struct __rxx_f64x2\n"); /* named by glibc's math.h, for functions that we never call */
}

static RCC_Type *RCC_xmkchar(RCC_State *S, int kind, int xk) { /* a type like kind, but not the same */
    RCC_Type k = RCC_xkey(kind);
    k.xk = (uint8_t)xk;
    return RCC_xintern(S, &k);
}

static void RCC_xsetup1(RCC_State *S) {
    struct RCC_XState *x = S->x;
    static const struct { size_t off; const char *name; } names[] = {
#define RCC_Y(f, s) {offsetof(struct RCC_XState, f), s}
        RCC_Y(y_main, "main"), RCC_Y(y_ctor, "{ctor}"), RCC_Y(y_dtor, "{dtor}"), RCC_Y(y_conv, "{conv}"), RCC_Y(y_call, "operator()"), RCC_Y(y_index, "operator[]"), RCC_Y(y_asg, "operator="),
        RCC_Y(y_arrow, "operator->"), RCC_Y(y_std, "std"), RCC_Y(y_begin, "begin"), RCC_Y(y_end, "end"), RCC_Y(y_get, "get"), RCC_Y(y_this, "this"), RCC_Y(y_final, "final"),
        RCC_Y(y_override, "override"), RCC_Y(y_c, "\"C\""), RCC_Y(y_cxx, "\"C++\""), RCC_Y(y_new, "operator new"), RCC_Y(y_delete, "operator delete"), RCC_Y(y_newa, "operator new[]"),
        RCC_Y(y_deletea, "operator delete[]"), RCC_Y(y_comma, "operator,"), RCC_Y(y_value, "value"), RCC_Y(y_type, "type"), RCC_Y(y_deref, "operator*"),
        RCC_Y(y_tsize, "tuple_size"), RCC_Y(y_telem, "tuple_element"), RCC_Y(y_defer, "__defer"),
        RCC_Y(y_cplx, "__rxx_complex"), RCC_Y(y_wide, "__rxx_int128"), RCC_Y(y_int128, "__int128"), RCC_Y(y_uint128, "__uint128_t"), RCC_Y(y_real, "__real__"), RCC_Y(y_imag, "__imag__"), RCC_Y(y_dir, " using"),
        RCC_Y(y_coawait, "operator co_await"), RCC_Y(y_cotraits, "coroutine_traits"), RCC_Y(y_cohandle, "coroutine_handle")};
#undef RCC_Y
    size_t i;
    RCC_Type k;
    RCC_Field f[2];
    for (i = 0; i < sizeof names / sizeof *names; i++) { RCC_Sym *y = RCC_intern(S, names[i].name); memcpy((char *)x + names[i].off, &y, sizeof y); }
    for (i = 0; i <= RCC_LDOUBLE; i++) { S->types[i].id = ++x->tyid; S->types[i].ptr = S->types[i].lref = S->types[i].rref = NULL; memset(S->types[i].cv, 0, sizeof S->types[i].cv); }
    x->t_bool = &S->types[RCC_BOOL];
    x->t_int = &S->types[RCC_INT];
    x->t_char = &S->types[RCC_CHAR];
    x->cw = S->t_wchar;
    S->t_wchar = RCC_xmkchar(S, S->t_wchar->kind, RCC_XK_WCHAR);
    x->t_c16 = RCC_xmkchar(S, RCC_USHORT, RCC_XK_CHAR16);
    x->t_c32 = RCC_xmkchar(S, RCC_UINT, RCC_XK_CHAR32);
    x->t_f128 = RCC_xmkchar(S, RCC_LDOUBLE, RCC_XK_F128); /* a type of its own, but only as precise as long double */
    x->t_c8 = RCC_xmkchar(S, RCC_UCHAR, RCC_XK_CHAR8);
    S->t_voidp = RCC_xptr(S, RCC_VOID_T(S));
    S->t_charp = RCC_xptr(S, x->t_char);
    k = RCC_xkey(RCC_PTR);
    k.base = RCC_VOID_T(S);
    k.xk = RCC_XK_NULLPTR;
    x->t_null = RCC_xintern(S, &k);
    k.xk = RCC_XK_INFO;
    x->t_info = RCC_xintern(S, &k);
    x->t_dep = RCC_xdeptype(S, RCC_XK_DEP);
    x->t_auto = RCC_xdeptype(S, RCC_XK_AUTO);
    x->t_auto->dep = 0;
    x->t_dauto = RCC_xdeptype(S, RCC_XK_DECLAUTO);
    x->t_dauto->dep = 0;
    x->t_ovl = RCC_xdeptype(S, RCC_XK_OVL);
    x->t_ovl->dep = 0;
    x->t_brace = RCC_xdeptype(S, RCC_XK_BRACE);
    x->t_brace->dep = 0;
    /* pointers to member functions share the layout of this struct */
    x->t_pmf = RCC_xnewtype(S, RCC_STRUCT);
    x->t_pmf->rec = RCC_alloc(S, &S->perm, sizeof *x->t_pmf->rec);
    memset(f, 0, sizeof f);
    x->t_pmf->rec->fields = RCC_alloc(S, &S->perm, sizeof f);
    f[0].ty = f[1].ty = S->t_ptrdiff;
    f[0].bitw = f[1].bitw = -1;
    f[1].off = 8;
    f[0].next = &x->t_pmf->rec->fields[1];
    memcpy(x->t_pmf->rec->fields, f, sizeof f);
    x->t_pmf->rec->size = 16;
    x->t_pmf->rec->align = 8;
    x->t_pmf->rec->complete = 1;
    x->glob = RCC_xnewscope(S, RCC_S_NS, NULL, NULL);
    x->abi = RCC_xnewscope(S, RCC_S_NS, NULL, NULL);
    { RCC_Decl *d = RCC_xnewdecl(S, RCC_D_NS, NULL, NULL); d->ns = x->glob; x->glob->d = d; }
    x->c.sc = x->glob;
    x->c.pidx = -1;
    x->noeh = S->noeh;
    x->t_ti[0] = NULL;
    x->terminate = RCC_xspecial(S, "_ZSt9terminatev", RCC_D_FUNC, NULL, RCC_SP_RUNTIME);
    { RCC_Type *t = RCC_alloc(S, &S->perm, sizeof *t); *t = *RCC_xfunc(S, RCC_VOID_T(S), NULL, 0, 0, 1); t->noret = 1; x->terminate->ty = t; }
    x->terminate->nothrow = 1;
}

/* Compiles the file that the preprocessor has been started on. */
static void RCC_xunit(RCC_State *S) {
    int i;
    S->level = S->nscope = S->nlazy = 0;
    S->pending = S->tenthead = S->fnhead = S->aliases = NULL;
    S->f = NULL;
    RCC_xsetup1(S);
    RCC_xtokens(S);
    RCC_xmodstart(S, 0);
    while (S->tok.k != RCC_T_EOF) {
        if (S->tok.k == '}') RCC_error(S, S->tok.loc, "unexpected '}'");
        RCC_xdeclaration(S);
        RCC_reset(&S->tmp);
        S->x->serial++;
    }
    RCC_xdrain(S);
    RCC_xconhandler(S);
    RCC_xmodstart(S, 1);
    RCC_xdrain(S);
    RCC_xtypetable(S);
    RCC_xdropfns(S, 0);
    for (i = 0; i < S->nlsym; i++) S->lsym[i].decl = NULL;
}

static void RCC_xfree(RCC_State *S) {
    struct RCC_XState *x = S->x;
    int i;
    if (!x) return;
    while (x->fnstk) { if (S->f) { RCC_dropfunc(S, S->f, 1); S->f = NULL; } RCC_xpopfn(S); }
    RCC_xcfreeto(S, NULL);
    while (x->fnfree) { RCC_Fn *k = x->fnfree; x->fnfree = k->prev; free(k); }
    for (i = 0; i < x->ncfns; i++) { RCC_dropfunc(S, x->cfns[i]->cfn, 1); x->cfns[i]->cfn = NULL; }
    free(x->cfns);
    free(x->fn.flags); free(x->fn.lps); free(x->fn.lcl); free(x->fn.temps);
    RCC_xdropfns(S, 1); free(x->irs); free(x->ety); free(x->ttfix);
    free(x->refl); free(x->mlist); free(x->mdefs); free(x->again);
    free(x->toks); free(x->tls); free(x->names); free(x->types); free(x->specs); free(x->pend); free(x->vts); free(x->obj); free(x->heap); free(x->memo); free(x->site); free(x->gvars); free(x->order); free((void *)x->ids);
    S->replay = S->replayend = NULL;
    if (x->cw) S->t_wchar = x->cw;
    free(x);
    S->x = NULL;
}

/* ---- options and files ---- */

static int RCC_xiscxx(RCC_State *S, const char *path) {
    static const char *const ext[] = {".cpp", ".cc", ".cxx", ".C", ".c++", ".hpp", ".hh", ".ii", ".cppm", ".ixx"};
    const char *e = strrchr(path, '.');
    size_t i;
    if (S->lang && path[0] != '<') return !strncmp(S->lang, "c++", 3); /* <...> is C of the compiler's own */
    if (e) for (i = 0; i < sizeof ext / sizeof *ext; i++) if (!strcmp(e, ext[i])) return 1;
    return 0;
}

/* Called before a source file is preprocessed. */
static void RCC_xsourcefile(RCC_State *S, const char *path) {
    RCC_xfree(S);
    RCC_xkeywords(S, 0);
    if (!RCC_xiscxx(S, path)) return;
    S->x = RCC_xrealloc(S, NULL, sizeof *S->x);
    memset(S->x, 0, sizeof *S->x);
    RCC_xkeywords(S, 1);
    S->x->y_export = RCC_intern(S, "export"); /* needed while tokens are read */
    S->x->y_module = RCC_intern(S, "module");
    S->x->y_import = RCC_intern(S, "import");
    S->std = S->cxxstd ? S->cxxstd : 2017;
    S->gnu = !S->cxxstrict;
}

/* What follows -std=c or -std=gnu. */
static int RCC_xsetstd(RCC_State *S, const char *v, int gnu) {
    static const struct { char name[5]; short year; } vs[] = {{"++98", 1998}, {"++03", 2003}, {"++11", 2011}, {"++0x", 2011}, {"++14", 2014}, {"++1y", 2014},
        {"++17", 2017}, {"++1z", 2017}, {"++20", 2020}, {"++2a", 2020}, {"++23", 2023}, {"++2b", 2023}, {"++26", 2026}, {"++2c", 2026}};
    size_t i;
    for (i = 0; i < sizeof vs / sizeof *vs; i++)
        if (!strncmp(v, vs[i].name, 4) && !v[4]) { S->cxxstd = vs[i].year; S->cxxstrict = !gnu; return 0; }
    return -1;
}

static int RCC_xoption(RCC_State *S, const char *o) {
    static const char *const sems[] = {"ignore", "observe", "enforce", "quick_enforce"};
    int i;
    if (strncmp(o, "-fcontract-evaluation-semantic=", 31)) return 0;
    for (i = 0; i < 4 && strcmp(o + 31, sems[i]); i++) {}
    if (i == 4) RCC_error(S, 0, "unknown option '%s'", o);
    S->consem = i + 1;
    return 1;
}

/* Where the headers of the C++ library are. */
static void RCC_xpaths(RCC_State *S, int native) {
    static const char *const at[] = {"/usr/include/c++/%d", "/usr/include/%s-linux-gnu/c++/%d", "/usr/include/c++/%d/%s-linux-gnu", "/usr/include/c++/%d/backward"};
    const char *cpu = S->arch == RCC_X64 ? "x86_64" : "aarch64", *rp;
    int v, i;
    RCC_addpaths(S, &S->ipath, &S->nipath, &S->cipath, RCC_targetenv(S, native, "CXX_INCLUDE_PATH"));
#ifdef RCC_DEFAULT_CXX_INCLUDE
    if (native) RCC_addpaths(S, &S->ipath, &S->nipath, &S->cipath, RCC_DEFAULT_CXX_INCLUDE);
#endif
    if (S->os == RCC_LINUX && native) {
        for (v = 30; v > 6; v--) {
            FILE *f = fopen(RCC_fmt(S, "/usr/include/c++/%d/vector", v), "r");
            if (!f) continue;
            fclose(f);
            for (i = 0; i < 4; i++) { const char *p = i == 1 ? RCC_fmt(S, at[1], cpu, v) : RCC_fmt(S, at[i], v, cpu); RCC_addpath(S, &S->ipath, &S->nipath, &S->cipath, p, strlen(p)); }
            break;
        }
    }
    if (S->os == RCC_MACOS) RCC_addsdk(S, &S->ipath, &S->nipath, &S->cipath, "usr/include/c++/v1");
    rp = RCC_targetenv(S, native, "RPATH"); /* where programs find libstdc++, if not in a system directory */
#ifdef RCC_DEFAULT_RPATH
    if (native && !rp) rp = RCC_DEFAULT_RPATH;
#endif
    if (rp && *rp) RCC_addrpath(S, rp, strlen(rp)); /* after those of -rpath */
}

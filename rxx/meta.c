/* The header <meta> (C++26). It is written in terms of __rxx_meta(), whose
   operations are listed here for both sides; see reflect.c. */

#define RCC_METAPREDS(X) \
    X(is_public) X(is_protected) X(is_private) X(is_virtual) X(is_pure_virtual) X(is_override) X(is_final) X(is_deleted) X(is_defaulted) X(is_user_provided) X(is_user_declared) \
    X(is_explicit) X(is_noexcept) X(is_bit_field) X(is_enumerator) X(is_annotation) X(is_const) X(is_volatile) X(is_mutable_member) X(is_lvalue_reference_qualified) \
    X(is_rvalue_reference_qualified) X(has_static_storage_duration) X(has_thread_storage_duration) X(has_automatic_storage_duration) X(has_internal_linkage) X(has_module_linkage) \
    X(has_external_linkage) X(has_c_language_linkage) X(has_linkage) X(is_complete_type) X(is_enumerable_type) X(is_variable) X(is_type) X(is_namespace) X(is_type_alias) \
    X(is_namespace_alias) X(is_function) X(is_conversion_function) X(is_operator_function) X(is_literal_operator) X(is_special_member_function) X(is_constructor) \
    X(is_default_constructor) X(is_copy_constructor) X(is_move_constructor) X(is_assignment) X(is_copy_assignment) X(is_move_assignment) X(is_destructor) X(is_function_parameter) \
    X(is_explicit_object_parameter) X(has_default_argument) X(is_vararg_function) X(is_template) X(is_function_template) X(is_variable_template) X(is_class_template) \
    X(is_alias_template) X(is_conversion_function_template) X(is_operator_function_template) X(is_literal_operator_template) X(is_constructor_template) X(is_concept) X(is_value) \
    X(is_object) X(is_structured_binding) X(is_class_member) X(is_namespace_member) X(is_nonstatic_data_member) X(is_static_member) X(is_base) X(has_default_member_initializer) \
    X(has_identifier) X(has_template_arguments) X(is_data_member_spec)
/* what adds to a list is between members and args */
#define RCC_METAOPS(X) \
    X(LASTPRED) X(item) X(why) X(name) X(show) X(loc) X(type) X(object) X(constant) X(parent) X(dealias) X(template_of) X(members) X(bases) X(enumerators) X(notes) X(parms) X(args) \
    X(variable) X(ret) X(access) X(offset) X(size) X(align) X(bits) X(extract) X(subst) X(reflect) X(array) X(thing) X(spec) X(define) X(std) X(oper) X(symbol) X(strlit)

#define RCC_X(n) RCC_MO_##n,
enum { RCC_METAPREDS(RCC_X) RCC_METAOPS(RCC_X) RCC_MO_END };
#undef RCC_X

static const char *const RCC_metatext[] = {
    "#pragma once\n#if __cpp_impl_reflection >= 202603L\n"
    "#include <compare>\n#include <concepts>\n#include <cstddef>\n#include <exception>\n#include <initializer_list>\n#include <memory>\n#include <optional>\n#include <ranges>\n#include <source_location>\n"
    "#include <span>\n#include <string>\n#include <string_view>\n#include <type_traits>\n#include <vector>\n"
    "#ifndef __cpp_lib_reflection\n#define __cpp_lib_reflection 202603L\n#define __cpp_lib_define_static 202506L\n#endif\n"
    "#if __cpp_exceptions\n#define __RXX_THROW(...) throw __VA_ARGS__\n#else\n#define __RXX_THROW(...) __builtin_unreachable()\n#endif\n"
    "namespace std {\n"
    "namespace meta {\n"
    "using info = decltype(^^int);\n"
    "enum __op {",
#define RCC_X(n) "__o_" #n ","
    RCC_METAPREDS(RCC_X) RCC_METAOPS(RCC_X)
#undef RCC_X
    "};\n"
    "extern \"C\" consteval long long __rxx_meta(int, info = {}, info = {}, const void * = nullptr, long long = 0, const void * = nullptr);\n"
    "#define __Mp(n) consteval bool n(info __r) { return __rxx_meta(__o_##n, __r); }\n",
#define RCC_X(n) "__Mp(" #n ")\n"
    RCC_METAPREDS(RCC_X)
#undef RCC_X
    "#undef __Mp\n"
    "class exception : public std::exception {\n"
    "    string __w; u8string __u; info __f; source_location __l;\n"
    "public:\n"
    "    consteval exception(string_view __s, info __r, source_location __o = source_location::current()) noexcept : __w(__s), __u(__s.begin(), __s.end()), __f(__r), __l(__o) {}\n"
    "    consteval exception(u8string_view __s, info __r, source_location __o = source_location::current()) noexcept : __w(__s.begin(), __s.end()), __u(__s), __f(__r), __l(__o) {}\n"
    "    consteval exception(const exception &) = default;\n    consteval exception(exception &&) = default;\n"
    "    consteval exception &operator=(const exception &) = default;\n    consteval exception &operator=(exception &&) = default;\n"
    "    consteval const char *what() const noexcept override { return __w.c_str(); }\n"
    "    consteval u8string_view u8what() const noexcept { return __u; }\n"
    "    consteval info from() const noexcept { return __f; }\n"
    "    consteval source_location where() const noexcept { return __l; }\n"
    "};\n"
    "enum class operators { op_new = 1, op_delete, op_array_new, op_array_delete, op_co_await, op_parentheses, op_square_brackets, op_arrow, op_arrow_star, op_tilde, op_exclamation,\n"
    "    op_plus, op_minus, op_star, op_slash, op_percent, op_caret, op_ampersand, op_equals, op_pipe, op_plus_equals, op_minus_equals, op_star_equals, op_slash_equals,\n"
    "    op_percent_equals, op_caret_equals, op_ampersand_equals, op_pipe_equals, op_equals_equals, op_exclamation_equals, op_less, op_greater, op_less_equals, op_greater_equals,\n"
    "    op_spaceship, op_ampersand_ampersand, op_pipe_pipe, op_less_less, op_greater_greater, op_less_less_equals, op_greater_greater_equals, op_plus_plus, op_minus_minus, op_comma };\n"
    "using enum operators;\n",
    /* __m: an operation that can fail; __i, __s: its result as another type; __v: a list */
    "consteval long long __m(info __from, int __o, info __r = {}, info __q = {}, const void *__p = nullptr, long long __n = 0, const void *__x = nullptr) {\n"
    "    long long __v = __rxx_meta(__o, __r, __q, __p, __n, __x);\n"
    "    if (__v == -__LONG_LONG_MAX__ - 1) __RXX_THROW(exception(string_view((const char *)__rxx_meta(__o_why)), __from));\n"
    "    return __v;\n}\n"
    "consteval info __i(long long __v) { return __builtin_bit_cast(info, __v); }\n"
    "consteval vector<info> __v(long long __n) { vector<info> __r; __r.reserve(__n); for (long long __k = 0; __k < __n; __k++) __r.push_back(__i(__rxx_meta(__o_item, {}, {}, nullptr, __k))); return __r; }\n"
    "#define __Mf(n, op) consteval info n(info __r) { return __i(__m(^^n, __o_##op, __r)); }\n"
    "__Mf(type_of, type) __Mf(object_of, object) __Mf(constant_of, constant) __Mf(parent_of, parent) __Mf(dealias, dealias) __Mf(template_of, template_of) __Mf(variable_of, variable) __Mf(return_type_of, ret)\n"
    "#undef __Mf\n"
    "#define __Mf(n, op) consteval vector<info> n(info __r) { return __v(__m(^^n, __o_##op, __r)); }\n"
    "__Mf(template_arguments_of, args) __Mf(parameters_of, parms) __Mf(enumerators_of, enumerators) __Mf(annotations_of, notes)\n"
    "#undef __Mf\n"
    "#define __Mf(n, op) consteval size_t n(info __r) { return __m(^^n, __o_##op, __r); }\n"
    "__Mf(size_of, size) __Mf(alignment_of, align) __Mf(bit_size_of, bits)\n"
    "#undef __Mf\n"
    "consteval bool has_parent(info __r) { return __rxx_meta(__o_parent, __r) >= 0; }\n"
    "consteval operators operator_of(info __r) { return operators(__m(^^operator_of, __o_oper, __r)); }\n"
    "#define __Mf(n, u, op, T, ...) consteval string_view n(T __r) { return (const char *)__m(^^n, op, __VA_ARGS__); }\\\n"
    "    consteval u8string_view u(T __r) { return (const char8_t *)__m(^^u, op, __VA_ARGS__); }\n"
    "__Mf(symbol_of, u8symbol_of, __o_symbol, operators, {}, {}, nullptr, int(__r)) __Mf(identifier_of, u8identifier_of, __o_name, info, __r) __Mf(display_string_of, u8display_string_of, __o_show, info, __r)\n"
    "#undef __Mf\n"
    "struct member_offset {\n    ptrdiff_t bytes, bits;\n    constexpr ptrdiff_t total_bits() const { return bytes * 8 + bits; }\n    auto operator<=>(const member_offset &) const = default;\n};\n"
    "consteval member_offset offset_of(info __r) { long long __n = __m(^^offset_of, __o_offset, __r); return {__n / 8, __n % 8}; }\n"
    "template <class _T> consteval _T extract(info __r) {\n"
    "    if constexpr (is_reference_v<_T>) { remove_reference_t<_T> *__p = nullptr; __m(^^extract, __o_extract, __r, ^^_T, &__p); return static_cast<_T>(*__p); }\n"
    "    else { union __U { char __c; remove_cv_t<_T> __t; constexpr __U() : __c() {} constexpr ~__U() {} } __u; __m(^^extract, __o_extract, __r, ^^_T, &__u); return __u.__t; }\n}\n"
    "consteval source_location source_location_of(info __r) { return extract<source_location>(__i(__m(^^source_location_of, __o_loc, __r))); }\n",
    "struct access_context {\n"
    "    access_context() = delete;\n    consteval access_context(const access_context &) = default;\n    consteval access_context(access_context &&) = default;\n"
    "    consteval info scope() const { return __s; }\n    consteval info designating_class() const { return __c; }\n"
    "    static consteval access_context current(info __r = __builtin_rxx_scope()) noexcept { return {__r, {}}; }\n"
    "    static consteval access_context unprivileged() noexcept { return {^^::, {}}; }\n"
    "    static consteval access_context unchecked() noexcept { return {{}, {}}; }\n"
    "    consteval access_context via(info __r) const { if (__r != info{} && !(is_type(__r) && is_complete_type(__r) && __rxx_meta(__o_bases, __r) >= 0)) __RXX_THROW(exception(u8\"a complete class is needed\", ^^via)); return {__s, __r}; }\n"
    "    info __s, __c;\nprivate:\n    consteval access_context(info __a, info __b) noexcept : __s(__a), __c(__b) {}\n};\n"
    "consteval bool is_accessible(info __r, access_context __x) { return __m(^^is_accessible, __o_access, __r, __x.__s, nullptr, __builtin_bit_cast(long long, __x.__c)); }\n"
    "consteval vector<info> members_of(info __r, access_context __x) { auto __a = __v(__m(^^members_of, __o_members, __r)); erase_if(__a, [=](info __e) { return !is_accessible(__e, __x); }); return __a; }\n"
    "consteval vector<info> bases_of(info __r, access_context __x) { auto __a = __v(__m(^^bases_of, __o_bases, __r)); erase_if(__a, [=](info __e) { return !is_accessible(__e, __x); }); return __a; }\n"
    "consteval vector<info> static_data_members_of(info __r, access_context __x) { __m(^^static_data_members_of, __o_bases, __r); auto __a = members_of(__r, __x); erase_if(__a, [](info __e) { return !is_variable(__e); }); return __a; }\n"
    "consteval vector<info> nonstatic_data_members_of(info __r, access_context __x) { __m(^^nonstatic_data_members_of, __o_bases, __r); auto __a = members_of(__r, __x); erase_if(__a, [](info __e) { return !is_nonstatic_data_member(__e); }); return __a; }\n"
    "consteval vector<info> subobjects_of(info __r, access_context __x) { auto __a = bases_of(__r, __x), __b = nonstatic_data_members_of(__r, __x); __a.insert(__a.end(), __b.begin(), __b.end()); return __a; }\n"
    "consteval bool has_inaccessible_nonstatic_data_members(info __r, access_context __x) { return nonstatic_data_members_of(__r, access_context::unchecked()).size() != nonstatic_data_members_of(__r, __x).size(); }\n"
    "consteval bool has_inaccessible_bases(info __r, access_context __x) { return bases_of(__r, access_context::unchecked()).size() != bases_of(__r, __x).size(); }\n"
    "consteval bool has_inaccessible_subobjects(info __r, access_context __x) { return has_inaccessible_bases(__r, __x) || has_inaccessible_nonstatic_data_members(__r, __x); }\n"
    "consteval info current_function(info __r = __builtin_rxx_scope()) { if (!is_function(__r)) __RXX_THROW(exception(u8\"not in a function\", ^^current_function)); return __r; }\n"
    "consteval info current_class(info __r = __builtin_rxx_scope()) { if (is_function(__r)) __r = parent_of(__r); if (!is_type(__r)) __RXX_THROW(exception(u8\"not in a class\", ^^current_class)); return __r; }\n"
    "consteval info current_namespace(info __r = __builtin_rxx_scope()) { while (!is_namespace(__r)) __r = parent_of(__r); return __r; }\n"
    "consteval vector<info> annotations_of_with_type(info __r, info __t) { if (!is_type(__t)) __RXX_THROW(exception(u8\"a type is needed\", ^^annotations_of_with_type)); return __v(__m(^^annotations_of_with_type, __o_notes, __r, __t)); }\n",
    "template <class _R> concept reflection_range = ranges::input_range<_R> && same_as<ranges::range_value_t<_R>, info> && same_as<remove_cvref_t<ranges::range_reference_t<_R>>, info>;\n"
    "template <class _R> consteval vector<info> __l(_R &&__r) { vector<info> __a; for (auto &&__e : __r) __a.push_back(__e); return __a; }\n"
    "template <reflection_range _R = initializer_list<info>> consteval bool can_substitute(info __t, _R &&__r) { if (!is_template(__t)) __RXX_THROW(exception(u8\"a template is needed\", ^^can_substitute)); auto __a = __l(__r); return __m(^^can_substitute, __o_subst, __t, {}, __a.data(), __a.size(), \"\") >= 0; }\n"
    "template <reflection_range _R = initializer_list<info>> consteval info substitute(info __t, _R &&__r) { auto __a = __l(__r); return __i(__m(^^substitute, __o_subst, __t, {}, __a.data(), __a.size())); }\n"
    "template <class _T> requires is_copy_constructible_v<_T> consteval info reflect_constant(_T __v) { return __i(__m(^^reflect_constant, __o_reflect, ^^_T, {}, addressof(__v))); }\n"
    "template <class _T> requires (!is_function_v<remove_reference_t<_T>>) consteval info reflect_object(_T &__v) { return __i(__m(^^reflect_object, __o_thing, ^^_T, {}, addressof(__v))); }\n"
    "template <class _T> requires is_function_v<remove_reference_t<_T>> consteval info reflect_function(_T &__v) { return __i(__m(^^reflect_function, __o_thing, ^^_T, {}, (const void *)addressof(__v))); }\n"
    "template <class _T, class _U> consteval void __put(_T *__p, _U &__e) { if constexpr (is_array_v<_T>) { size_t __k = 0; for (auto &__x : __e) __put(&(*__p)[__k++], __x); } else construct_at(__p, __e); }\n"
    "template <class _T, class _U> consteval info __arr(vector<_U *> &__a, info __from) {\n"
    "    allocator<_T> __s; _T *__p = __a.empty() ? nullptr : __s.allocate(__a.size()); size_t __n = 0;\n"
    "    for (_U *__e : __a) { __put(__p + __n++, *__e); if constexpr (!is_array_v<_T>) delete __e; }\n"
    "    info __r = __i(__m(__from, __o_array, ^^_T, {}, __p, __n)); for (size_t __k = 0; __k < __n; __k++) destroy_at(__p + __k); if (__n) __s.deallocate(__p, __n); return __r;\n}\n"
    "template <ranges::input_range _R> consteval info reflect_constant_array(_R &&__r) { using _T = ranges::range_value_t<_R>; if constexpr (is_array_v<_T>) { vector<const _T *> __a; for (auto &__e : __r) __a.push_back(addressof(__e)); return __arr<_T>(__a, ^^reflect_constant_array); } else { vector<_T *> __a; for (auto &&__e : __r) __a.push_back(new _T(__e)); return __arr<_T>(__a, ^^reflect_constant_array); } }\n"
    "template <class> struct __e_t; template <> struct __e_t<char> {}; template <> struct __e_t<wchar_t> {}; template <> struct __e_t<char8_t> {}; template <> struct __e_t<char16_t> {}; template <> struct __e_t<char32_t> {};\n"
    "consteval bool __lit(const void *__p) { return __rxx_meta(__o_strlit, {}, {}, __p); }\n"
    "template <ranges::input_range _R> consteval info reflect_constant_string(_R &&__r) {\n"
    "    using _T = ranges::range_value_t<_R>; static_assert(is_integral_v<_T> && sizeof(__e_t<_T>), \"characters are needed\"); vector<_T *> __a; for (auto &&__e : __r) __a.push_back(new _T(__e));\n"
    "    if constexpr (is_array_v<remove_cvref_t<_R>>) if (__a.size() && !*__a.back()) { delete __a.back(); __a.pop_back(); }\n"
    "    __a.push_back(new _T()); return __arr<_T>(__a, ^^reflect_constant_string);\n}\n"
    "struct data_member_options {\n"
    "    struct __Name {\n"
    "        template <class _T> requires constructible_from<u8string, _T> consteval __Name(_T &&__n) { u8string __u((_T &&)__n); __s.assign(__u.begin(), __u.end()); }\n"
    "        template <class _T> requires constructible_from<string, _T> consteval __Name(_T &&__n) : __s((_T &&)__n) {}\n"
    "        string __s; info __x = {};\n    };\n"
    "    optional<__Name> name; optional<int> alignment = {}; optional<int> bit_width = {}; bool no_unique_address = false; vector<info> annotations = {};\n};\n"
    "consteval info data_member_spec(info __t, data_member_options __o) {\n"
    "    vector<long long> __n{__o.alignment ? *__o.alignment ? *__o.alignment : -1 : 0, __o.bit_width ? *__o.bit_width : -1, __o.no_unique_address};\n"
    "    if (__o.bit_width && *__o.bit_width < 0) __RXX_THROW(exception(u8\"the width is negative\", ^^data_member_spec));\n"
    "    for (info __a : __o.annotations) __n.push_back(__builtin_bit_cast(long long, constant_of(__a)));\n"
    "    return __i(__m(^^data_member_spec, __o_spec, __t, {}, __o.name ? __o.name->__s.c_str() : nullptr, __n.size(), __n.data()));\n}\n"
    "template <reflection_range _R = initializer_list<info>> consteval info define_aggregate(info __t, _R &&__r) { auto __a = __l(__r); return __i(__m(^^define_aggregate, __o_define, __t, {}, __a.data(), __a.size())); }\n",
    /* the type traits: through those of the library, which are found by name when they are used */
    "consteval info __q(const char *__n, initializer_list<info> __a, info __from) {\n"
    "    info __t = __i(__m(__from, __o_std, {}, {}, __n)); return __i(__m(__from, __o_subst, __t, {}, __a.begin(), __a.size()));\n}\n"
    "consteval info __q(const char *__n, vector<info> __a, info __from) {\n"
    "    info __t = __i(__m(__from, __o_std, {}, {}, __n)); return __i(__m(__from, __o_subst, __t, {}, __a.data(), __a.size()));\n}\n"
    "#define __Mb(n, v) consteval bool n(info __t) { return extract<bool>(__q(#v, {__t}, ^^n)); }\n"
    "#define __Mt(n) __Mb(is_##n##_type, is_##n##_v)\n"
    "__Mt(void) __Mt(null_pointer) __Mt(integral) __Mt(floating_point) __Mt(array) __Mt(pointer) __Mt(lvalue_reference) __Mt(rvalue_reference) __Mt(member_object_pointer) __Mt(member_function_pointer) __Mt(enum) __Mt(union) __Mt(class)\n"
    "__Mt(function) __Mt(reference) __Mt(arithmetic) __Mt(fundamental) __Mt(object) __Mt(scalar) __Mt(compound) __Mt(member_pointer) __Mt(const) __Mt(volatile) __Mt(trivially_copyable) __Mt(standard_layout) __Mt(empty)\n"
    "__Mt(polymorphic) __Mt(abstract) __Mt(final) __Mt(aggregate) __Mt(signed) __Mt(unsigned) __Mt(bounded_array) __Mt(unbounded_array) __Mt(default_constructible) __Mt(copy_constructible)\n"
    "__Mt(move_constructible) __Mt(copy_assignable) __Mt(move_assignable) __Mt(swappable) __Mt(destructible) __Mt(trivially_default_constructible) __Mt(trivially_copy_constructible) __Mt(trivially_move_constructible)\n"
    "__Mt(trivially_copy_assignable) __Mt(trivially_move_assignable) __Mt(trivially_destructible) __Mt(nothrow_default_constructible) __Mt(nothrow_copy_constructible) __Mt(nothrow_move_constructible)\n"
    "__Mt(nothrow_copy_assignable) __Mt(nothrow_move_assignable) __Mt(nothrow_swappable) __Mt(nothrow_destructible) __Mt(scoped_enum) __Mt(implicit_lifetime)\n"
    "__Mb(has_virtual_destructor, has_virtual_destructor_v) __Mb(has_unique_object_representations, has_unique_object_representations_v)\n"
    "consteval bool is_reflection_type(info __t) { if (!is_type(__t)) __RXX_THROW(exception(u8\"a type is needed\", ^^is_reflection_type)); return dealias(__q(\"remove_cv_t\", {__t}, ^^is_reflection_type)) == dealias(^^info); }\n"
    "#undef __Mb\n#undef __Mt\n"
    "#define __Mt(n) consteval bool is_##n##_type(info __t, info __u) { return extract<bool>(__q(\"is_\" #n \"_v\", {__t, __u}, ^^is_##n##_type)); }\n"
    "__Mt(assignable) __Mt(swappable_with) __Mt(trivially_assignable) __Mt(nothrow_assignable) __Mt(nothrow_swappable_with) __Mt(same) __Mt(base_of) __Mt(virtual_base_of) __Mt(convertible) __Mt(nothrow_convertible)\n"
    "__Mt(layout_compatible) __Mt(pointer_interconvertible_base_of)\n#undef __Mt\n"
    "consteval bool reference_constructs_from_temporary(info __t, info __u) { return extract<bool>(__q(\"reference_constructs_from_temporary_v\", {__t, __u}, ^^reference_constructs_from_temporary)); }\n"
    "consteval bool reference_converts_from_temporary(info __t, info __u) { return extract<bool>(__q(\"reference_converts_from_temporary_v\", {__t, __u}, ^^reference_converts_from_temporary)); }\n",
    "template <class _R> consteval vector<info> __cons(info __t, _R &&__r) { auto __a = __l(__r); __a.insert(__a.begin(), __t); return __a; }\n"
    "#define __Mt(n) template <reflection_range _R = initializer_list<info>> consteval bool is_##n##_type(info __t, _R &&__r) { return extract<bool>(__q(\"is_\" #n \"_v\", __cons(__t, __r), ^^is_##n##_type)); }\n"
    "__Mt(constructible) __Mt(trivially_constructible) __Mt(nothrow_constructible) __Mt(invocable) __Mt(nothrow_invocable)\n#undef __Mt\n"
    "#define __Mt(n) template <reflection_range _R = initializer_list<info>> consteval bool is_##n##_type(info __t, info __u, _R &&__r) { return extract<bool>(__q(\"is_\" #n \"_v\", __cons(__t, __cons(__u, __r)), ^^is_##n##_type)); }\n"
    "__Mt(invocable_r) __Mt(nothrow_invocable_r)\n#undef __Mt\n"
    "consteval size_t rank(info __t) { return extract<size_t>(__q(\"rank_v\", {__t}, ^^rank)); }\n"
    "consteval size_t extent(info __t, unsigned __n = 0) { return extract<size_t>(__q(\"extent_v\", {__t, reflect_constant(__n)}, ^^extent)); }\n"
    "#define __Mt(n) consteval info n(info __t) { return dealias(__q(#n \"_t\", {__t}, ^^n)); }\n"
    "__Mt(remove_const) __Mt(remove_volatile) __Mt(remove_cv) __Mt(add_const) __Mt(add_volatile) __Mt(add_cv) __Mt(remove_reference) __Mt(add_lvalue_reference) __Mt(add_rvalue_reference) __Mt(make_signed) __Mt(make_unsigned)\n"
    "__Mt(remove_extent) __Mt(remove_all_extents) __Mt(remove_pointer) __Mt(add_pointer) __Mt(remove_cvref) __Mt(decay) __Mt(underlying_type) __Mt(unwrap_reference) __Mt(unwrap_ref_decay)\n#undef __Mt\n"
    "template <reflection_range _R = initializer_list<info>> consteval info common_type(_R &&__r) { return dealias(__q(\"common_type_t\", __l(__r), ^^common_type)); }\n"
    "template <reflection_range _R = initializer_list<info>> consteval info common_reference(_R &&__r) { return dealias(__q(\"common_reference_t\", __l(__r), ^^common_reference)); }\n"
    "template <reflection_range _R = initializer_list<info>> consteval info invoke_result(info __t, _R &&__r) { return dealias(__q(\"invoke_result_t\", __cons(__t, __r), ^^invoke_result)); }\n"
    "consteval size_t tuple_size(info __t) { return extract<size_t>(__q(\"tuple_size_v\", {__t}, ^^tuple_size)); }\n"
    "consteval size_t variant_size(info __t) { return extract<size_t>(__q(\"variant_size_v\", {__t}, ^^variant_size)); }\n"
    "consteval info tuple_element(size_t __n, info __t) { return dealias(__q(\"tuple_element_t\", {reflect_constant(__n), __t}, ^^tuple_element)); }\n"
    "consteval info variant_alternative(size_t __n, info __t) { return dealias(__q(\"variant_alternative_t\", {reflect_constant(__n), __t}, ^^variant_alternative)); }\n"
    "consteval strong_ordering type_order(info __t, info __u) { return extract<strong_ordering>(__q(\"type_order_v\", {__t, __u}, ^^type_order)); }\n"
    "#if __cpp_lib_is_structural\nconsteval bool is_structural_type(info __t) { return extract<bool>(__q(\"is_structural_v\", {__t}, ^^is_structural_type)); }\n#endif\n"
    "}\n",
    "#define __Mt(T) consteval bool is_string_literal(const T *__p) { return meta::__lit(__p); }\n__Mt(char) __Mt(wchar_t) __Mt(char8_t) __Mt(char16_t) __Mt(char32_t)\n#undef __Mt\n"
    "template <ranges::input_range _R> consteval const ranges::range_value_t<_R> *define_static_string(_R &&__r) { return meta::extract<const ranges::range_value_t<_R> *>(meta::reflect_constant_string(__r)); }\n"
    "template <ranges::input_range _R> consteval auto define_static_array(_R &&__r) {\n"
    "    using _T = ranges::range_value_t<_R>; auto __a = meta::reflect_constant_array(__r); auto __n = meta::extent(meta::type_of(__a)); auto __p = __n ? meta::extract<const _T *>(__a) : nullptr;\n"
    "    if constexpr (requires { typename bool_constant<(ranges::size(__r), true)>; }) return span<const _T, ranges::size(__r)>(__p, __n); else return span<const _T>(__p, __n);\n}\n"
    "template <class _T> consteval const remove_cvref_t<_T> *define_static_object(_T &&__t) {\n"
    "    using _U = remove_cvref_t<_T>;\n"
    "    if constexpr (is_class_v<_U> || is_union_v<_U>) return addressof(meta::extract<const _U &>(meta::reflect_constant((_T &&)__t)));\n"
    "    else if constexpr (is_array_v<_U>) return addressof(meta::extract<const _U &>(meta::reflect_constant_array(__t)));\n"
    "    else return define_static_array(span(addressof(__t), 1)).data();\n}\n"
    "}\n#undef __RXX_THROW\n#endif\n"
};

/* The text of the header name, if it belongs to the C++ compiler. */
static const char *RCC_xheader(RCC_State *S, const char *name, int len) {
    RCC_Buf b = {0};
    const char *s;
    size_t i;
    if (len != 4 || memcmp(name, "meta", 4) || !RCC_CXX(S)) return NULL;
    for (i = 0; i < sizeof RCC_metatext / sizeof *RCC_metatext; i++) RCC_puts(S, &b, RCC_metatext[i]);
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n - 1);
    free(b.p);
    return s;
}

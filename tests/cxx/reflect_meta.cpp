/* flags: -std=c++26 -freflection */
#include <cstdio>
#include <array>
#include <meta>
#include <string>
#include <string_view>
#include <vector>
/* what the header <meta> is for: code that looks at itself */
namespace meta = std::meta;
constexpr auto ctx = meta::access_context::unchecked();

enum class Color { red, green = 5, blue };
template <class E> constexpr std::string_view name_of(E e) {
    template for (constexpr auto c : std::define_static_array(meta::enumerators_of(^^E))) if (e == [: c :]) return meta::identifier_of(c);
    return "?";
}
template <class E> constexpr bool parse(std::string_view s, E &e) {
    template for (constexpr auto c : std::define_static_array(meta::enumerators_of(^^E))) if (meta::identifier_of(c) == s) { e = [: c :]; return true; }
    return false;
}

struct Point { int x; double y; std::string label; };
struct Base { int id; };
class Shape : public Base { int hidden = 42; public: Point at; Color c; Shape(int i, Point p, Color k) : Base{i}, at(p), c(k) {} };

void print(int i) { std::printf("%d", i); }
void print(double d) { std::printf("%.1f", d); }
void print(const std::string &s) { std::printf("\"%s\"", s.c_str()); }
void print(Color c) { std::printf("%s", std::string(name_of(c)).c_str()); }
template <class T> requires std::is_class_v<T> void print(const T &t) {
    bool first = true;
    std::printf("{");
    template for (constexpr auto b : std::define_static_array(meta::bases_of(^^T, ctx))) { std::printf("%s", first ? "" : ", "); first = false; print(static_cast<const typename [: meta::type_of(b) :] &>(t)); }
    template for (constexpr auto m : std::define_static_array(meta::nonstatic_data_members_of(^^T, ctx))) {
        std::printf("%s%s: ", first ? "" : ", ", meta::identifier_of(m).data());
        first = false;
        print(t.[: m :]);
    }
    std::printf("}");
}

/* a struct of arrays from an array of structs */
struct Particle { float mass; int charge; };
template <class T, std::size_t N> struct SoaOf {
    struct type;
    consteval {
        std::vector<meta::info> v;
        for (meta::info m : meta::nonstatic_data_members_of(^^T, ctx))
            v.push_back(meta::data_member_spec(meta::substitute(^^std::array, {meta::type_of(m), meta::reflect_constant(N)}), {.name = meta::identifier_of(m)}));
        meta::define_aggregate(^^type, v);
    }
};

struct Opt { [[=1]] int verbose; [[=2, =3L]] bool quiet; int plain; };
consteval int notes(meta::info r) { int n = 0; for (auto a : meta::annotations_of(r)) if (meta::type_of(a) == ^^int) n += meta::extract<int>(a); return n; }

template <class... T> struct List {};
int twice(int a, int b = 2) { return a * b; }
template <class T> T var = T(6);

consteval bool throws(meta::info r) { try { (void)meta::identifier_of(r); } catch (const meta::exception &) { return true; } return false; }

int main() {
    std::printf("%s %s %s\n", name_of(Color::green).data(), name_of(Color(6)).data(), name_of(Color(9)).data());
    Color c{};
    bool blue = parse("blue", c), pink = parse("pink", c);
    std::printf("%d %d %d\n", blue, int(c), pink);
    print(Shape{7, {1, 2.5, "here"}, Color::green});
    std::printf("\n");

    SoaOf<Particle, 4>::type s{};
    s.mass[2] = 1.5f;
    s.charge[3] = -1;
    std::printf("%d %.1f %d\n", (int)sizeof s, s.mass[2], s.charge[3]);

    std::printf("%d %d %d\n", notes(^^Opt::verbose), notes(^^Opt::quiet), notes(^^Opt::plain));
    static_assert(meta::substitute(^^List, {^^int, ^^char}) == ^^List<int, char>);
    static_assert((meta::template_of(^^List<int>) == ^^List) && meta::template_arguments_of(^^List<int, char>).size() == 2);
    static_assert(meta::can_substitute(^^List, {^^int}) && !meta::can_substitute(^^SoaOf, {^^int}));
    static_assert((meta::parent_of(^^Point::x) == ^^Point) && (meta::parent_of(^^Point) == ^^::));
    static_assert((meta::type_of(^^twice) == ^^int(int, int)) && (meta::return_type_of(^^twice) == ^^int));
    static_assert(meta::identifier_of(meta::parameters_of(^^twice)[1]) == "b" && meta::has_default_argument(meta::parameters_of(^^twice)[1]));
    static_assert(meta::is_private(meta::nonstatic_data_members_of(^^Shape, ctx)[0]));
    static_assert(meta::nonstatic_data_members_of(^^Shape, meta::access_context::current()).size() == 2);
    static_assert(meta::offset_of(^^Particle::charge).bytes == 4 && meta::size_of(^^Particle) == 8);
    static_assert(throws(^^int) && !throws(^^Color));
    static_assert(meta::is_enumerator(^^Color::red) && meta::is_scoped_enum_type(^^Color) && !meta::is_type(^^twice));
    std::printf("%d %d\n", [: meta::reflect_constant(41) :] + 1, [: meta::substitute(^^var, {^^int}) :]);

    constexpr const char *txt = std::define_static_string(std::string("made ") + "here");
    constexpr auto squares = std::define_static_array([] { std::vector<int> v; for (int i = 0; i < 5; i++) v.push_back(i * i); return v; }());
    std::printf("%s %d %d\n", txt, (int)squares.size(), squares[4]);
}

/* parses JSON text into a tree of values, changes it and writes it again */
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
struct Value;
using Array = std::vector<Value>;
using Object = std::map<std::string, Value>;
struct Value { std::variant<std::nullptr_t, bool, double, std::string, std::unique_ptr<Array>, std::unique_ptr<Object>> v; };
struct Parser {
    const char *p, *end;
    void space() { while (p < end && (*p == ' ' || *p == '\n')) p++; }
    char peek() { space(); if (p == end) throw std::runtime_error("unexpected end"); return *p; }
    void expect(char c) { if (peek() != c) throw std::runtime_error(std::string("expected ") + c); p++; }
    std::string text() {
        std::string s;
        expect('"');
        while (*p != '"') { if (*p == '\\') p++; s += *p++; }
        p++;
        return s;
    }
    Value value() {
        switch (peek()) {
        case '{': {
            auto o = std::make_unique<Object>();
            p++;
            if (peek() != '}') do { std::string k = text(); expect(':'); (*o)[std::move(k)] = value(); } while (peek() == ',' && p++);
            expect('}');
            return {std::move(o)};
        }
        case '[': {
            auto a = std::make_unique<Array>();
            p++;
            if (peek() != ']') do a->push_back(value()); while (peek() == ',' && p++);
            expect(']');
            return {std::move(a)};
        }
        case '"': return {text()};
        case 't': p += 4; return {true};
        case 'f': p += 5; return {false};
        case 'n': p += 4; return {nullptr};
        default: { char *e; double d = std::strtod(p, &e); if (e == p) throw std::runtime_error("bad value"); p = e; return {d}; }
        }
    }
};
static void write(const Value &v, std::string &o) {
    struct Out {
        std::string &o;
        void operator()(std::nullptr_t) { o += "null"; }
        void operator()(bool b) { o += b ? "true" : "false"; }
        void operator()(double d) { o += std::to_string((long)d); }
        void operator()(const std::string &s) { o += '"'; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } o += '"'; }
        void operator()(const std::unique_ptr<Array> &a) { char c = '['; if (a->empty()) o += c; for (const Value &e : *a) { o += c; write(e, o); c = ','; } o += ']'; }
        void operator()(const std::unique_ptr<Object> &m) { char c = '{'; if (m->empty()) o += c; for (const auto &e : *m) { o += c; (*this)(e.first); o += ':'; write(e.second, o); c = ','; } o += '}'; }
    };
    std::visit(Out{o}, v.v);
}
int main() {
    std::string in = "[";
    for (int i = 0; i < 6000; i++) {
        if (i) in += ", ";
        in += "{\"id\": " + std::to_string(i) + ", \"name\": \"item \\\"" + std::to_string(i * 7919 % 1000) + "\\\"\", \"tags\": [\"a\", \"bc\", true, null], \"size\": {\"w\": " + std::to_string(i % 17) + ", \"h\": 12}}";
    }
    in += "]";
    std::size_t n = 0;
    unsigned h = 0;
    for (int round = 0; round < 3; round++) {
        Parser p{in.data(), in.data() + in.size()};
        Value v = p.value();
        std::string out;
        write(v, out);
        n += out.size();
        for (char c : out) h = h * 33 + (unsigned char)c;
        in = out;
    }
    int bad = 0;
    try { Parser p{"[1, }", nullptr}; p.end = p.p + 5; p.value(); } catch (const std::runtime_error &) { bad++; }
    std::printf("%zu %u %d\n", n, h, bad);
}

/* std::string: append, find, substr, compare, and words counted in a map */
#include <cstdio>
#include <map>
#include <string>
#include <vector>
int main() {
    std::string text;
    unsigned x = 3, h = 0;
    for (int i = 0; i < 60000; i++) {
        x = x * 1664525u + 1013904223u;
        for (unsigned v = x >> 20 | 1; v; v /= 5) text += (char)('a' + v % 5);
        text += x >> 31 ? ' ' : '\n';
    }
    std::map<std::string, int> words;
    std::vector<std::string> list;
    for (std::size_t p = 0, q; p < text.size(); p = q + 1) {
        q = text.find_first_of(" \n", p);
        if (q == std::string::npos) q = text.size();
        std::string w = text.substr(p, q - p);
        if (++words[w] == 1) list.push_back(w + "-" + std::to_string(p));
    }
    for (const auto &w : words) h = h * 31 + (unsigned)w.first.size() * w.second;
    for (const auto &w : list) for (char c : w) h = h * 33 + (unsigned char)c;
    std::printf("%u %zu %zu\n", h, words.size(), text.size());
}

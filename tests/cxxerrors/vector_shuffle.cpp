/* error: invalid index of __builtin_shufflevector */
typedef int V4 __attribute__((vector_size(16)));
int main() { V4 a = {}; V4 b = __builtin_shufflevector(a, a, 0, 1, 2, 8); }

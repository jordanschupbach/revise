/* error: __vector */
typedef int V4 __attribute__((vector_size(16)));
typedef int V2 __attribute__((vector_size(8)));
int main() { V4 a = {}; V2 b = {}; V4 c = a + b; }

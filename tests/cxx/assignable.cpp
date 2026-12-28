extern "C" int printf(const char *, ...);
struct A {
    int n;
};
int main() {
    printf("%d%d%d%d%d\n", __is_assignable(A *&, A * &&), __is_assignable(A *&, A *), __is_assignable(int *&, int *&&),
           __is_assignable(int *&, long), __is_assignable(void *&, A *));
}

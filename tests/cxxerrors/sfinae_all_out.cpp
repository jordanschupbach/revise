/* error: 'f(int) */
template <class T, class = typename T::type> void f(T);
int main() { f(1); }

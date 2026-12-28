/* error: call of 'f' is ambiguous */
void f(int, double);
void f(double, int);
int main() { f(1, 1); }

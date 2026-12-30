/* error: the parameter 'a' is used in a default argument */
int a = 3;
int f(int a, int b = a) { return b; }
int main() { return f(1); }

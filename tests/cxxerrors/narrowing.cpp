/* error: narrowing conversion from 'double' to 'int' */
int main() { double d = 1.5; int a[] = {d}; return a[0]; }

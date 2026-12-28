/* error: cannot bind 'int' rvalue */
int main() { int &r = 5; return r; }

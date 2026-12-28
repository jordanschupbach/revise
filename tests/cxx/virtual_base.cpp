extern "C" int printf(const char *, ...);
struct Base {
    virtual ~Base() { printf("~Base\n"); }
    virtual const char *nm() const { return "Base"; }
};
struct D1 : virtual Base {
    int d1 = 1;
    const char *nm() const override { return "D1"; }
};
struct D2 : virtual Base {
    int d2 = 2;
};
struct DD : D1, D2 {
    int dd = 3;
    const char *nm() const override { return "DD"; }
    ~DD() { printf("~DD\n"); }
};
int main() {
    Base *h = new DD;
    printf("%s\n", h->nm());
    delete h;
    return 0;
}

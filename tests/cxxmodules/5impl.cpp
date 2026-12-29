module;
#include <cstdio>
module shape.core;
int Circle::id() { return Base::id() + r; }
int use(Box<int> b) { return b.get(); }
int priv() { return base_value; }
ops::V ops::make(int i) { return V{i}; }
int fam(int x) { return x; }
static struct Q { Q() { printf("impl %d\n", initorder); } } q;

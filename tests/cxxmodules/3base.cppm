export module base;
export int base_value = 40;
export struct Base { virtual int id() { return base_value; } };
export template <class T> struct Box { T v; T get() const { return detail(v); } T detail(T t) const { return t + bump; } static constexpr int bump = 1; };
export template <class T> concept Small = sizeof(T) <= 4;
int basepriv = 3;

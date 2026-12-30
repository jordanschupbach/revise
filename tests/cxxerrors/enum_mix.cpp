/* flags: -std=c++26 */
/* error: no operator '+' for 'A' and 'B' */
enum A { a }; enum B { b }; int x = a + b;

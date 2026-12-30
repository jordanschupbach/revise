/* flags: -std=c++26 */
/* error: index 2 is outside of the parameter pack */
template <class... T> using At = T...[2]; At<int, char> x;

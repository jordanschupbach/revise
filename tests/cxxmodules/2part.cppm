export module shape.core:part;
export struct Part { int w = 2; };
int partpriv() { return 21; }
export int initorder = partpriv();

#include <malloc.h>
#include <new>

void* operator new(size_t size) throw() { return malloc(size); }
void* operator new[](size_t size) throw() { return malloc(size); }
void operator delete(void* p) throw() { free(p); }
void operator delete[](void* p) throw() { free(p); }

// The newer versions of g++ call these ones, with the size of what they delete.
void operator delete(void* p, size_t) throw() { free(p); }
void operator delete[](void* p, size_t) throw() { free(p); }

const std::nothrow_t std::nothrow = std::nothrow_t();

extern "C" void __cxa_pure_virtual() {}

#include <stdio.h>
#include <errno.h>
#undef stdin
#undef stdout
#undef stderr
extern "C" FILE *stdin = nullptr;
extern "C" FILE *stdout = nullptr;
extern "C" FILE *stderr = nullptr;
extern "C" int getifaddrs(void **) { errno = ENOSYS; return -1; }
extern "C" void freeifaddrs(void *) {}

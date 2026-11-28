
#ifndef UBENCH_MINGW_SHIM_H_INCLUDED
#define UBENCH_MINGW_SHIM_H_INCLUDED

#if (defined(__MINGW32__) || defined(__MINGW64__)) && !defined(_MSC_VER)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

typedef LARGE_INTEGER ubench_large_integer;

#endif

#endif

/*
 * bk_cpu_time.h - process CPU time counter (nanoseconds, monotonic).
 *
 * Portability:
 *   Windows : GetProcessTimes() (user + kernel, in 100 ns units).
 *             NOTE: the OS timer granularity is ~15.6 ms, so this counter is
 *             only meaningful for benchmarks that run for tens of ms.
 *   POSIX   : clock_gettime(CLOCK_PROCESS_CPUTIME_ID).
 *
 * Why not wall clock? b63's built-in "time" counter already measures wall
 * clock. This counter reports CPU time actually consumed, which excludes
 * time spent sleeping or waiting on I/O.
 */
#ifndef BENCHKIT_BK_CPU_TIME_H_INCLUDED
#define BENCHKIT_BK_CPU_TIME_H_INCLUDED

#include <stdint.h>

#if defined(_WIN32)

#include <windows.h>

B63_COUNTER(cpu_time) {
  FILETIME create_time, exit_time, kernel_time, user_time;
  ULARGE_INTEGER kernel_100ns, user_100ns;

  if (!GetProcessTimes(GetCurrentProcess(), &create_time, &exit_time,
                       &kernel_time, &user_time)) {
    return 0;
  }
  kernel_100ns.LowPart = kernel_time.dwLowDateTime;
  kernel_100ns.HighPart = kernel_time.dwHighDateTime;
  user_100ns.LowPart = user_time.dwLowDateTime;
  user_100ns.HighPart = user_time.dwHighDateTime;

  /* FILETIME is in 100 ns units -> convert to ns. */
  return (int64_t)((kernel_100ns.QuadPart + user_100ns.QuadPart) * 100);
}

#else /* POSIX */

#include <time.h>

B63_COUNTER(cpu_time) {
  struct timespec ts;
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) {
    return 0;
  }
  return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

#endif

#endif /* BENCHKIT_BK_CPU_TIME_H_INCLUDED */

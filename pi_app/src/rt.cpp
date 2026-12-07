/* rt (rt.h 참고) */
#include "rt.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

double mono_now(void)
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

void sleep_until(double t)
{
    timespec ts;
    double sec = std::floor(t);
    ts.tv_sec = static_cast<time_t>(sec);
    ts.tv_nsec = static_cast<long>((t - sec) * 1e9);
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
}

int cpu_count(void)
{
    const long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? static_cast<int>(n) : 1;
}

bool pin_current_thread(int first, int last)
{
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    for (int i = first; i <= last; i++) {
        CPU_SET(i, &cpus);
    }
    const int rc = pthread_setaffinity_np(pthread_self(), sizeof(cpus), &cpus);
    if (rc != 0) {
        (void)fprintf(stderr, "[rt] pin to cpu %d-%d failed: %s\n", first, last, strerror(rc));
        return false;
    }
    return true;
}

bool set_current_thread_fifo(int prio)
{
    sched_param sp{};
    sp.sched_priority = prio;
    const int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) {
        (void)fprintf(stderr, "[rt] SCHED_FIFO %d failed: %s (sudo 또는 CAP_SYS_NICE 필요)\n", prio, strerror(rc));
        return false;
    }
    return true;
}

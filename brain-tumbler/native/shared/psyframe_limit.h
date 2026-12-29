#pragma once

/* Presentation pacing. A zero limit leaves the renderer untouched. */
#include <stdlib.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#include <errno.h>
#endif

#ifdef __cplusplus
#define PSYFRAME_THREAD_LOCAL thread_local
#else
#define PSYFRAME_THREAD_LOCAL _Thread_local
#endif

static inline int psyframe_limit_value(const char *value) {
    if (!value) return 0;
    if (value[0] == '6' && value[1] == '0' && !value[2]) return 60;
    if (value[0] == '1' && value[1] == '2' && value[2] == '0' && !value[3]) return 120;
    if (value[0] == '1' && value[1] == '4' && value[2] == '4' && !value[3]) return 144;
    if (value[0] == '2' && value[1] == '4' && value[2] == '0' && !value[3]) return 240;
    return 0;
}

static inline double psyframe_now(void) {
#ifdef _WIN32
    LARGE_INTEGER ticks, frequency;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return (double)ticks.QuadPart / (double)frequency.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1000000000.0;
#endif
}

static inline void psyframe_wait(double seconds) {
    if (seconds <= 0) return;
#ifdef _WIN32
    /* A high-resolution waitable timer avoids changing the system timer resolution. */
    struct Timer {
        HANDLE handle;
        Timer() : handle(CreateWaitableTimerExW(NULL, NULL, 0x00000002, TIMER_ALL_ACCESS)) {
            if (!handle) handle = CreateWaitableTimerW(NULL, TRUE, NULL);
        }
        ~Timer() { if (handle) CloseHandle(handle); }
    };
    static thread_local Timer timer;
    if (timer.handle) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)ceil(seconds * 10000000.0);
        if (SetWaitableTimer(timer.handle, &due, 0, NULL, NULL, FALSE)) {
            WaitForSingleObject(timer.handle, INFINITE);
            return;
        }
    }
    Sleep((DWORD)ceil(seconds * 1000.0));
#else
    struct timespec delay;
    delay.tv_sec = (time_t)seconds;
    delay.tv_nsec = (long)((seconds - (double)delay.tv_sec) * 1000000000.0);
    while (nanosleep(&delay, &delay) && errno == EINTR) {}
#endif
}

/* Keep deadlines on the same clock grid so timer oversleep is recovered on
 * the next frame. A long stall or a rate change starts a fresh interval. */
typedef struct PsyFrameSchedule {
    double next;
    int fps;
} PsyFrameSchedule;

static inline double psyframe_deadline_at(PsyFrameSchedule *schedule, int fps, double now) {
    if (fps <= 0) {
        schedule->next = 0;
        schedule->fps = 0;
        return now;
    }
    const double interval = 1.0 / (double)fps;
    if (schedule->fps != fps || !schedule->next || now >= schedule->next + interval) {
        schedule->fps = fps;
        schedule->next = now + interval;
        return now;
    }
    const double deadline = schedule->next;
    schedule->next += interval;
    return deadline;
}

/* Called once per displayed frame on the render thread. */
static inline void psyframe_limit_at(int fps) {
    PSYFRAME_THREAD_LOCAL static PsyFrameSchedule schedule = {0, 0};
    if (fps <= 0) {
        schedule.next = 0;
        schedule.fps = 0;
        return;
    }
    double now = psyframe_now();
    const double deadline = psyframe_deadline_at(&schedule, fps, now);
    while (now < deadline) {
        psyframe_wait(deadline - now);
        now = psyframe_now();
    }
}

static inline void psyframe_limit(void) {
    PSYFRAME_THREAD_LOCAL static int fps = -1;
    if (fps < 0) fps = psyframe_limit_value(getenv("PSY_FRAME_LIMIT"));
    psyframe_limit_at(fps);
}

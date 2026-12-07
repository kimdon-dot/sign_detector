/* rt: 시계 · 코어 지정 · 실시간 우선순위 (Linux) */
#ifndef RT_H
#define RT_H

/* 단조 시계 [s] (예전 mono_time_sec과 같음) */
double mono_now(void);
/* 단조 시계 기준 절대 시각 t [s]까지 잠 (신호로 깨어나도 다시 잠) */
void sleep_until(double t);
/* 온라인 코어 수 */
int cpu_count(void);
/* 부른 스레드를 코어 first~last에 묶음. 이후 이 스레드가 만드는 스레드가 물려받음 */
bool pin_current_thread(int first, int last);
/* 부른 스레드를 SCHED_FIFO prio로. 권한(CAP_SYS_NICE)이 없으면 false */
bool set_current_thread_fifo(int prio);

#endif

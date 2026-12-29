// One thread: the worker runs when the test calls it and leaves by Idle.
#pragma once
#include <cstdint>
typedef int BaseType_t;
typedef void* TaskHandle_t;
struct Sem { bool mutex; bool given; };
typedef Sem* SemaphoreHandle_t;
struct Idle {};
#define pdTRUE 1
#define portMAX_DELAY 0xFFFFFFFFu
#define tskNO_AFFINITY 0x7FFFFFFF
extern void (*g_worker)(void*);

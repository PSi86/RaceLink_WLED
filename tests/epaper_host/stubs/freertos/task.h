#pragma once
#include "FreeRTOS.h"
inline BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char*, uint32_t, void*, int, TaskHandle_t* h, BaseType_t) {
  g_worker = fn; *h = (TaskHandle_t)fn; return pdTRUE;
}

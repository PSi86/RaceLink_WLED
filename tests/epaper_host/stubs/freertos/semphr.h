#pragma once
#include "FreeRTOS.h"
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new Sem{true, false}; }
inline SemaphoreHandle_t xSemaphoreCreateBinary() { return new Sem{false, false}; }
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { s->given = true; return pdTRUE; }
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t s, uint32_t) {
  if (s->mutex) return pdTRUE;
  if (!s->given) throw Idle{};
  s->given = false; return pdTRUE;
}

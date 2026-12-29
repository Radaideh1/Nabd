// SPDX-License-Identifier: GPL-3.0-or-later
// Tasks, queues, semaphores and software timers of FreeRTOS, as the ESP32 has them.
// The machine does the work, these are only the names. One tick is a millisecond.

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
typedef void *TaskHandle_t;
typedef void *QueueHandle_t;
typedef void *SemaphoreHandle_t;
typedef void *TimerHandle_t;
typedef void (*TaskFunction_t)(void *);
typedef void (*TimerCallbackFunction_t)(TimerHandle_t);

#define pdFALSE 0
#define pdTRUE 1
#define pdFAIL 0
#define pdPASS 1
#define errQUEUE_FULL 0
#define errQUEUE_EMPTY 0
#define portMAX_DELAY 0xFFFFFFFFUL
#define portTICK_PERIOD_MS 1U
#define portTICK_RATE_MS 1U
#define configTICK_RATE_HZ 1000
#define configMAX_PRIORITIES 25
#define configMINIMAL_STACK_SIZE 768
#define tskIDLE_PRIORITY 0
#define tskNO_AFFINITY 0x7FFFFFFF
#define PRO_CPU_NUM 0
#define APP_CPU_NUM 1
#define configASSERT(x) do { if (!(x)) __fail("configASSERT() found that something is missing. Was it created?"); } while (0)
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTICKS_TO_MS(ticks) ((uint32_t)(ticks))

// --- Tasks ---

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t function, const char *name, uint32_t stack, void *parameter, UBaseType_t priority, TaskHandle_t *handle, BaseType_t core) {
  return __taskCreate(function, name, stack, parameter, priority, handle, core);
}
BaseType_t xTaskCreate(TaskFunction_t function, const char *name, uint32_t stack, void *parameter, UBaseType_t priority, TaskHandle_t *handle) {
  return __taskCreate(function, name, stack, parameter, priority, handle, tskNO_AFFINITY);
}
void vTaskDelete(TaskHandle_t task) { __taskChange(task, 3, 0); }
void vTaskSuspend(TaskHandle_t task) { __taskChange(task, 1, 0); }
void vTaskResume(TaskHandle_t task) { __taskChange(task, 2, 0); }
BaseType_t xTaskResumeFromISR(TaskHandle_t task) { __taskChange(task, 2, 0); return pdTRUE; }
void vTaskPrioritySet(TaskHandle_t task, UBaseType_t priority) { __taskChange(task, 0, priority); }
UBaseType_t uxTaskPriorityGet(TaskHandle_t task) { return __taskInfo(task, 0); }
UBaseType_t uxTaskGetNumberOfTasks() { return __taskInfo(NULL, 2); }
TaskHandle_t xTaskGetCurrentTaskHandle() { return (TaskHandle_t)__taskInfo(NULL, 3); }
const char *pcTaskGetName(TaskHandle_t task) { return __taskName(task); }
BaseType_t xPortGetCoreID() { return __taskInfo(NULL, 1); }

void vTaskDelay(TickType_t ticks) { __taskDelay(ticks); }
TickType_t xTaskGetTickCount() { return millis(); }
TickType_t xTaskGetTickCountFromISR() { return millis(); }
BaseType_t xTaskDelayUntil(TickType_t *last, TickType_t period) {
  *last += period;
  int32_t left = *last - millis();
  if (left <= 0) return pdFALSE;
  __taskDelay(left);
  return pdTRUE;
}
void vTaskDelayUntil(TickType_t *last, TickType_t period) { xTaskDelayUntil(last, period); }
void taskYIELD() { __taskDelay(0); }
void portYIELD() { __taskDelay(0); }
void portYIELD_FROM_ISR(BaseType_t woken = pdTRUE) { } // the machine looks after each interrupt anyway

struct portMUX_TYPE {
  int count;
};
#define portMUX_INITIALIZER_UNLOCKED {0}
void portMUX_INITIALIZE(portMUX_TYPE *mux) { }
void portENTER_CRITICAL(portMUX_TYPE *mux = NULL) { __critical(true); }
void portEXIT_CRITICAL(portMUX_TYPE *mux = NULL) { __critical(false); }
void portENTER_CRITICAL_ISR(portMUX_TYPE *mux = NULL) { __critical(true); }
void portEXIT_CRITICAL_ISR(portMUX_TYPE *mux = NULL) { __critical(false); }
void taskENTER_CRITICAL(portMUX_TYPE *mux = NULL) { __critical(true); }
void taskEXIT_CRITICAL(portMUX_TYPE *mux = NULL) { __critical(false); }

// --- Notifications ---

enum eNotifyAction { eNoAction, eSetBits, eIncrement, eSetValueWithOverwrite, eSetValueWithoutOverwrite };

BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action) { return __notify(task, value, action); }
BaseType_t xTaskNotifyGive(TaskHandle_t task) { return __notify(task, 0, eIncrement); }
BaseType_t xTaskNotifyFromISR(TaskHandle_t task, uint32_t value, eNotifyAction action, BaseType_t *woken) {
  if (woken) *woken = pdTRUE;
  return __notify(task, value, action);
}
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t *woken) { xTaskNotifyFromISR(task, 0, eIncrement, woken); }
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) { return __notifyTake(clear, ticks); }
BaseType_t xTaskNotifyWait(uint32_t clearBefore, uint32_t clearAfter, uint32_t *value, TickType_t ticks) { return __notifyWait(clearBefore, clearAfter, value, ticks); }

// --- Queues ---

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize) { return __queueCreate(length, itemSize, 0, 0); }
void vQueueDelete(QueueHandle_t queue) { __queueDelete(queue); }
BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t ticks) { return __queuePut(queue, item, 0, ticks); }
BaseType_t xQueueSendToBack(QueueHandle_t queue, const void *item, TickType_t ticks) { return __queuePut(queue, item, 0, ticks); }
BaseType_t xQueueSendToFront(QueueHandle_t queue, const void *item, TickType_t ticks) { return __queuePut(queue, item, 1, ticks); }
BaseType_t xQueueOverwrite(QueueHandle_t queue, const void *item) { return __queuePut(queue, item, 2, 0); }
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t ticks) { return __queueTake(queue, item, 0, ticks); }
BaseType_t xQueuePeek(QueueHandle_t queue, void *item, TickType_t ticks) { return __queueTake(queue, item, 1, ticks); }
BaseType_t xQueueReset(QueueHandle_t queue) { __queueInfo(queue, 2); return pdPASS; }
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue) { return __queueInfo(queue, 0); }
UBaseType_t uxQueueMessagesWaitingFromISR(QueueHandle_t queue) { return __queueInfo(queue, 0); }
UBaseType_t uxQueueSpacesAvailable(QueueHandle_t queue) { return __queueInfo(queue, 1); }
BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken) {
  if (woken) *woken = pdTRUE;
  return __queuePut(queue, item, 0, 0);
}
BaseType_t xQueueSendToBackFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken) { return xQueueSendFromISR(queue, item, woken); }
BaseType_t xQueueOverwriteFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken) {
  if (woken) *woken = pdTRUE;
  return __queuePut(queue, item, 2, 0);
}
BaseType_t xQueueReceiveFromISR(QueueHandle_t queue, void *item, BaseType_t *woken) {
  if (woken) *woken = pdTRUE;
  return __queueTake(queue, item, 0, 0);
}

// --- Semaphores: queues without values ---

SemaphoreHandle_t xSemaphoreCreateBinary() { return __queueCreate(1, 0, 1, 0); }
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t most, UBaseType_t first) { return __queueCreate(most, 0, 1, first); }
SemaphoreHandle_t xSemaphoreCreateMutex() { return __queueCreate(1, 0, 2, 1); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return __queueCreate(1, 0, 3, 1); }
void vSemaphoreDelete(SemaphoreHandle_t semaphore) { __queueDelete(semaphore); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticks) { return __queueTake(semaphore, NULL, 0, ticks); }
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore) { return __queuePut(semaphore, NULL, 0, 0); }
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t semaphore, TickType_t ticks) { return __queueTake(semaphore, NULL, 0, ticks); }
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t semaphore) { return __queuePut(semaphore, NULL, 0, 0); }
UBaseType_t uxSemaphoreGetCount(SemaphoreHandle_t semaphore) { return __queueInfo(semaphore, 0); }
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t semaphore, BaseType_t *woken) {
  if (woken) *woken = pdTRUE;
  return __queuePut(semaphore, NULL, 0, 0);
}
BaseType_t xSemaphoreTakeFromISR(SemaphoreHandle_t semaphore, BaseType_t *woken) { return __queueTake(semaphore, NULL, 0, 0); }

// --- Software timers ---

struct __SoftTimer {
  TimerCallbackFunction_t call;
  void *id;
  TickType_t period;
  int alarm;
  bool repeats, active;
};
void __softTimerCalls(void *p) {
  __SoftTimer *t = (__SoftTimer *)p;
  if (!t->repeats) t->active = false;
  t->call(p);
}
TimerHandle_t xTimerCreate(const char *name, TickType_t period, BaseType_t repeats, void *id, TimerCallbackFunction_t call) {
  __SoftTimer *t = new __SoftTimer;
  t->call = call;
  t->id = id;
  t->period = period;
  t->alarm = -1;
  t->repeats = repeats;
  t->active = false;
  return t;
}
BaseType_t xTimerStart(TimerHandle_t timer, TickType_t ticks) {
  __SoftTimer *t = (__SoftTimer *)timer;
  t->alarm = __alarm(t->alarm, __softTimerCalls, timer, t->period * 1000000LL, t->repeats);
  t->active = true;
  return pdPASS;
}
BaseType_t xTimerReset(TimerHandle_t timer, TickType_t ticks) { return xTimerStart(timer, ticks); }
BaseType_t xTimerStop(TimerHandle_t timer, TickType_t ticks) {
  __SoftTimer *t = (__SoftTimer *)timer;
  __alarmStop(t->alarm);
  t->active = false;
  return pdPASS;
}
BaseType_t xTimerChangePeriod(TimerHandle_t timer, TickType_t period, TickType_t ticks) {
  ((__SoftTimer *)timer)->period = period;
  return xTimerStart(timer, ticks);
}
BaseType_t xTimerDelete(TimerHandle_t timer, TickType_t ticks) {
  __alarmDelete(((__SoftTimer *)timer)->alarm);
  delete (__SoftTimer *)timer;
  return pdPASS;
}
BaseType_t xTimerIsTimerActive(TimerHandle_t timer) { return ((__SoftTimer *)timer)->active; }
void *pvTimerGetTimerID(TimerHandle_t timer) { return ((__SoftTimer *)timer)->id; }
void vTimerSetTimerID(TimerHandle_t timer, void *id) { ((__SoftTimer *)timer)->id = id; }

#pragma once
// Two tasks share the panel and SMS modem state (see main.cpp):
//   - the alarm task: owns the panel driver and the modem, higher priority
//   - loop(): web page, MQTT, HomeKit, display, console - works on a copy of the panel state
// Hold an AlarmLock while touching anything both use. Keep it short: never across network,
// flash or delay() - the alarm task waits meanwhile. The mutex has priority inheritance.

#ifdef ARDUINO
#include <Arduino.h>

class AlarmLock {
 public:
  AlarmLock() { xSemaphoreTakeRecursive(mutex(), portMAX_DELAY); }
  ~AlarmLock() { xSemaphoreGiveRecursive(mutex()); }
  AlarmLock(const AlarmLock&) = delete;
  AlarmLock& operator=(const AlarmLock&) = delete;

 private:
  static SemaphoreHandle_t mutex() {
    static StaticSemaphore_t storage;
    static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutexStatic(&storage);
    return m;
  }
};
#else  // PC tests
#include <mutex>
class AlarmLock {
 public:
  AlarmLock() { mutex().lock(); }
  ~AlarmLock() { mutex().unlock(); }

 private:
  static std::recursive_mutex& mutex() {
    static std::recursive_mutex m;
    return m;
  }
};
#endif

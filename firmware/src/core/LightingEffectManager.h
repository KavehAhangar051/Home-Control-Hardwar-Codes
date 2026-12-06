#ifndef LIGHTING_EFFECT_MANAGER_H
#define LIGHTING_EFFECT_MANAGER_H

#include <Arduino.h>
#include <AchaemenidConfigProtocol.h>
#include <AppEvents.h>
#include <Core/Async/Executor.h>
#include <Optimization/CompilerTraits.h>
#include <PinManager.h>
#include <Timer/Optimization/TimerAsm.h>
#include <stdint.h>

namespace uniuno {

/**
 * @brief Non-blocking, event-driven autonomous lighting effect engine for ESP32.
 *
 * Uses the custom `uniuno::Executor` Future scheduler (hardware CCOUNT fast-gate,
 * zero-heap static SBO slot, 0% CPU when idle) and fixed-phase deadline tracking:
 *  - LIGHT_EFFECT_BLINK (0): Digital/binary toggling on strict phase grid `intervalMs`
 *  - LIGHT_EFFECT_FADE  (1): Smooth integer linear fade (peak -> min -> peak) on PWM pins
 */
class LightingEffectManager {
public:
  using StateChangedCallback = void (*)(int pin, bool state, int16_t analogValue, uint8_t resolution,
                                        bool syncCloudflare, bool isPeriodicTick);
  using EffectStatusCallback = void (*)(int pin, bool active, LightingEffectType effectType);

  LightingEffectManager() = default;

  void begin(PinManager* pinMgr, Executor* exec, StateChangedCallback onPinState, EffectStatusCallback onEffectStatus) {
    _pinManager = pinMgr;
    _executor = exec;
    _onPinState = onPinState;
    _onEffectStatus = onEffectStatus;
  }

  HOT_PATH FORCE_INLINE bool hasActive() const { return _activeCount > 0; }

  bool startBatch(const LightingEffectCommandEvent& cmd);
  bool startPin(int pin, LightingEffectType type, uint16_t intervalMs, uint8_t repeatCount, uint16_t durationSec,
                uint8_t minPercent, uint8_t maxPercent, LightingEffectEndBehavior endBehavior);
  void stopPin(int pin, bool applyEndBehavior, LightingEffectEndBehavior overrideEnd = LIGHT_EFFECT_END_RESTORE);
  void stopAll(bool applyEndBehavior, LightingEffectEndBehavior overrideEnd = LIGHT_EFFECT_END_RESTORE);

  HOT_PATH void process();

private:
  struct Slot {
    int8_t pin = -1;
    uint8_t effectType = LIGHT_EFFECT_BLINK;
    uint8_t endBehavior = LIGHT_EFFECT_END_RESTORE;
    uint8_t repeatLimit = 0;
    uint16_t halfStepsDone = 0;
    uint16_t originalDuty = 0;
    uint16_t minDuty = 0;
    uint16_t maxDuty = 0;
    uint16_t lastAppliedDuty = 0xFFFF;
    uint16_t intervalMs = DEFAULT_EFFECT_INTERVAL_MS;
    uint32_t startedAtMs = 0;
    uint32_t nextStepAtMs = 0;
    uint32_t durationMs = 0;
    bool active : 1;
    bool originalState : 1;
    bool currentPhaseOn : 1;

    void reset() {
      pin = -1;
      effectType = LIGHT_EFFECT_BLINK;
      endBehavior = LIGHT_EFFECT_END_RESTORE;
      repeatLimit = 0;
      halfStepsDone = 0;
      originalDuty = 0;
      minDuty = 0;
      maxDuty = 0;
      lastAppliedDuty = 0xFFFF;
      intervalMs = DEFAULT_EFFECT_INTERVAL_MS;
      startedAtMs = 0;
      nextStepAtMs = 0;
      durationMs = 0;
      active = false;
      originalState = false;
      currentPhaseOn = false;
    }

    Slot() { reset(); }
  };

  int findSlotByPin(int pin) const;
  int allocateSlot(int pin);
  void finishSlot(Slot& slot, bool applyEndBehavior, LightingEffectEndBehavior endOverride);
  void applyHardwareBlink(Slot& slot, bool on, bool notifyRemote, bool isPeriodicTick);
  void applyHardwareFadeDuty(Slot& slot, uint16_t duty);
  uint32_t computeNextDelayMs(uint32_t now) const;
  void syncAsyncWorker(uint32_t now);
  HOT_PATH AsyncResult<void> pollAsyncTask();

  Slot _slots[ACHAEMENID_MAX_LIGHTING_EFFECT_SLOTS];
  PinManager* _pinManager = nullptr;
  Executor* _executor = nullptr;
  TaskHandle _taskHandle{};
  StateChangedCallback _onPinState = nullptr;
  EffectStatusCallback _onEffectStatus = nullptr;
  uint8_t _activeCount = 0;
};

} // namespace uniuno

#endif // LIGHTING_EFFECT_MANAGER_H

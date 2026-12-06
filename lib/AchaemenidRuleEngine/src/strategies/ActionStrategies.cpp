#include "ActionStrategies.h"
#include "../evaluators/ConditionEvaluator.h"
#include <Utilities/logging.h>
#include <AppEvents.h>
#include <Optimization/CompilerTraits.h>

namespace uniuno {
namespace rules {

/**
 * @brief Helper to update physical pin state (digital or analog PWM) and dispatch state change event.
 */
HOT_PATH static void applyState(int targetPin, bool stateToApply, int16_t analogValue, RuleContext& ctx) {
  if (ctx.pinManager == nullptr) return;

  // Normal rule transition cancels any active lighting effect on this pin without overriding the new target state.
  if (ctx.eventBus != nullptr) {
    LightingEffectCommandEvent stopFx = LightingEffectCommandEvent::stopSingle(targetPin, false);
    ctx.eventBus->dispatch(stopFx);
  }

  // An independent automation transition supersedes any Dashboard auto-off timer.
  uniuno::TimerHandle autoOff = ctx.pinManager->getTimerIdByPin(targetPin);
  if (autoOff.isActive()) autoOff.cancel();
  ctx.pinManager->setTimerIdByPin(targetPin, uniuno::TimerHandle());

  bool applied = false;
  if (analogValue >= 0) {
    if (!ctx.pinManager->isAnalogOutputPin(targetPin)) {
      WARNINGF("[Rule] Rejected PWM action: GPIO %d is not an analog output segment", targetPin);
      return;
    }
    applied = ctx.pinManager->setPinAnalogValue(targetPin, static_cast<uint16_t>(analogValue));
  } else {
    applied = ctx.pinManager->setPinState(targetPin, stateToApply);
  }

  if (applied) {
    if (ctx.eventBus != nullptr) {
      const bool actualState = ctx.pinManager->getPinState(targetPin);
      const int16_t actualAnalog = ctx.pinManager->getPinAnalogValue(targetPin);
      const uint8_t actualRes = ctx.pinManager->getPinPwmResolution(targetPin);
      PinStateChangedEvent changed{targetPin,    actualState, true, PinStateChangeOrigin::Automation,
                                   actualAnalog, actualRes};
      ctx.eventBus->dispatch(changed);
    }
  } else {
    WARNINGF("[Rule] Action failed: target GPIO %d is not registered as an output segment", targetPin);
  }
}

/**
 * @brief Resolve a signed step against the current PWM duty of an analog output.
 */
static int16_t resolveAnalogStepValue(PinManager* pinManager, int targetPin, int16_t stepDelta,
                                        RuleAnalogStepUnit stepUnit, bool& stateToApply) {
  if (pinManager == nullptr || !pinManager->isAnalogOutputPin(targetPin)) return RULE_ANALOG_VALUE_UNSET;

  const uint8_t resolution = pinManager->getPinPwmResolution(targetPin);
  if (resolution == 0 || resolution > 12) return RULE_ANALOG_VALUE_UNSET;

  const uint16_t maxDuty = static_cast<uint16_t>((1UL << resolution) - 1UL);
  if (maxDuty == 0) return RULE_ANALOG_VALUE_UNSET;

  int currentDuty = pinManager->getPinAnalogValue(targetPin);
  if (currentDuty < 0) currentDuty = 0;
  if (currentDuty > maxDuty) currentDuty = maxDuty;

  int nextDuty = currentDuty;
  if (stepUnit == RULE_ANALOG_STEP_RAW) {
    nextDuty += stepDelta;
  } else {
    const int currentPercent = (currentDuty * 100 + (maxDuty / 2)) / maxDuty;
    int nextPercent = currentPercent + stepDelta;
    if (nextPercent < 0) nextPercent = 0;
    if (nextPercent > 100) nextPercent = 100;
    nextDuty = (nextPercent * maxDuty + 50) / 100;
  }

  if (nextDuty < 0) nextDuty = 0;
  if (nextDuty > maxDuty) nextDuty = maxDuty;
  stateToApply = nextDuty > 0;
  return static_cast<int16_t>(nextDuty);
}

static void dispatchLightingEffectTrigger(int targetPin, const RuleEffectConfig& effectCfg, uint16_t durationSec,
                                        RuleContext& ctx) {
  if (ctx.pinManager == nullptr || ctx.eventBus == nullptr) return;

  uniuno::TimerHandle autoOff = ctx.pinManager->getTimerIdByPin(targetPin);
  if (autoOff.isActive()) autoOff.cancel();
  ctx.pinManager->setTimerIdByPin(targetPin, uniuno::TimerHandle());

  LightingEffectCommandEvent evt = LightingEffectCommandEvent::startSingle(targetPin, effectCfg, durationSec);
  ctx.eventBus->dispatch(evt);
}

/**
 * @brief Shared helper to schedule a deferred rule action timer (used by AFTER_DELAY and FOR_DURATION).
 *        Eliminates duplicate lambda instantiations in Flash while keeping hot-path code compact.
 */
static void scheduleDeferredRuleAction(RuleContext& ctx, int targetPin, bool stateToApply, int16_t analogValue,
                                       int actDelay, RuleAnalogMode analogMode = RULE_ANALOG_MODE_SET,
                                       int16_t stepDelta = 0, RuleAnalogStepUnit stepUnit = RULE_ANALOG_STEP_PERCENT,
                                       bool powerToggle = false) {
  ctx.pinManager->setPendingRuleActionState(targetPin, stateToApply);
  ctx.pinManager->setPendingRuleActionAnalogValue(targetPin, analogValue);
  uniuno::TimerHandle newTimer = ctx.appTimer->setTimeout(
      [ctx, targetPin, stateToApply, analogValue, analogMode, stepDelta, stepUnit, powerToggle]() mutable {
        if (ctx.pinManager != nullptr) {
          ctx.pinManager->setRuleActionTimerIdByPin(targetPin, uniuno::TimerHandle());
          ctx.pinManager->setPendingRuleActionAnalogValue(targetPin, RULE_ANALOG_VALUE_UNSET);
        }

        bool resolvedState = stateToApply;
        int16_t resolvedAnalog = analogValue;
        if (analogMode == RULE_ANALOG_MODE_STEP) {
          resolvedAnalog = resolveAnalogStepValue(ctx.pinManager, targetPin, stepDelta, stepUnit, resolvedState);
          if (resolvedAnalog < 0) return;
        } else if (analogMode == RULE_ANALOG_MODE_POWER) {
          if (ctx.pinManager == nullptr || !ctx.pinManager->isAnalogOutputPin(targetPin)) return;
          resolvedState = powerToggle ? !ctx.pinManager->getPinState(targetPin) : stateToApply;
          resolvedAnalog = RULE_ANALOG_VALUE_UNSET;
        }

        applyState(targetPin, resolvedState, resolvedAnalog, ctx);
      },
      actDelay * 1000);
  ctx.pinManager->setRuleActionTimerIdByPin(targetPin, newTimer);
}

/**
 * @brief Execute a RuleAction with direct dispatch (no vtable overhead).
 *
 * @param act The rule action definition containing target pin, state/value, delay, and action type.
 * @param sourcePin The pin that triggered the action.
 * @param ctx System context providing timers, event bus, and pin manager.
 */
HOT_PATH void ActionExecutor::execute(const RuleAction& act, int sourcePin, RuleContext& ctx) {
  if (UNLIKELY(act.targetPin < 0 || ctx.pinManager == nullptr)) return;
  if (!ConditionEvaluator::evaluateAll(act.conditions, act.conditionCount, act.conditionLogic, ctx.pinManager)) {
    return;
  }
  executeUnchecked(act, sourcePin, ctx);
}

HOT_PATH bool ActionExecutor::executeMatchingHold(const RuleAction* actions, int count, int matchHoldTime,
                                                  int sourcePin, RuleContext& ctx) {
  if (UNLIKELY(actions == nullptr || count <= 0 || ctx.pinManager == nullptr)) return false;

  const int safeCount = (count <= MAX_RULE_ACTIONS_PER_SIDE) ? count : MAX_RULE_ACTIONS_PER_SIDE;
  uint16_t passMask = 0;

  // Phase 1: Evaluate all matching actions against the pre-execution pin snapshot
  // so earlier actions in the batch cannot alter conditions seen by sibling actions.
  for (int i = 0; i < safeCount; ++i) {
    if (actions[i].requiredHoldTime == matchHoldTime &&
        ConditionEvaluator::evaluateAll(actions[i].conditions, actions[i].conditionCount, actions[i].conditionLogic,
                                        ctx.pinManager)) {
      passMask |= static_cast<uint16_t>(1U << i);
    }
  }

  if (passMask == 0) return false;

  // Phase 2: Dispatch all actions whose guard conditions passed
  for (int i = 0; i < safeCount; ++i) {
    if ((passMask & static_cast<uint16_t>(1U << i)) != 0U) {
      executeUnchecked(actions[i], sourcePin, ctx);
    }
  }

  return true;
}

HOT_PATH void ActionExecutor::executeUnchecked(const RuleAction& act, int sourcePin, RuleContext& ctx) {
  (void)sourcePin;
  if (UNLIKELY(act.targetPin < 0 || ctx.pinManager == nullptr)) return;

  const int tPin = act.targetPin;
  bool aState = act.actionState;
  int16_t aVal = act.targetValue;
  const int actDelay = act.delay;

  const bool originalState = ctx.pinManager->getPinState(tPin);
  const int16_t originalAnalog = ctx.pinManager->getPinAnalogValue(tPin);

  if (act.analogMode == RULE_ANALOG_MODE_STEP) {
    if (!ctx.pinManager->isAnalogOutputPin(tPin)) {
      WARNINGF("[Rule] Rejected step action: GPIO %d is not an analog output segment", tPin);
      return;
    }
    aVal = resolveAnalogStepValue(ctx.pinManager, tPin, act.targetValue, act.stepUnit, aState);
    if (aVal < 0) return;
  } else if (act.analogMode == RULE_ANALOG_MODE_POWER) {
    if (!ctx.pinManager->isAnalogOutputPin(tPin)) {
      WARNINGF("[Rule] Rejected power action: GPIO %d is not an analog output segment", tPin);
      return;
    }
    aState = act.powerToggle ? !originalState : act.actionState;
    aVal = RULE_ANALOG_VALUE_UNSET;
  }

  // Clear any existing rule action timer for the target pin
  if (ctx.appTimer != nullptr) {
    uniuno::TimerHandle existingTimer = ctx.pinManager->getRuleActionTimerIdByPin(tPin);
    if (existingTimer.isActive()) {
      existingTimer.cancel();
      ctx.pinManager->setRuleActionTimerIdByPin(tPin, uniuno::TimerHandle());
    }
  }

  if (act.analogMode == RULE_ANALOG_MODE_EFFECT) {
    const RuleEffectConfig fxCfg = act.effect;
    if (act.actionType == ACTION_AFTER_DELAY && ctx.appTimer != nullptr && actDelay > 0 && actDelay <= 60) {
      uniuno::TimerHandle delayedFx = ctx.appTimer->setTimeout(
          [ctx, tPin, fxCfg]() mutable {
            if (ctx.pinManager != nullptr) {
              ctx.pinManager->setRuleActionTimerIdByPin(tPin, uniuno::TimerHandle());
            }
            dispatchLightingEffectTrigger(tPin, fxCfg, 0, ctx);
          },
          actDelay * 1000);
      ctx.pinManager->setRuleActionTimerIdByPin(tPin, delayedFx);
    } else {
      const uint16_t durSec =
          (act.actionType == ACTION_FOR_DURATION && actDelay > 0 && actDelay <= 60) ? static_cast<uint16_t>(actDelay) : 0;
      dispatchLightingEffectTrigger(tPin, fxCfg, durSec, ctx);
    }
    return;
  }

  switch (act.actionType) {
  case ACTION_IMMEDIATE: {
    if (aVal >= 0) {
      INFOF("[Rule] Executing IMMEDIATE analog action: Set Pin %d to duty %d", tPin, aVal);
    } else {
      INFOF("[Rule] Executing IMMEDIATE action: Set Pin %d to %s", tPin, aState ? "HIGH" : "LOW");
    }
    applyState(tPin, aState, aVal, ctx);
    break;
  }

  case ACTION_AFTER_DELAY: {
    if (aVal >= 0) {
      INFOF("[Rule] Executing AFTER_DELAY analog action: Set Pin %d to duty %d after %ds", tPin, aVal, actDelay);
    } else {
      INFOF("[Rule] Executing AFTER_DELAY action: Set Pin %d to %s after %ds", tPin, aState ? "HIGH" : "LOW", actDelay);
    }
    if (ctx.appTimer != nullptr && actDelay > 0 && actDelay <= 60) {
      scheduleDeferredRuleAction(ctx, tPin, aState, aVal, actDelay, act.analogMode, act.targetValue, act.stepUnit,
                                 act.powerToggle);
    } else {
      applyState(tPin, aState, aVal, ctx);
    }
    break;
  }

  case ACTION_FOR_DURATION: {
    if (aVal >= 0) {
      INFOF("[Rule] Executing FOR_DURATION analog action: Set Pin %d to duty %d for %ds", tPin, aVal, actDelay);
    } else {
      INFOF("[Rule] Executing FOR_DURATION action: Set Pin %d to %s for %ds", tPin, aState ? "HIGH" : "LOW", actDelay);
    }
    applyState(tPin, aState, aVal, ctx); // Apply immediately
    if (ctx.appTimer != nullptr && actDelay > 0 && actDelay <= 60) {
      const bool analogTarget = ctx.pinManager->isAnalogOutputPin(tPin);
      const bool restorePrevious =
          analogTarget && (act.analogMode == RULE_ANALOG_MODE_STEP || act.analogMode == RULE_ANALOG_MODE_POWER);
      const bool reverseState = restorePrevious ? originalState : (analogTarget ? false : !aState);
      const int16_t reverseAnalog = analogTarget
                                        ? (restorePrevious && originalState ? originalAnalog : static_cast<int16_t>(0))
                                        : RULE_ANALOG_VALUE_UNSET;
      scheduleDeferredRuleAction(ctx, tPin, reverseState, reverseAnalog, actDelay);
    }
    break;
  }

  default:
    break;
  }
}

} // namespace rules
} // namespace uniuno

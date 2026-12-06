#include "AnalogRangeEvaluator.h"
#include "../strategies/ActionStrategies.h"
#include "ConditionEvaluator.h"
#include <Optimization/XtensaAnalogAsm.h>
#include <Utilities/logging.h>

namespace uniuno {
namespace rules {

AnalogRangeEvaluator::AnalogRangeEvaluator(RuleContext& ctx) : _ctx(ctx) {}

HOT_PATH uint8_t AnalogRangeEvaluator::evaluate(int sourcePin, uint16_t value, uint8_t resolution,
                                                const RuleConfig& rule) {
  if (UNLIKELY(!rule.active || rule.analogRangeCount == 0 || _ctx.pinManager == nullptr)) {
    return 0;
  }

  const uint8_t safeRes =
      (resolution >= MIN_ADC_RESOLUTION && resolution <= MAX_ADC_RESOLUTION) ? resolution : DEFAULT_ADC_RESOLUTION;
  const uint16_t maxScale = static_cast<uint16_t>((1UL << safeRes) - 1UL);
  const uint8_t count =
      (rule.analogRangeCount <= MAX_ANALOG_RANGE_RULES) ? rule.analogRangeCount : MAX_ANALOG_RANGE_RULES;

  const uint8_t prevMask = _ctx.pinManager->getAnalogRangeMaskByPin(sourcePin);
  uint8_t nextMask = 0;
  uint8_t triggered = 0;

  // First pass: compute the full range mask before evaluating any actions.
  for (uint8_t i = 0; i < count; ++i) {
    const AnalogRangeRule& range = rule.analogRanges[i];
    if (UNLIKELY(!range.enabled)) {
      continue;
    }

    const bool wasIn = ((prevMask >> i) & 1U) != 0U;
    const bool nowIn =
        uniuno::xtensa_asm::asm_range_eval(value, range.minValue, range.maxValue, range.hysteresis, maxScale, wasIn);
    if (nowIn) {
      nextMask |= static_cast<uint8_t>(1U << i);
    }
  }

  // Persist the new mask before dispatching actions to preserve cascade consistency.
  _ctx.pinManager->setAnalogRangeMaskByPin(sourcePin, nextMask);
  const uint8_t diffMask = static_cast<uint8_t>(prevMask ^ nextMask);
  if (LIKELY(diffMask == 0)) {
    return 0;
  }

  // Evaluate range-level guard conditions against one pre-action snapshot.
  uint8_t fireMask = 0;
  for (uint8_t i = 0; i < count; ++i) {
    if (((diffMask >> i) & 1U) == 0U) {
      continue;
    }
    const AnalogRangeRule& range = rule.analogRanges[i];
    if (UNLIKELY(!range.enabled)) {
      continue;
    }

    const bool entered = ((nextMask >> i) & 1U) != 0U;
    const uint8_t actionCount = entered ? range.enterActionCount : range.exitActionCount;
    if (actionCount == 0) {
      continue;
    }

    if (ConditionEvaluator::evaluateAll(range.conditions, range.conditionCount, range.conditionLogic,
                                        _ctx.pinManager)) {
      fireMask |= static_cast<uint8_t>(1U << i);
    }
  }

  // Execute each edge's ordered action batch only after all guards have been evaluated.
  for (uint8_t i = 0; i < count; ++i) {
    if (((fireMask >> i) & 1U) == 0U) {
      continue;
    }
    const AnalogRangeRule& range = rule.analogRanges[i];
    const bool entered = ((nextMask >> i) & 1U) != 0U;
    const AnalogRangeAction* actions = entered ? range.onEnterActions : range.onExitActions;
    const uint8_t rawCount = entered ? range.enterActionCount : range.exitActionCount;
    const uint8_t actionCount =
        rawCount <= MAX_ANALOG_RANGE_ACTIONS_PER_EDGE ? rawCount : MAX_ANALOG_RANGE_ACTIONS_PER_EDGE;

    INFOF("[AnalogRule] GPIO%d val=%u %s range[%u] [%u..%u] (hyst=%u) actions=%u", sourcePin,
          static_cast<unsigned int>(value), entered ? "ENTERED" : "EXITED", static_cast<unsigned int>(i),
          static_cast<unsigned int>(range.minValue), static_cast<unsigned int>(range.maxValue),
          static_cast<unsigned int>(range.hysteresis), static_cast<unsigned int>(actionCount));

    for (uint8_t actionIndex = 0; actionIndex < actionCount; ++actionIndex) {
      ActionExecutor::executeUnchecked(actions[actionIndex].toRuleAction(), sourcePin, _ctx);
    }
    if (actionCount > 0) {
      ++triggered;
    }
  }

  return triggered;
}

} // namespace rules
} // namespace uniuno

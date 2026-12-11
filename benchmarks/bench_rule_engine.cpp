// Benchmarks for the rule engine hot paths that run in the main loop: a wall button
// press/release driving relays and a dimmer, and ADC samples crossing multi-range rules.
#include <benchmark/benchmark.h>

#include <Arduino.h>
#include <PinManager.h>
#include <RuleEngine.h>
#include <Timer/Timer.h>

#include <memory>

#include "bench_fixtures.h"

namespace {

RuleAction immediateAction(int8_t targetPin, bool actionState, int16_t targetValue = RULE_ANALOG_VALUE_UNSET) {
  RuleAction action;
  action.targetPin = targetPin;
  action.requiredHoldTime = 0;
  action.actionState = actionState;
  action.actionType = ACTION_IMMEDIATE;
  action.delay = 0;
  action.targetValue = targetValue;
  return action;
}

AnalogRangeAction immediateRangeAction(int8_t targetPin, bool actionState,
                                       int16_t targetValue = RULE_ANALOG_VALUE_UNSET) {
  AnalogRangeAction action;
  action.reset();
  action.targetPin = targetPin;
  action.actionState = actionState;
  action.actionType = ACTION_IMMEDIATE;
  action.targetValue = targetValue;
  return action;
}

void BM_RuleEngine_ButtonPressRelease(benchmark::State& state) {
  mockHw().reset();
  bench::ScopedPinManager pm;
  uniuno::EventDispatcher bus;
  uniuno::Timer timer(uniuno::TimerFeatures(), millis, nullptr);
  bool dashboardOnline = true;

  pm->addSegment("relay_1", SegmentType::Output, 2);
  pm->addSegment("relay_2", SegmentType::Output, 5);
  pm->addSegment("relay_3", SegmentType::Output, 13);
  pm->addSegment("dimmer", SegmentType::AnalogOutput, 18, 0, RuleConfig(), 8, 5000);

  RuleConfig rule;
  rule.active = true;
  rule.highActionCount = 4;
  rule.highActions[0] = immediateAction(2, true);
  rule.highActions[1] = immediateAction(5, true);
  rule.highActions[2] = immediateAction(13, false);
  rule.highActions[3] = immediateAction(18, true, 200);
  rule.lowActionCount = 3;
  rule.lowActions[0] = immediateAction(2, false);
  rule.lowActions[1] = immediateAction(5, false);
  rule.lowActions[2] = immediateAction(18, true, 0);
  pm->addSegment("btn", SegmentType::Input, 4, 0, rule);

  RuleContext ctx{nullptr, &timer, nullptr, &bus, pm.get(), &dashboardOnline};
  RuleEngine engine(ctx);

  engine.handleInput(4, true, 0, rule);
  if (!pm->getPinState(2) || pm->getPinAnalogValue(18) != 200) {
    state.SkipWithError("button press actions did not run");
    return;
  }

  for (auto _ : state) {
    engine.handleInput(4, true, 0, rule);
    mockHw().fakeMillis += 120;
    engine.handleInput(4, false, 0, rule);
    mockHw().fakeMillis += 500;
    timer.tick();
  }
  if (pm->getPinAnalogValue(18) != 0 || pm->getPinState(2)) state.SkipWithError("button release actions did not run");
}
BENCHMARK(BM_RuleEngine_ButtonPressRelease);

void BM_RuleEngine_AnalogMultiRangeSweep(benchmark::State& state) {
  mockHw().reset();
  mockHw().analogValues[34] = 500;
  bench::ScopedPinManager pm;
  uniuno::EventDispatcher bus;
  uniuno::Timer timer(uniuno::TimerFeatures(), millis, nullptr);
  bool dashboardOnline = true;

  pm->addSegment("fan_pwm", SegmentType::AnalogOutput, 18, 0, RuleConfig(), 8, 5000);
  pm->addSegment("alarm_relay", SegmentType::Output, 2);
  pm->addSegment("range_indicator", SegmentType::Output, 4);

  RuleConfig rule;
  rule.active = true;
  rule.analogRangeCount = 3;
  const uint16_t bounds[3][2] = {{0, 1000}, {1500, 2500}, {3000, 4095}};
  const int16_t pwm[3] = {60, 150, 255};
  for (int i = 0; i < 3; ++i) {
    AnalogRangeRule& range = rule.analogRanges[i];
    range.minValue = bounds[i][0];
    range.maxValue = bounds[i][1];
    range.hysteresis = 50;
    range.enabled = true;
    range.enterActionCount = 2;
    range.onEnterActions[0] = immediateRangeAction(18, true, pwm[i]);
    range.onEnterActions[1] = immediateRangeAction(static_cast<int8_t>(i == 2 ? 2 : 4), true);
    range.exitActionCount = 1;
    range.onExitActions[0] = immediateRangeAction(static_cast<int8_t>(i == 2 ? 2 : 4), false);
  }
  pm->addSegment("sensor", SegmentType::AnalogInput, 34, 0, rule, DEFAULT_PWM_RESOLUTION, DEFAULT_PWM_FREQUENCY, 12,
                 100, 50, 0, 0);

  RuleContext ctx{nullptr, &timer, nullptr, &bus, pm.get(), &dashboardOnline};
  RuleEngine engine(ctx);
  int transitions = 0;
  auto onAnalog = [&](const AnalogInputChange& change, const RuleConfig& r) {
    if (change.rangeMaskChanged) {
      ++transitions;
      engine.handleAnalogInput(change, r);
    }
  };

  // One sweep visits every zone and the gaps between them, with enough samples per level
  // for the ADC filter to settle and report the range transition.
  static const int kLevels[] = {500, 1200, 2000, 2700, 3500, 2700, 2000, 1200};
  for (auto _ : state) {
    for (int level : kLevels) {
      mockHw().analogValues[34] = level;
      for (int sample = 0; sample < 8; ++sample) {
        mockHw().fakeMillis += 100;
        pm->processAnalogInputs(onAnalog);
      }
    }
  }
  if (transitions == 0) state.SkipWithError("no analog range transition was evaluated");
}
BENCHMARK(BM_RuleEngine_AnalogMultiRangeSweep);

} // namespace

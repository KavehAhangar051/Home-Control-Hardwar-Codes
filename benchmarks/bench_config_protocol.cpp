// Benchmarks for the configuration and rule protocols: the ESP_CFG_V2 text parser that runs
// on every /config/esp push and boot, and the binary rule codecs that MQTT and WebSocket
// rule updates go through.
#include <benchmark/benchmark.h>

#include <AchaemenidConfigProtocol.h>

#include <cstdlib>
#include <vector>

#include "bench_fixtures.h"

namespace {

void BM_ConfigProtocol_Parse(benchmark::State& state) {
  uniuno::AchaemenidConfigProtocol parser;
  const char* payload = bench::fullNodeConfig();
  // ParseResult holds MAX_SEGMENTS segments with their rules: keep it off the stack.
  std::vector<ParseResult> result(1);
  for (auto _ : state) {
    bool ok = parser.parse(payload, result[0]);
    benchmark::DoNotOptimize(ok);
    benchmark::ClobberMemory();
  }
  if (!result[0].success || result[0].count != 16) state.SkipWithError("unexpected parse result");
}
BENCHMARK(BM_ConfigProtocol_Parse);

struct StreamCounter {
  int segments = 0;
  int ruleActions = 0;
};

void countSegment(const SegmentConfig& segment, void* userData) {
  auto* counter = static_cast<StreamCounter*>(userData);
  counter->segments++;
  counter->ruleActions += segment.rule.highActionCount + segment.rule.lowActionCount + segment.rule.analogRangeCount;
}

void BM_ConfigProtocol_ParseStream(benchmark::State& state) {
  uniuno::AchaemenidConfigProtocol parser;
  const char* payload = bench::fullNodeConfig();
  ConfigHeaderResult header;
  StreamCounter counter;
  for (auto _ : state) {
    counter = StreamCounter();
    bool ok = parser.parseStream(payload, &header, countSegment, &counter);
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(counter);
  }
  if (counter.segments != 16) state.SkipWithError("unexpected segment count");
}
BENCHMARK(BM_ConfigProtocol_ParseStream);

// One OPCODE_UPDATE_RULE_ANALOG (0x0B) action:
// target, hold (i32), state, type, delay (i32), analog value (i16).
void pushDigitalAction(std::vector<uint8_t>& frame, uint8_t targetPin, int32_t holdSec, bool actionState,
                       uint8_t actionType, int32_t delaySec, int16_t targetValue) {
  frame.push_back(targetPin);
  bench::pushI32LE(frame, holdSec);
  frame.push_back(actionState ? 1 : 0);
  frame.push_back(actionType);
  bench::pushI32LE(frame, delaySec);
  bench::pushI16LE(frame, targetValue);
}

void BM_RuleCodec_ParseBinaryRuleUpdate(benchmark::State& state) {
  std::vector<uint8_t> frame{uniuno::binary_protocol::OPCODE_UPDATE_RULE_ANALOG, 4, 4};
  pushDigitalAction(frame, 2, 0, true, ACTION_IMMEDIATE, 0, RULE_ANALOG_VALUE_UNSET);
  pushDigitalAction(frame, 18, RULE_TRIGGER_DOUBLE_CLICK, true, ACTION_IMMEDIATE, 0, 200);
  pushDigitalAction(frame, 5, 3, true, ACTION_AFTER_DELAY, 5, RULE_ANALOG_VALUE_UNSET);
  pushDigitalAction(frame, 14, 10, true, ACTION_FOR_DURATION, 60, RULE_ANALOG_VALUE_UNSET);
  frame.push_back(2);
  pushDigitalAction(frame, 2, 0, false, ACTION_IMMEDIATE, 0, RULE_ANALOG_VALUE_UNSET);
  pushDigitalAction(frame, 18, 0, false, ACTION_IMMEDIATE, 0, 0);

  int inputPin = -1;
  std::vector<RuleConfig> rule(1);
  for (auto _ : state) {
    bool ok = uniuno::rule_codec::parseBinaryRuleUpdate(frame.data(), frame.size(), inputPin, rule[0]);
    benchmark::DoNotOptimize(ok);
    benchmark::ClobberMemory();
  }
  if (inputPin != 4 || rule[0].highActionCount != 4 || rule[0].lowActionCount != 2) {
    state.SkipWithError("unexpected rule decode");
  }
}
BENCHMARK(BM_RuleCodec_ParseBinaryRuleUpdate);

// One 0x14 range action: target, flags (state | type << 1), delay, analog value (i16).
void pushRangeAction(std::vector<uint8_t>& frame, uint8_t targetPin, bool actionState, uint8_t actionType,
                     uint8_t delaySec, int16_t targetValue) {
  frame.push_back(targetPin);
  frame.push_back(static_cast<uint8_t>((actionState ? 0x01U : 0x00U) | ((actionType & 0x03U) << 1)));
  frame.push_back(delaySec);
  bench::pushI16LE(frame, targetValue);
}

void pushRange(std::vector<uint8_t>& frame, uint16_t minValue, uint16_t maxValue, uint16_t hysteresis) {
  bench::pushU16LE(frame, minValue);
  bench::pushU16LE(frame, maxValue);
  bench::pushU16LE(frame, hysteresis);
  frame.push_back(0x01); // enabled
  frame.push_back(2);    // entry actions
  frame.push_back(1);    // exit actions
  frame.push_back(0);    // no guard conditions
  pushRangeAction(frame, 18, true, ACTION_IMMEDIATE, 0, 128);
  pushRangeAction(frame, 2, true, ACTION_AFTER_DELAY, 3, RULE_ANALOG_VALUE_UNSET);
  pushRangeAction(frame, 18, false, ACTION_IMMEDIATE, 0, 0);
}

void BM_RuleCodec_ParseBinaryAnalogRangeUpdate(benchmark::State& state) {
  std::vector<uint8_t> frame{uniuno::binary_protocol::OPCODE_UPDATE_ANALOG_RANGE_RULES_V3, 34, 4};
  pushRange(frame, 0, 1000, 40);
  pushRange(frame, 1500, 2500, 50);
  pushRange(frame, 2800, 3500, 30);
  pushRange(frame, 3600, 4095, 60);

  int inputPin = -1;
  std::vector<RuleConfig> rule(1);
  for (auto _ : state) {
    bool ok = uniuno::rule_codec::parseBinaryAnalogRangeUpdate(frame.data(), frame.size(), inputPin, rule[0]);
    benchmark::DoNotOptimize(ok);
    benchmark::ClobberMemory();
  }
  if (inputPin != 34 || rule[0].analogRangeCount != 4) state.SkipWithError("unexpected range decode");
}
BENCHMARK(BM_RuleCodec_ParseBinaryAnalogRangeUpdate);

} // namespace

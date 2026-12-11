// Benchmarks for PinManager: applying a parsed configuration, the state JSON sent to the
// dashboard after each change, and the pin write path used by rules and remote commands.
#include <benchmark/benchmark.h>

#include <Arduino.h>
#include <AchaemenidConfigProtocol.h>
#include <ConfigApplier.h>
#include <PinManager.h>

#include <memory>
#include <vector>

#include "bench_fixtures.h"

namespace {

void seedAdcInputs() {
  mockHw().reset();
  mockHw().analogValues[34] = 3000;
  mockHw().analogValues[35] = 500;
  mockHw().analogValues[36] = 1024;
  mockHw().analogValues[39] = 2000;
}

const ParseResult& parsedFullNode() {
  static std::unique_ptr<ParseResult> parsed = [] {
    std::unique_ptr<ParseResult> result(new ParseResult());
    uniuno::AchaemenidConfigProtocol parser;
    parser.parse(bench::fullNodeConfig(), *result);
    return result;
  }();
  return *parsed;
}

void BM_ConfigApplier_ApplyFullNode(benchmark::State& state) {
  seedAdcInputs();
  const ParseResult& parsed = parsedFullNode();
  bench::ScopedPinManager pm;
  int applied = 0;
  for (auto _ : state) {
    pm->clearAllSegments();
    applied = ConfigApplier::apply(parsed, pm.get());
    benchmark::DoNotOptimize(applied);
    benchmark::ClobberMemory();
  }
  if (applied != 16) state.SkipWithError("unexpected applied segment count");
}
BENCHMARK(BM_ConfigApplier_ApplyFullNode);

void BM_PinManager_ExportStateJson(benchmark::State& state) {
  seedAdcInputs();
  bench::ScopedPinManager pm;
  ConfigApplier::apply(parsedFullNode(), pm.get());
  std::vector<char> buffer(4096);
  size_t written = 0;
  for (auto _ : state) {
    written = pm->exportStateJson(buffer.data(), buffer.size());
    benchmark::DoNotOptimize(written);
    benchmark::ClobberMemory();
  }
  if (written == 0) state.SkipWithError("state JSON export failed");
}
BENCHMARK(BM_PinManager_ExportStateJson);

void BM_PinManager_SetPinStateAndPwm(benchmark::State& state) {
  seedAdcInputs();
  bench::ScopedPinManager pm;
  ConfigApplier::apply(parsedFullNode(), pm.get());
  static const int kRelayPins[] = {2, 5, 13, 14, 15, 16};
  static const int kPwmPins[] = {18, 19, 21};
  bool on = false;
  uint16_t level = 0;
  for (auto _ : state) {
    on = !on;
    level = static_cast<uint16_t>((level + 37) & 0xFF);
    for (int pin : kRelayPins)
      benchmark::DoNotOptimize(pm->setPinState(pin, on));
    for (int pin : kPwmPins)
      benchmark::DoNotOptimize(pm->setPinAnalogValue(pin, level));
  }
}
BENCHMARK(BM_PinManager_SetPinStateAndPwm);

} // namespace

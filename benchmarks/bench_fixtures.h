#ifndef ACHAEMENID_BENCH_FIXTURES_H
#define ACHAEMENID_BENCH_FIXTURES_H

#include <PinManager.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace bench {

// A realistic /config/esp payload for a fully populated node: relays, PWM dimmers,
// wall buttons with click / double-click / hold rules and ADC sensors with multi-range rules.
inline const char* fullNodeConfig() {
  return "ESP_CFG_V2\n"
         "C n=16\n"
         "S id=relay_kitchen type=output pin=2 val=0\n"
         "S id=relay_hall type=output pin=5 val=1 aoff=30\n"
         "S id=relay_garden type=output pin=13 val=0\n"
         "S id=relay_pump type=output pin=14 val=0 aoff=600\n"
         "S id=relay_heater type=output pin=15 val=0\n"
         "S id=relay_alarm type=output pin=16 val=0\n"
         "S id=dimmer_living type=analog_output pin=18 val=128 res=8 freq=5000\n"
         "S id=dimmer_bed type=analog_output pin=19 val=0 res=10 freq=1000\n"
         "S id=fan_pwm type=analog_output pin=21 val=64 res=8 freq=25000\n"
         "S id=btn_entry type=input pin=4\n"
         "RH tgt=2 hld=0 ast=1 atp=0 dly=0\n"
         "RH tgt=18 hld=dc aval=200 atp=0 dly=0\n"
         "RH tgt=5 hld=3 ast=1 atp=1 dly=5\n"
         "RL tgt=2 hld=-1 ast=0 atp=0 dly=0\n"
         "S id=btn_bed type=input pin=22\n"
         "RH tgt=19 hld=0 aval=512 atp=0 dly=0\n"
         "RL tgt=19 hld=0 aval=0 atp=0 dly=0\n"
         "S id=btn_garden type=input pin=23\n"
         "RH tgt=13 hld=0 ast=1 atp=2 dly=60\n"
         "RH tgt=14 hld=10 ast=1 atp=0 dly=0\n"
         "S id=ldr_porch type=analog_input pin=34 res=12 sint=300 delta=50 ath=2800 atl=2200\n"
         "RH tgt=18 hld=0 ast=1 atp=0 dly=0 aval=200\n"
         "RL tgt=18 hld=0 ast=0 atp=0 dly=0\n"
         "S id=temp_adc type=analog_input pin=35 res=12 sint=100 delta=50\n"
         "RR min=0 max=1000 hyst=40 tgt=21 aval=64 trg=enter atp=0 dly=0\n"
         "RR min=1500 max=2500 hyst=50 tgt=21 aval=160 trg=0 atp=0 dly=0\n"
         "RR min=3500 max=2800 hyst=30 tgt=15 ast=1 trg=exit atp=1 dly=2\n"
         "S id=pot_knob type=adc_input pin=36 res=10 sint=150 delta=12\n"
         "S id=humidity type=analog_input pin=39 res=12 sint=500 delta=20\n"
         "RR min=3000 max=4095 hyst=60 tgt=16 ast=1 trg=enter atp=0 dly=0\n"
         "END\n";
}

inline void pushU16LE(std::vector<uint8_t>& buf, uint16_t v) {
  buf.push_back(static_cast<uint8_t>(v & 0xFF));
  buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

inline void pushI16LE(std::vector<uint8_t>& buf, int16_t v) {
  pushU16LE(buf, static_cast<uint16_t>(v));
}

inline void pushI32LE(std::vector<uint8_t>& buf, int32_t v) {
  const uint32_t u = static_cast<uint32_t>(v);
  for (int shift = 0; shift < 32; shift += 8)
    buf.push_back(static_cast<uint8_t>((u >> shift) & 0xFF));
}

// PWM channels come from a process-wide pool (GpioPwm::_channelMask) that a PinManager only
// returns when its segments are removed, so each benchmark clears its segments on exit.
// PinManager is also too large for the stack of the benchmark thread.
class ScopedPinManager {
public:
  ScopedPinManager() : _pm(new PinManager()) {}
  ~ScopedPinManager() { _pm->clearAllSegments(); }
  PinManager* operator->() const { return _pm.get(); }
  PinManager* get() const { return _pm.get(); }

private:
  std::unique_ptr<PinManager> _pm;
};

} // namespace bench

#endif // ACHAEMENID_BENCH_FIXTURES_H

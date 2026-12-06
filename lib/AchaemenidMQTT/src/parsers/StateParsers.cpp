#include "StateParsers.h"
#include <AppEvents.h>
#include <Utilities/logging.h>
#include <Optimization/CompilerTraits.h>

namespace uniuno {

// Helper for little-endian reading without risking unaligned access
FORCE_INLINE static int32_t readInt32LE(const uint8_t* buf, size_t offset) {
  uint32_t val = static_cast<uint32_t>(buf[offset]) | (static_cast<uint32_t>(buf[offset + 1]) << 8) |
                 (static_cast<uint32_t>(buf[offset + 2]) << 16) | (static_cast<uint32_t>(buf[offset + 3]) << 24);
  return static_cast<int32_t>(val);
}

FORCE_INLINE static uint16_t readUint16LE(const uint8_t* buf, size_t offset) {
  return static_cast<uint16_t>(buf[offset]) | (static_cast<uint16_t>(buf[offset + 1]) << 8);
}

bool StateParsers::canHandle(uint8_t cmdType) const {
  return cmdType == 0x01 || cmdType == 0x06 || cmdType == 0x08 || cmdType == 0x09 || cmdType == 0x0A ||
         cmdType == 0x0D || cmdType == 0x15;
}

void StateParsers::handle(const uint8_t* payload, size_t len, IEventDispatcher* dispatcher) {
  if (len == 0) return;
  switch (payload[0]) {
  case 0x01:
    parseTogglePin(payload, len, dispatcher);
    break;
  case 0x06:
    parseAutomationToggle(payload, len, dispatcher);
    break;
  case 0x08:
    parseBatchToggle(payload, len, dispatcher);
    break;
  case 0x09:
    parseSyncState(payload, len, dispatcher);
    break;
  case 0x0A:
    parseSetAnalogOutput(payload, len, dispatcher);
    break;
  case 0x0D:
    parseReadAnalogInput(payload, len, dispatcher);
    break;
  case 0x15:
    parseLightingEffect(payload, len, dispatcher);
    break;
  default:
    break;
  }
}

HOT_PATH IRAM_ATTR void StateParsers::parseTogglePin(const uint8_t* payload, size_t len, IEventDispatcher* dispatcher) {
  if (LIKELY(len >= 7)) {
    int pinNum = payload[1];
    bool value = (payload[2] == 0x01);
    int timer = readInt32LE(payload, 3);

    PinStateChangeRequestEvent evt{pinNum, value, timer, PinStateChangeOrigin::DashboardCommand};
    dispatcher->dispatch(evt);
    INFOF("[MQTT Handler] Binary Toggle: pin=%d state=%s timer=%d", pinNum, value ? "ON" : "OFF", timer);
  }
}

HOT_PATH IRAM_ATTR void StateParsers::parseAutomationToggle(const uint8_t* payload, size_t len,
                                                            IEventDispatcher* dispatcher) {
  if (LIKELY(len >= 3)) {
    int pinNum = payload[1];
    bool value = (payload[2] == 0x01);

    PinStateChangeRequestEvent evt{pinNum, value, 0, PinStateChangeOrigin::Automation};
    dispatcher->dispatch(evt);
    INFOF("[MQTT Handler] Automation Triggered! Binary Toggle: pin=%d state=%s", pinNum, value ? "ON" : "OFF");
  }
}

HOT_PATH IRAM_ATTR void StateParsers::parseBatchToggle(const uint8_t* payload, size_t len,
                                                       IEventDispatcher* dispatcher) {
  if (LIKELY(len >= 2)) {
    uint8_t count = payload[1];
    size_t offset = 2;
    for (int i = 0; i < count && offset + 6 <= len; i++) {
      int pinNum = payload[offset];
      bool value = (payload[offset + 1] == 0x01);
      int timer = readInt32LE(payload, offset + 2);

      PinStateChangeRequestEvent evt{pinNum, value, timer, PinStateChangeOrigin::DashboardCommand};
      dispatcher->dispatch(evt);
      INFOF("[MQTT Handler] Batch Toggle: pin=%d state=%s timer=%d", pinNum, value ? "ON" : "OFF", timer);

      offset += 6;
    }
  }
}

HOT_PATH IRAM_ATTR void StateParsers::parseSyncState(const uint8_t* /*payload*/, size_t /*len*/,
                                                     IEventDispatcher* dispatcher) {
  StateSyncRequestEvent evt{};
  dispatcher->dispatch(evt);
  INFO("[MQTT Handler] Received State Sync Request (0x09)");
}

/**
 * @brief Parse binary SET_ANALOG_OUTPUT (0x0A) command frame.
 * Full frame (8 bytes):    [0x0A][pin:u8][value:u16LE][timer:i32LE]
 * Compact frame (4 bytes): [0x0A][pin:u8][value:u16LE] (timer defaults to -1)
 */
HOT_PATH IRAM_ATTR void StateParsers::parseSetAnalogOutput(const uint8_t* payload, size_t len,
                                                           IEventDispatcher* dispatcher) {
  if (LIKELY(len >= 4)) {
    const int pinNum = payload[1];
    const uint16_t rawValue = readUint16LE(payload, 2);
    const int32_t timer = (len >= 8) ? readInt32LE(payload, 4) : -1;

    PinStateChangeRequestEvent evt =
        PinStateChangeRequestEvent::analog(pinNum, rawValue, timer, PinStateChangeOrigin::DashboardCommand);
    dispatcher->dispatch(evt);
    INFOF("[MQTT Handler] Binary Analog Output (0x0A): pin=%d value=%u timer=%ld", pinNum,
          static_cast<unsigned int>(rawValue), static_cast<long>(timer));
  }
}

/**
 * @brief Parse binary READ_ANALOG_INPUT (0x0D) on-demand sample command.
 * Frame (2 bytes): [0x0D][pin:u8]
 */
HOT_PATH IRAM_ATTR void StateParsers::parseReadAnalogInput(const uint8_t* payload, size_t len,
                                                           IEventDispatcher* dispatcher) {
  if (LIKELY(len >= 2)) {
    const int pinNum = payload[1];
    if (UNLIKELY(!isValidManagedPin(pinNum))) {
      WARNINGF("[MQTT Handler] Rejected READ_ANALOG_INPUT (0x0D): invalid pin %d", pinNum);
      return;
    }
    AnalogInputReadRequestEvent evt{pinNum};
    dispatcher->dispatch(evt);
    INFOF("[MQTT Handler] Binary Read Analog Input (0x0D): pin=%d", pinNum);
  }
}

/**
 * @brief Parse binary LIGHTING_EFFECT (0x15) command frame for autonomous ESP32 effects.
 * Stop  (>= 4B): [0x15][0x00][endBehavior:u8][pinCount:u8][pins...] (pinCount=0 stops all)
 * Start (>= 12B): [0x15][0x01][fxType:u8][intervalMs:u16LE][repeatCount:u8][durationSec:u16LE]
 *                 [minPct:u8][maxPct:u8][endBehavior:u8][pinCount:u8][pins...]
 */
HOT_PATH IRAM_ATTR void StateParsers::parseLightingEffect(const uint8_t* payload, size_t len,
                                                          IEventDispatcher* dispatcher) {
  if (UNLIKELY(payload == nullptr || dispatcher == nullptr || len < 4)) return;

  const uint8_t cmd = payload[1];
  LightingEffectCommandEvent evt{};

  if (cmd == 0x00) {
    const uint8_t rawEnd = payload[2];
    const uint8_t rawCount = payload[3];
    if (rawEnd > LIGHT_EFFECT_END_ON || rawCount > LightingEffectCommandEvent::MAX_PINS ||
        len < (4U + static_cast<size_t>(rawCount))) {
      WARNINGF("[MQTT Handler] Rejected LIGHTING_EFFECT stop frame (len=%u)", static_cast<unsigned int>(len));
      return;
    }
    evt.isStart = false;
    evt.applyEndBehavior = true;
    evt.endBehavior = static_cast<LightingEffectEndBehavior>(rawEnd);
    evt.pinCount = rawCount;
    for (uint8_t i = 0; i < rawCount; ++i) {
      if (!isValidManagedPin(payload[4U + i])) return;
      evt.pins[i] = payload[4U + i];
    }
    dispatcher->dispatch(evt);
    return;
  }

  if (cmd == 0x01 && len >= 12) {
    const uint8_t rawType = payload[2];
    const uint16_t intervalMs = readUint16LE(payload, 3);
    const uint8_t repeatCount = payload[5];
    const uint16_t durationSec = readUint16LE(payload, 6);
    const uint8_t minPct = payload[8];
    const uint8_t maxPct = payload[9];
    const uint8_t rawEnd = payload[10];
    const uint8_t rawCount = payload[11];

    if (rawType > LIGHT_EFFECT_FADE || intervalMs < MIN_EFFECT_INTERVAL_MS || intervalMs > MAX_EFFECT_INTERVAL_MS ||
        repeatCount > MAX_EFFECT_REPEAT_COUNT || durationSec > MAX_EFFECT_DURATION_SEC || minPct > 100 ||
        (maxPct > 100 && maxPct != EFFECT_PEAK_CURRENT) || (maxPct != EFFECT_PEAK_CURRENT && minPct > maxPct) ||
        rawEnd > LIGHT_EFFECT_END_ON || rawCount == 0 || rawCount > LightingEffectCommandEvent::MAX_PINS ||
        len < (12U + static_cast<size_t>(rawCount))) {
      WARNINGF("[MQTT Handler] Rejected LIGHTING_EFFECT start frame (len=%u)", static_cast<unsigned int>(len));
      return;
    }

    evt.isStart = true;
    evt.applyEndBehavior = true;
    evt.effectType = static_cast<LightingEffectType>(rawType);
    evt.intervalMs = intervalMs;
    evt.repeatCount = repeatCount;
    evt.durationSec = durationSec;
    evt.minPercent = minPct;
    evt.maxPercent = maxPct;
    evt.endBehavior = static_cast<LightingEffectEndBehavior>(rawEnd);
    evt.pinCount = rawCount;
    for (uint8_t i = 0; i < rawCount; ++i) {
      if (!isValidManagedPin(payload[12U + i])) return;
      evt.pins[i] = payload[12U + i];
    }
    dispatcher->dispatch(evt);
  }
}

} // namespace uniuno

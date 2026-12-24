#include "sensors.h"
#include <Arduino.h>
#include <cmath>


// Triangle wave between lo and hi at `per_s` units/second, a pure function of
// millis(). These must not step a static per call: canGetSnapshot() is read
// several times per loop() (heartbeat, gauges, and each SDLogger getter), so a
// per-call simulator advances at loop rate rather than wall-clock rate — at a
// ~5 ms loop that is hundreds of units a second, bouncing off both limits
// between two 500 ms cooling-page updates, and whatever Screen4 sampled looked
// random. `phase_s` offsets a sweep so signals sharing a range don't move in
// lockstep.
static float sweep(float lo, float hi, float per_s, float phase_s) {
  const float span   = hi - lo;
  const float period = 2.0f * span / per_s;   // seconds for one up+down cycle
  const float t      = fmodf((float)millis() / 1000.0f + phase_s, period) * per_s;
  return (t <= span) ? lo + t : hi - (t - span);
}

// All three sweep at 2 units/s, i.e. exactly one whole degree or percent per
// TEMP_UPDATE_MS (500 ms) cooling-page tick — the finest step the arcs and
// DSEG48 labels can show.
float get_temperature() {
  return sweep(20.0f, 80.0f, 2.0f, 0.0f);
}

float get_fuel_level() {
  return sweep(0.0f, 100.0f, 2.0f, 0.0f);
}

float get_pump_duty() {
  return sweep(0.0f, 100.0f, 2.0f, 37.0f);
}

// Simulated engine as the display will see it over CAN: idle, throttle blips, a
// pull up through the gears past the redline, then a braking run with downshift
// blips. Each entry ramps from the previous RPM to `rpm` over `ms`.
static const struct { uint16_t rpm; uint16_t ms; } RPM_RUN[] = {
  { 2000, 1500 },
  { 8000,  180 }, { 2200, 350 }, { 9500, 200 }, { 2200, 400 }, { 2000, 600 },   // blips
  {13000,  900 }, { 9200,  60 },                                                 // upshifts
  {13000, 1300 }, { 9800,  60 },
  {13200, 1800 }, {10300,  60 },
  {12600, 2200 },
  { 8000,  700 }, {10500,  90 },                                                 // downshifts
  { 7000,  600 }, { 9500,  90 },
  { 5000,  700 }, { 2000, 500 },
};

static float rpm_run(uint32_t t) {
  float from = RPM_RUN[0].rpm;
  for (const auto& s : RPM_RUN) {
    if (t < s.ms) return from + ((float)s.rpm - from) * (float)t / (float)s.ms;
    t -= s.ms;
    from = s.rpm;
  }
  return from;
}

// The main node broadcasts RPM every ~20 ms, so the value holds between
// broadcasts: a new one every 20 +/- 2 ms, with +/- 20 RPM of measuring noise.
// Calls in between return the held value, however often they come.
float get_rpm() {
  static uint32_t total_ms = 0;
  static uint32_t next_ms  = 0;
  static float    held     = 2000.0f;

  if (total_ms == 0) for (const auto& s : RPM_RUN) total_ms += s.ms;

  const uint32_t now = millis();
  if ((int32_t)(now - next_ms) >= 0) {
    held    = rpm_run(now % total_ms) + (float)random(-20, 21);
    next_ms = now + (uint32_t)random(18, 23);
  }
  return held;
}

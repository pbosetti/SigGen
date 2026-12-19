// SigGen -- a swept-frequency sine (chirp), linear or exponential.
//
// Copyright 2026 Paolo Bosetti
// SPDX-License-Identifier: Apache-2.0
//
// The phase of a sweep has a closed form, so unlike general frequency
// modulation the chirp stays addressable: the sample at any absolute index is
// computed directly. Only the time *within* the current sweep enters the
// quadratic or exponential term; the sweeps already completed contribute a
// whole number of sweep-cycles. Feeding the absolute time -- some 1.7e9 s
// from the default epoch -- into t^2 or exp() would leave nothing of the phase.

#pragma once

#include "signal.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace SigGen {

/// A sine whose frequency sweeps from f0 to f1 over `duration` seconds.
///
/// The sweep is linear (constant rate in Hz/s) or exponential (constant rate
/// in octaves per second, so equal time per decade). After a sweep it either
/// holds f1, restarts from f0, or sweeps back down to f0 (ping-pong). The
/// phase is continuous across every sweep boundary. Its RMS is
/// amplitude / sqrt(2).
class Chirp : public CloneableSignal<Chirp> {
public:
  enum class Sweep { LINEAR, EXPONENTIAL };
  enum class Repeat { ONCE, RESTART, PINGPONG };

  explicit Chirp(double f0 = 1.0, double f1 = 10.0, double duration = 1.0,
                 double amplitude = 1.0, Sweep sweep = Sweep::LINEAR,
                 Repeat repeat = Repeat::RESTART, double phase = 0.0,
                 double offset = 0.0)
      : _f0(f0), _f1(f1), _amplitude(amplitude), _phase(phase),
        _offset(offset), _sweep(sweep), _repeat(repeat) {
    set_duration(duration);
    validate();
  }

  double f0() const { return _f0; }
  double f1() const { return _f1; }
  void set_frequencies(double f0, double f1) {
    _f0 = f0;
    _f1 = f1;
    validate();
  }

  /// Length of one sweep, in seconds.
  double duration() const { return _duration; }
  void set_duration(double duration) {
    if (!(duration > 0.0))
      throw SigGenException("chirp duration must be positive, got " +
                            std::to_string(duration));
    _duration = duration;
  }

  Sweep sweep() const { return _sweep; }
  void set_sweep(Sweep sweep) {
    _sweep = sweep;
    validate();
  }

  Repeat repeat() const { return _repeat; }
  void set_repeat(Repeat repeat) { _repeat = repeat; }

  double amplitude() const { return _amplitude; }
  void set_amplitude(double amplitude) { _amplitude = amplitude; }

  /// Initial phase in radians.
  double phase() const { return _phase; }
  void set_phase(double phase) { _phase = phase; }

  /// Constant added to every sample, excluded from rms().
  double offset() const { return _offset; }
  void set_offset(double offset) { _offset = offset; }

  std::string type() const override { return "chirp"; }

  double rms() const override {
    return std::abs(_amplitude) / std::numbers::sqrt2;
  }

  bool is_addressable() const override { return true; }

protected:
  double sample() override { return sample_at(index()); }

  double sample_at(std::uint64_t index) const override {
    return _amplitude * std::sin(2.0 * std::numbers::pi * cycles_at(index)) +
           _offset;
  }

private:
  void validate() const {
    if (_sweep == Sweep::EXPONENTIAL && !(_f0 > 0.0 && _f1 > 0.0))
      throw SigGenException(
          "an exponential chirp needs positive f0 and f1, got " +
          std::to_string(_f0) + " and " + std::to_string(_f1));
  }

  /// Cycles elapsed tau seconds into an upward sweep, tau in [0, duration].
  double sweep_cycles(double tau) const {
    if (_sweep == Sweep::LINEAR || _f0 == _f1)
      return _f0 * tau + (_f1 - _f0) * tau * tau / (2.0 * _duration);
    const double rate = std::log(_f1 / _f0) / _duration;
    return _f0 / rate * std::expm1(rate * tau);
  }

  /// Total phase, in cycles and wrapped to [0, 1), at an absolute index.
  double cycles_at(std::uint64_t index) const {
    const double samples_per_sweep = _duration * sample_rate();
    const double n = static_cast<double>(index);
    const double sweeps = std::floor(n / samples_per_sweep);
    // Clamped: rounding can put tau a hair outside [0, duration].
    const double tau = std::clamp(
        (n - sweeps * samples_per_sweep) / sample_rate(), 0.0, _duration);
    const double per_sweep = sweep_cycles(_duration);

    double cycles;
    if (_repeat == Repeat::ONCE)
      cycles = sweeps < 1.0 ? sweep_cycles(tau)
                            : per_sweep + _f1 * (n / sample_rate() - _duration);
    else if (_repeat == Repeat::PINGPONG &&
             std::fmod(sweeps, 2.0) == 1.0)
      // The downward sweep is the upward one played backwards.
      cycles = sweeps * per_sweep + per_sweep - sweep_cycles(_duration - tau);
    else
      cycles = sweeps * per_sweep + sweep_cycles(tau);

    cycles += _phase / (2.0 * std::numbers::pi);
    return cycles - std::floor(cycles);
  }

  double _f0;
  double _f1;
  double _duration = 1.0;
  double _amplitude;
  double _phase;
  double _offset;
  Sweep _sweep;
  Repeat _repeat;
}; // class Chirp

} // namespace SigGen

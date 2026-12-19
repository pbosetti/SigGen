// Chirp: closed-form sweeps, repetition modes, addressing and configuration.
//
// Copyright 2026 Paolo Bosetti
// SPDX-License-Identifier: Apache-2.0

#include <doctest/doctest.h>
#include <siggen/chirp.hpp>
#include <siggen/config.hpp>

#include <cmath>
#include <numbers>

using namespace SigGen;

namespace {

constexpr double fs = 1000.0;
constexpr double two_pi = 2.0 * std::numbers::pi;

Chirp quiet(Chirp chirp) {
  chirp.set_noiseless();
  chirp.set_sample_rate(fs);
  return chirp;
}

// Linear sweep 2 -> 8 Hz over 2 s: 10 cycles per sweep, a whole number, so
// the waveform at each sweep boundary is back at phase zero.
double linear_cycles(double t) { return 2.0 * t + 6.0 * t * t / 4.0; }

} // namespace

TEST_CASE("a linear chirp reproduces its closed form") {
  Chirp chirp = quiet(Chirp(2.0, 8.0, 2.0, 1.5));
  const auto values = chirp.take(2000);
  for (std::size_t i = 0; i < values.size(); ++i) {
    const double t = static_cast<double>(i) / fs;
    REQUIRE(values[i] ==
            doctest::Approx(1.5 * std::sin(two_pi * linear_cycles(t)))
                .epsilon(1e-9));
  }
}

TEST_CASE("an exponential chirp reproduces its closed form") {
  Chirp chirp = quiet(Chirp(1.0, 16.0, 2.0, 1.0, Chirp::Sweep::EXPONENTIAL));
  const double rate = std::log(16.0) / 2.0;
  const auto values = chirp.take(2000);
  for (std::size_t i = 0; i < values.size(); ++i) {
    const double t = static_cast<double>(i) / fs;
    const double cycles = (std::exp(rate * t) - 1.0) / rate;
    REQUIRE(values[i] ==
            doctest::Approx(std::sin(two_pi * cycles)).epsilon(1e-9));
  }
}

TEST_CASE("an exponential chirp rejects non-positive frequencies") {
  CHECK_THROWS_AS(Chirp(0.0, 10.0, 1.0, 1.0, Chirp::Sweep::EXPONENTIAL),
                  SigGenException);
  CHECK_THROWS_AS(Chirp(1.0, 10.0, 0.0), SigGenException);
}

TEST_CASE("repeat modes continue the sweep as advertised") {
  SUBCASE("restart replays the first sweep") {
    Chirp chirp = quiet(Chirp(2.0, 8.0, 2.0));
    const auto values = chirp.take(4000);
    for (std::size_t i = 0; i < 2000; ++i)
      REQUIRE(values[2000 + i] == doctest::Approx(values[i]).epsilon(1e-9));
  }
  SUBCASE("pingpong sweeps back down, mirroring the upward sweep") {
    Chirp chirp = quiet(
        Chirp(2.0, 8.0, 2.0, 1.0, Chirp::Sweep::LINEAR, Chirp::Repeat::PINGPONG));
    const auto values = chirp.take(4000);
    // With whole cycles per sweep, y(T + tau) = -y(T - tau).
    for (std::size_t i = 1; i < 2000; ++i)
      REQUIRE(values[2000 + i] ==
              doctest::Approx(-values[2000 - i]).epsilon(1e-9).scale(1.0));
    // And the third sweep is upward again.
    REQUIRE(chirp.at(4000 + 123) == doctest::Approx(values[123]).scale(1.0));
  }
  SUBCASE("once holds f1 after the sweep") {
    Chirp chirp = quiet(
        Chirp(2.0, 8.0, 2.0, 1.0, Chirp::Sweep::LINEAR, Chirp::Repeat::ONCE));
    const auto values = chirp.take(3000);
    for (std::size_t i = 2000; i < 3000; ++i) {
      const double t = static_cast<double>(i) / fs;
      REQUIRE(values[i] ==
              doctest::Approx(std::sin(two_pi * (10.0 + 8.0 * (t - 2.0))))
                  .scale(1.0));
    }
  }
}

TEST_CASE("a chirp is addressable and at() agrees with next()") {
  Chirp chirp = quiet(Chirp(5.0, 50.0, 0.7, 1.0, Chirp::Sweep::EXPONENTIAL,
                            Chirp::Repeat::PINGPONG));
  CHECK(chirp.is_addressable());
  const auto values = chirp.take(3000);
  for (std::size_t i = 0; i < values.size(); ++i)
    REQUIRE(chirp.at(i) == values[i]);
}

TEST_CASE("a chirp is built from JSON") {
  auto signal = from_string(R"({"sample_rate":1000,"signal":{
      "type":"chirp","f0":2,"f1":8,"duration":2,"amplitude":1.5,
      "sweep":"linear","repeat":"restart","noiseless":true}})");
  CHECK(signal->type() == "chirp");
  CHECK(signal->rms() == doctest::Approx(1.5 / std::numbers::sqrt2));
  CHECK(signal->at(500) ==
        doctest::Approx(1.5 * std::sin(two_pi * linear_cycles(0.5))));
  CHECK_THROWS_AS(
      from_string(R"({"type":"chirp","f0":1,"f1":2,"duration":1,"sweep":"x"})"),
      SigGenException);
  CHECK_THROWS_AS(from_string(R"({"type":"chirp","f0":1,"duration":1})"),
                  SigGenException);
}

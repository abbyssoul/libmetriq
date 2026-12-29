/*
*  Copyright 2026 Ivan Ryabov
*
*  Licensed under the Apache License, Version 2.0 (the "License");
*  you may not use this file except in compliance with the License.
*  You may obtain a copy of the License at
*
*      http://www.apache.org/licenses/LICENSE-2.0
*
*  Unless required by applicable law or agreed to in writing, software
*  distributed under the License is distributed on an "AS IS" BASIS,
*  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
*  See the License for the specific language governing permissions and
*  limitations under the License.
*/
/*******************************************************************************
 * libmetriq: numbers
 *	@file		metriq/metrics.hpp
 *	@brief		Numbers that one thread changes while another one reads them. None of this waits, fails or takes memory.
 ******************************************************************************/
#pragma once
#ifndef METRIQ_METRICS_HPP
#define METRIQ_METRICS_HPP

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>  // std::size_t
#include <cstdint>


namespace metriq {

/// A number that one thread changes, and others read. That is as quick as a number that is not atomic.
class Counter {
public:
	void add(std::uint64_t count) noexcept {
		_value.store(_value.load(std::memory_order_relaxed) + count, std::memory_order_relaxed);
	}
	void set(std::uint64_t value) noexcept { _value.store(value, std::memory_order_relaxed); }

	[[nodiscard]] std::uint64_t get() const noexcept { return _value.load(std::memory_order_relaxed); }

private:
	std::atomic<std::uint64_t> _value{0};
};


/// The largest value since it was last read. One thread adds values, and another one reads them.
class Peak {
public:
	void add(std::uint64_t value) noexcept {
		auto old = _value.load(std::memory_order_relaxed);
		while (old < value && !_value.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
	}

	/// The next peak begins at 0.
	std::uint64_t take() noexcept { return _value.exchange(0, std::memory_order_relaxed); }

private:
	std::atomic<std::uint64_t> _value{0};
};


/// How many durations were how long. One thread adds them, and others read.
class Histogram {
public:
	using Duration = std::chrono::nanoseconds;

	/// Largest duration of each bucket, in microseconds. One more bucket has all that took longer.
	static constexpr std::array<std::int64_t, 20> Bounds{
			10,    25,    50,     100,    250,    500,     1000,    2500,     5000,     10000,
			25000, 50000, 100000, 250000, 500000, 1000000, 2500000, 10000000, 30000000, 60000000};

	void add(Duration duration) noexcept {
		// Round up, or 10.5 us would be in the bucket of those that took 10 us at most
		auto const microseconds = std::chrono::ceil<std::chrono::microseconds>(duration).count();
		auto const bucket       = std::ranges::lower_bound(Bounds, microseconds);
		_buckets[static_cast<std::size_t>(bucket - Bounds.begin())].add(1);
		_sum.add(static_cast<std::uint64_t>(std::max(duration, Duration{0}).count()));
	}

	[[nodiscard]] std::array<Counter, Bounds.size() + 1> const& buckets() const noexcept { return _buckets; }

	[[nodiscard]] Duration sum() const noexcept { return Duration{static_cast<Duration::rep>(_sum.get())}; }

private:
	std::array<Counter, Bounds.size() + 1> _buckets{};
	Counter                                _sum{};
};

}  // End of namespace metriq
#endif  // METRIQ_METRICS_HPP

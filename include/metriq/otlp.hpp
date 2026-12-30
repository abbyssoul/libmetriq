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
 * libmetriq: format
 *	@file		metriq/otlp.hpp
 *	@brief		Metrics as OTLP, the protocol of OpenTelemetry, in JSON.
 ******************************************************************************/
#pragma once
#ifndef METRIQ_OTLP_HPP
#define METRIQ_OTLP_HPP

#include "metriq/metrics.hpp"

#include <chrono>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>  // std::pair


namespace metriq {

/// Text that can be a string in JSON. What is not plain ASCII is replaced by '?'.
[[nodiscard]] std::string
escape(std::string_view text);


/// What tells a program from others, as attributes of OpenTelemetry.
struct Resource {
	std::string service;   ///< Name of the program. The names of its metrics begin with it.
	std::string version;
	std::string instance;  ///< Tells apart those that run at the same time
	std::string host;
};


/// Since when is counted, and when the numbers were read.
struct Period {
	std::chrono::system_clock::time_point startedAt{};
	std::chrono::system_clock::time_point now{};
};


/**
 * Writes metrics as a request of OTLP. A metric with one number takes one call. For one with several, begin it, add the
 * numbers and end it:
 *
 *     writer.beginMetric("io", "By", Writer::Kind::Total);
 *     writer.number({{"direction", "read"}}, bytesRead);
 *     writer.number({{"direction", "write"}}, bytesWritten);
 *     writer.endMetric();
 *
 * Names and units are written as they are: they belong to the program. Values of attributes can be any text. Do not use
 * the names of clients or files for them: each value makes a series of its own.
 */
class Writer {
public:
	enum class Kind {
		Total,      ///< Counted since the start. It only grows.
		Gauge,      ///< As it is now
		Histogram,  ///< Durations since the start
	};

	/// Attributes of a number: pairs of names and values.
	using Attributes = std::initializer_list<std::pair<std::string_view, std::string_view>>;

	Writer(Resource const& resource, Period const& period);

	/// Begin a metric. It needs at least one number, as some collectors refuse those without any.
	/// @param unit As in UCUM, such as "s", "By" or "{request}".
	void beginMetric(std::string_view name, std::string_view unit, Kind kind);
	void number(Attributes attributes, std::unsigned_integral auto value) {
		addInteger(attributes, static_cast<std::uint64_t>(value));
	}
	/// @param value Is written as 0 if it is not finite, as JSON has no such numbers.
	void number(Attributes attributes, double value);
	void histogram(Attributes attributes, Histogram const& values);
	void endMetric();

	void total(std::string_view name, std::string_view unit, std::unsigned_integral auto value) {
		beginMetric(name, unit, Kind::Total);
		number({}, value);
		endMetric();
	}

	template <typename T>
	void gauge(std::string_view name, std::string_view unit, T value) {
		beginMetric(name, unit, Kind::Gauge);
		number({}, value);
		endMetric();
	}

	void histogram(std::string_view name, Histogram const& values);

	/// End the request. Nothing can be added after that.
	[[nodiscard]] std::string take();

private:
	void addAttributes(Attributes attributes);
	void beginPoint(Attributes attributes);
	void addInteger(Attributes attributes, std::uint64_t value);

	std::string _prefix;
	std::string _times;
	std::string _text;
	bool        _isFirstMetric{true};
	bool        _isFirstPoint{true};
};

}  // End of namespace metriq
#endif  // METRIQ_OTLP_HPP

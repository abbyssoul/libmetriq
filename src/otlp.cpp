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
#include "metriq/otlp.hpp"

#include <cmath>
#include <format>
#include <iterator>
#include <utility>

using namespace metriq;


namespace {

/// Only for numbers and names. Texts of any length are added as they are, see addAttributes(): std::format of Apple's
/// clang 21 ends the program if one is long.
template <typename... Args>
void
append(std::string& text, std::format_string<Args...> format, Args&&... args) {
	std::format_to(std::back_inserter(text), format, std::forward<Args>(args)...);
}


std::int64_t
sinceEpoch(std::chrono::system_clock::time_point time) noexcept {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count();
}


double
toSeconds(std::chrono::nanoseconds duration) noexcept {
	return std::chrono::duration<double>{duration}.count();
}

}  // anonymous namespace


std::string
metriq::escape(std::string_view text) {
	auto result = std::string{};
	result.reserve(text.size());
	for (auto const c : text) {
		if (c == '"' || c == '\\') {
			result += '\\';
		}
		result += (c >= ' ' && c <= '~') ? c : '?';
	}

	return result;
}


Writer::Writer(Resource const& resource, Period const& period)
	: _prefix{escape(resource.service)}
	, _times{std::format(R"("startTimeUnixNano":"{}","timeUnixNano":"{}")", sinceEpoch(period.startedAt),
						 sinceEpoch(period.now))} {
	_text.reserve(std::size_t{64} * 1024U);
	_text += R"({"resourceMetrics":[{"resource":{)";
	addAttributes({{"service.name", resource.service},
				   {"service.version", resource.version},
				   {"service.instance.id", resource.instance},
				   {"host.name", resource.host}});
	_text += R"(},"scopeMetrics":[{"scope":{"name":")";
	_text += _prefix;
	_text += R"("},"metrics":[)";
}


void
Writer::beginMetric(std::string_view name, std::string_view unit, Kind kind) {
	_text += _isFirstMetric ? R"({"name":")" : R"(,{"name":")";
	_text += _prefix;
	_text += '.';
	_text += name;
	_text += R"(","unit":")";
	_text += unit;
	_text += R"(",)";
	_isFirstMetric = false;
	_isFirstPoint  = true;
	// 2: totals since the start, and not since the last time
	switch (kind) {
	case Kind::Total:
		_text += R"("sum":{"aggregationTemporality":2,"isMonotonic":true,)";
		break;
	case Kind::Gauge:
		_text += R"("gauge":{)";
		break;
	case Kind::Histogram:
		_text += R"("histogram":{"aggregationTemporality":2,)";
		break;
	}
	_text += R"("dataPoints":[)";
}


void
Writer::endMetric() {
	_text += "]}}";
}


void
Writer::addAttributes(Attributes attributes) {
	_text += R"("attributes":[)";
	auto isFirst = true;
	for (auto const& [name, value] : attributes) {
		_text += isFirst ? R"({"key":")" : R"(,{"key":")";
		_text += name;
		_text += R"(","value":{"stringValue":")";
		_text += escape(value);
		_text += R"("}})";
		isFirst = false;
	}
	_text += ']';
}


void
Writer::beginPoint(Attributes attributes) {
	_text += _isFirstPoint ? "{" : ",{";
	_isFirstPoint = false;
	addAttributes(attributes);
	_text += ',';
	_text += _times;
}


void
Writer::addInteger(Attributes attributes, std::uint64_t value) {
	beginPoint(attributes);
	append(_text, R"(,"asInt":"{}"}})", value);  // JSON has no integers of 64 bits
}


void
Writer::number(Attributes attributes, double value) {
	beginPoint(attributes);
	append(_text, R"(,"asDouble":{}}})", std::isfinite(value) ? value : 0.0);
}


void
Writer::histogram(Attributes attributes, Histogram const& values) {
	beginPoint(attributes);
	auto counts = std::string{};
	auto total  = std::uint64_t{0};  // Of these buckets: another thread goes on counting meanwhile
	for (auto const& bucket : values.buckets()) {
		auto const count = bucket.get();
		append(counts, R"({}"{}")", counts.empty() ? "" : ",", count);
		total += count;
	}
	append(_text, R"(,"count":"{}","sum":{},"bucketCounts":[)", total, toSeconds(values.sum()));
	_text += counts;
	_text += R"(],"explicitBounds":[)";
	auto isFirst = true;
	for (auto const bound : Histogram::Bounds) {
		append(_text, "{}{}", isFirst ? "" : ",", toSeconds(std::chrono::microseconds{bound}));
		isFirst = false;
	}
	_text += "]}";
}


void
Writer::histogram(std::string_view name, Histogram const& values) {
	beginMetric(name, "s", Kind::Histogram);
	histogram(Attributes{}, values);
	endMetric();
}


std::string
Writer::take() {
	_text += "]}]}]}";

	return std::move(_text);
}

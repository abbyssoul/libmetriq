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
	append(_text, R"({{"resourceMetrics":[{{"resource":{{"attributes":[)");
	append(_text, R"({{"key":"service.name","value":{{"stringValue":"{}"}}}},)", _prefix);
	append(_text, R"({{"key":"service.version","value":{{"stringValue":"{}"}}}},)", escape(resource.version));
	append(_text, R"({{"key":"service.instance.id","value":{{"stringValue":"{}"}}}},)", escape(resource.instance));
	append(_text, R"({{"key":"host.name","value":{{"stringValue":"{}"}}}}]}},)", escape(resource.host));
	append(_text, R"("scopeMetrics":[{{"scope":{{"name":"{}"}},"metrics":[)", _prefix);
}


void
Writer::beginMetric(std::string_view name, std::string_view unit, Kind kind) {
	append(_text, R"({}{{"name":"{}.{}","unit":"{}",)", _isFirstMetric ? "" : ",", _prefix, name, unit);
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
Writer::beginPoint(Attributes attributes) {
	_text += _isFirstPoint ? R"({"attributes":[)" : R"(,{"attributes":[)";
	_isFirstPoint = false;
	auto isFirst  = true;
	for (auto const& [name, value] : attributes) {
		append(_text, R"({}{{"key":"{}","value":{{"stringValue":"{}"}}}})", isFirst ? "" : ",", name, escape(value));
		isFirst = false;
	}
	append(_text, "],{}", _times);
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
	append(_text, R"(,"count":"{}","sum":{},"bucketCounts":[{}],"explicitBounds":[)", total, toSeconds(values.sum()),
		   counts);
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

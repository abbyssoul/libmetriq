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
#include "metriq/collector.hpp"

#include <charconv>
#include <format>
#include <system_error>  // std::errc

using namespace metriq;


namespace {

/// Take a number from the beginning of a text. @return False if there is none, or it is too large.
template <typename T>
bool
takeNumber(std::string_view& text, T& dest) noexcept {
	auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), dest);
	if (error != std::errc{}) {
		return false;
	}
	text.remove_prefix(static_cast<std::size_t>(end - text.data()));

	return true;
}


bool
take(std::string_view& text, std::string_view prefix) noexcept {
	if (!text.starts_with(prefix)) {
		return false;
	}
	text.remove_prefix(prefix.size());

	return true;
}

}  // anonymous namespace


std::string
Collector::name() const {
	if (isIPv6) {
		return std::format("[::1]:{}", port);
	}

	return std::format("{}.{}.{}.{}:{}", address >> 24U, (address >> 16U) & 0xFFU, (address >> 8U) & 0xFFU,
					   address & 0xFFU, port);
}


std::optional<Collector>
metriq::parseCollector(std::string_view url) noexcept {
	auto rest = url;
	if (!take(rest, "http://")) {
		return std::nullopt;
	}

	auto collector   = Collector{};
	collector.isIPv6 = take(rest, "[::1]");
	if (!collector.isIPv6) {
		for (auto i = 0; i < 4; ++i) {
			auto part = std::uint8_t{0};
			if ((i > 0 && !take(rest, ".")) || !takeNumber(rest, part) || (i == 0 && part != 127U)) {
				return std::nullopt;
			}
			collector.address = (collector.address << 8U) | part;
		}
	}
	if (!rest.empty()
		&& (!take(rest, ":") || !takeNumber(rest, collector.port) || collector.port == 0U || !rest.empty())) {
		return std::nullopt;
	}

	return collector;
}

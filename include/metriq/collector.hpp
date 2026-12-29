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
 * libmetriq: collector
 *	@file		metriq/collector.hpp
 *	@brief		Where metrics are sent.
 ******************************************************************************/
#pragma once
#ifndef METRIQ_COLLECTOR_HPP
#define METRIQ_COLLECTOR_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>


namespace metriq {

/// A collector for OTLP over HTTP. What it gets is not encrypted, so it can only be on this computer.
struct Collector {
	/// Port of collectors for OTLP over HTTP, if none is given.
	static constexpr std::uint16_t DefaultPort = 4318;

	static constexpr std::uint16_t DefaultInterval = 15;
	static constexpr std::uint16_t MaxInterval     = 3600;

	bool          isIPv6{false};  ///< Then the address is ::1
	std::uint32_t address{0};     ///< IPv4 address from 127.0.0.0/8, the first byte is the highest
	std::uint16_t port{DefaultPort};
	std::uint16_t interval{DefaultInterval};  ///< Seconds from one time to the next

	/// Address and port, such as "127.0.0.1:4318".
	[[nodiscard]] std::string name() const;
};


/**
 * Read the address of a collector.
 * @param url Such as "http://127.0.0.1:4318" or "http://[::1]", with nothing after the port.
 * @return Nothing if it is anything else, or not an address of this computer. Names are not looked up.
 */
[[nodiscard]] std::optional<Collector>
parseCollector(std::string_view url) noexcept;

}  // End of namespace metriq
#endif  // METRIQ_COLLECTOR_HPP

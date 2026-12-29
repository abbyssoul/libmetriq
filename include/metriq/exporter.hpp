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
 * libmetriq: exporter
 *	@file		metriq/exporter.hpp
 *	@brief		Sends the metrics of a program to a collector, so that the program never waits for it.
 ******************************************************************************/
#pragma once
#ifndef METRIQ_EXPORTER_HPP
#define METRIQ_EXPORTER_HPP

#include "metriq/collector.hpp"
#include "metriq/otlp.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string_view>


namespace metriq {

/// The problem that ExporterSettings::report gets if the system lets this program use no network at all.
inline constexpr std::string_view NoNetwork = "this program has no access to the network";


struct ExporterSettings {
	Collector collector{};
	Resource  resource{};

	/// Add all metrics. Called by the thread in Exporter::run each time they are sent.
	std::function<void(Writer&)> write{};

	/// What is wrong, once when it begins, or an empty text when metrics arrive again. Called by the thread in
	/// Exporter::run.
	std::function<void(std::string_view)> report{};

	/// Have the thread that does the work of the program call Exporter::answer soon, such as with `asio::post`. Called
	/// each second, unless there is no answer yet. The time until then tells how long everybody else has to wait for that
	/// thread: it is sent as `loop.delay`, and as `loop.stalled` while there is no answer. Optional.
	std::function<void()> ask{};

	/// Called by that thread with each answer: read what only it can read. It must not throw. Optional.
	std::function<void()> update{};
};


/**
 * Sends metrics at regular intervals. If the collector is slow or gone, nobody waits for it: it gets the numbers next time,
 * as they are totals.
 *
 * It has no thread of its own. Give it one that has nothing else to do:
 *
 *     metriq::Exporter exporter{settings};
 *     std::thread      thread{[&]() { exporter.run(); }};
 *     // ...
 *     exporter.stop();
 *     thread.join();
 *
 * That thread should block all signals, if the program waits for signals in another one.
 */
class Exporter {
public:
	/// Time for the collector to take a request and answer it.
	static constexpr std::chrono::seconds RequestTime{5};

	/// The same after stop(). It is needed twice at most: for what is being sent, and for the last numbers.
	static constexpr std::chrono::seconds ClosingTime{1};

	/// How often to look after the thread of the program.
	static constexpr std::chrono::seconds ProbeInterval{1};

	/// @throws std::system_error If the system has no more descriptors.
	explicit Exporter(ExporterSettings settings);

	/// run() must have returned, and nothing may call answer() any more.
	~Exporter();

	Exporter(Exporter const&) = delete;
	Exporter& operator= (Exporter const&) = delete;

	/// Send metrics until stop() is called, and then once more. To be called once.
	void run() noexcept;

	/// Let run() return soon. Any thread can call this, also before run().
	void stop() noexcept;

	/// Give the sign of life that ExporterSettings::ask has asked for. It neither waits nor takes memory.
	void answer() noexcept;

private:
	class Impl;

	std::unique_ptr<Impl> _impl;
};

}  // End of namespace metriq
#endif  // METRIQ_EXPORTER_HPP

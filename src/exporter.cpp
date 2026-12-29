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
#include "metriq/exporter.hpp"

#include <asio/buffer.hpp>
#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/write.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <exception>
#include <format>
#include <string>
#include <utility>

using namespace metriq;


namespace {

using Clock = std::chrono::steady_clock;


asio::ip::tcp::endpoint
endpointOf(Collector const& collector) {
	if (collector.isIPv6) {
		return {asio::ip::address_v6::loopback(), collector.port};
	}

	return {asio::ip::address_v4{collector.address}, collector.port};
}

}  // anonymous namespace


/// All but stop() and answer() is only used by the thread in run().
class Exporter::Impl {
public:
	explicit Impl(ExporterSettings&& settings)
		: _settings{std::move(settings)}
	{}

	void run() noexcept;

	/// Takes no memory, so it can not fail.
	void stop() noexcept { _context.stop(); }

	void answer() noexcept;

private:
	/// Wait. @return False if this has to stop.
	bool pause(Clock::time_point until) noexcept;

	/// Take note if stop() was called. @return True if that was so now.
	bool noticeStop() noexcept;

	/// Ask the thread of the program for a sign of life, unless it still owes one.
	void probe() noexcept;

	void send() noexcept;

	/// How an operation of the socket has ended
	struct Outcome {
		asio::error_code error{};
		std::size_t      size{0};
	};

	/// Do an operation of the socket. If it takes too long, it is ended with the error `timed_out`.
	/// @param giveUpAt Is sooner afterwards if stop() was called meanwhile.
	/// @param start Begins the operation, and gives it the handler that it gets.
	template<typename F>
	Outcome perform(Clock::time_point& giveUpAt, F&& start);

	/// Send a request to the collector. @return What is wrong, or an empty text.
	std::string request(std::string const& body);

	ExporterSettings                                           _settings;
	asio::io_context                                           _context{1};
	asio::executor_work_guard<asio::io_context::executor_type> _work{_context.get_executor()};
	asio::ip::tcp::socket                                      _socket{_context};
	std::chrono::system_clock::time_point                      _startedAt{std::chrono::system_clock::now()};
	std::atomic<Clock::rep> _askedAt{0};  ///< When a sign of life was asked for, or 0 if there was one
	Histogram               _loopDelay{};
	bool                    _isStopping{false};
	bool                    _isFailing{false};
};


bool
Exporter::Impl::noticeStop() noexcept {
	// There is always work, so only stop() makes this happen.
	if (!_context.stopped()) {
		return false;
	}
	_context.restart();
	_isStopping = true;

	return true;
}


bool
Exporter::Impl::pause(Clock::time_point until) noexcept {
	while (!noticeStop() && Clock::now() < until) {
		_context.run_one_until(until);
	}

	return !_isStopping;
}


void
Exporter::Impl::run() noexcept {
	auto const interval = std::chrono::seconds{_settings.collector.interval};
	auto       nextSend = Clock::now() + interval;
	while (!_isStopping && pause(Clock::now() + ProbeInterval)) {
		probe();

		if (auto const now = Clock::now(); now >= nextSend) {
			send();
			nextSend = std::max(nextSend + interval, now);  // Do not catch up on what a slow collector has missed
		}
	}

	send();  // What has happened since
}


void
Exporter::Impl::probe() noexcept {
	if (!_settings.ask || _askedAt.load(std::memory_order_acquire) != 0) {
		return;
	}

	_askedAt.store(Clock::now().time_since_epoch().count(), std::memory_order_relaxed);
	try {
		_settings.ask();
	} catch (std::exception const&) {  // No memory: ask again later
		_askedAt.store(0, std::memory_order_relaxed);
	}
}


void
Exporter::Impl::answer() noexcept {
	auto const askedAt = _askedAt.load(std::memory_order_relaxed);
	if (askedAt == 0) {  // Nobody has asked
		return;
	}

	_loopDelay.add(Clock::now() - Clock::time_point{Clock::duration{askedAt}});
	if (_settings.update) {
		_settings.update();
	}
	// The next answer can come from another thread, and has to see what this one wrote.
	_askedAt.store(0, std::memory_order_release);
}


void
Exporter::Impl::send() noexcept {
	try {
		auto writer = Writer{_settings.resource, {_startedAt, std::chrono::system_clock::now()}};
		if (_settings.write) {
			_settings.write(writer);
		}
		if (_settings.ask) {
			auto const askedAt  = _askedAt.load(std::memory_order_relaxed);
			auto const stalled  = askedAt == 0 ? Clock::duration{0}
											   : Clock::now() - Clock::time_point{Clock::duration{askedAt}};
			writer.histogram("loop.delay", _loopDelay);
			writer.gauge("loop.stalled", "s", std::chrono::duration<double>{stalled}.count());
		}

		auto const problem = request(writer.take());
		if (problem.empty() == _isFailing) {  // Say it once
			_isFailing = !_isFailing;
			if (_settings.report) {
				_settings.report(problem);
			}
		}
	} catch (std::exception const&) {  // No memory: it is the program that needs it
	}
}


template<typename F>
Exporter::Impl::Outcome
Exporter::Impl::perform(Clock::time_point& giveUpAt, F&& start) {
	auto outcome    = Outcome{};
	auto isDone     = false;
	auto isTooLate  = false;
	auto const done = [&](asio::error_code const& error, std::size_t size) noexcept {
		outcome = {error, size};
		isDone  = true;
	};
	std::forward<F>(start)(done);

	// Never return before it is done: the handler uses these variables.
	while (!isDone) {
		if (isTooLate) {
			_context.run_one();
		} else if (Clock::now() >= giveUpAt) {
			auto ignored = asio::error_code{};
			_socket.close(ignored);
			isTooLate = true;
		} else {
			_context.run_one_until(giveUpAt);
		}
		if (noticeStop()) {  // There is less time than there was
			giveUpAt = std::min(giveUpAt, Clock::now() + ClosingTime);
		}
	}
	if (isTooLate) {
		outcome.error = asio::error::timed_out;
	}

	return outcome;
}


std::string
Exporter::Impl::request(std::string const& body) {
	auto       giveUpAt = Clock::now() + (_isStopping ? ClosingTime : RequestTime);
	auto const endpoint = endpointOf(_settings.collector);
	auto const describe = [](asio::error_code const& error, std::string_view ifTooLate) {
		return error == asio::error::timed_out ? std::string{ifTooLate} : error.message();
	};

	struct Closer {
		~Closer() {
			auto ignored = asio::error_code{};
			socket.close(ignored);
		}
		asio::ip::tcp::socket& socket;
	} const closer{_socket};

	auto openError = asio::error_code{};
	_socket.open(endpoint.protocol(), openError);
	if (openError) {
		return openError == asio::error::address_family_not_supported ? std::string{NoNetwork} : openError.message();
	}

	auto const connected = perform(giveUpAt, [&](auto const& done) {
		_socket.async_connect(endpoint, [done](asio::error_code const& error) noexcept { done(error, 0); });
	});
	if (connected.error) {
		return describe(connected.error, "it does not answer");
	}

	auto const head = std::format("POST /v1/metrics HTTP/1.1\r\nHost: {}\r\nUser-Agent: {}\r\n"
								  "Content-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n",
								  _settings.collector.name(), escape(_settings.resource.service), body.size());
	auto const parts = std::array{asio::buffer(head), asio::buffer(body)};
	auto const sent  = perform(giveUpAt, [&](auto const& done) { asio::async_write(_socket, parts, done); });
	if (sent.error) {
		return describe(sent.error, "it takes too long to read");
	}

	// Only the first line matters: "HTTP/1.1 200 OK"
	constexpr std::size_t StatusEnd = 12;
	auto                  answer    = std::array<char, 256>{};
	auto                  received  = std::size_t{0};
	while (received < StatusEnd) {
		auto const rest = asio::buffer(answer.data() + received, answer.size() - received);
		auto const read = perform(giveUpAt, [&](auto const& done) { _socket.async_read_some(rest, done); });
		if (read.error == asio::error::eof) {
			return "it has closed the connection without an answer";
		}
		if (read.error) {
			return describe(read.error, "it does not answer");
		}
		received += read.size;
	}

	auto const line = std::string_view{answer.data(), received};
	if (!line.starts_with("HTTP/1.")) {
		return "its answer is not HTTP";
	}
	auto const status = line.substr(9, 3);

	return status.starts_with('2') ? std::string{} : std::format("it answered with status {}", escape(status));
}


Exporter::Exporter(ExporterSettings settings)
	: _impl{std::make_unique<Impl>(std::move(settings))}
{}


Exporter::~Exporter() = default;


void
Exporter::run() noexcept {
	_impl->run();
}


void
Exporter::stop() noexcept {
	_impl->stop();
}


void
Exporter::answer() noexcept {
	_impl->answer();
}

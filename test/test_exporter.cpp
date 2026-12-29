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
 * libmetriq Unit Test Suite
 * @file: test/test_exporter.cpp
 *******************************************************************************/
#include "metriq/exporter.hpp"  // Class being tested

#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read_until.hpp>
#include <asio/read.hpp>
#include <asio/write.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

using namespace metriq;
using namespace std::chrono_literals;

using Clock = std::chrono::steady_clock;


namespace {

constexpr auto Deadline = 20s;

constexpr std::string_view Accepted = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}";


/// Texts that several threads add and read.
class Texts {
public:
	void add(std::string_view text) {
		auto const lock = std::scoped_lock{_mutex};
		_texts.emplace_back(text);
	}

	std::vector<std::string> all() const {
		auto const lock = std::scoped_lock{_mutex};
		return _texts;
	}

	bool waitFor(std::size_t count) const {
		for (auto const end = Clock::now() + Deadline; Clock::now() < end; std::this_thread::sleep_for(5ms)) {
			if (all().size() >= count) {
				return true;
			}
		}
		return false;
	}

private:
	mutable std::mutex       _mutex{};
	std::vector<std::string> _texts{};
};


/// Takes one request after the other, and gives the same answer to each. An empty one closes the connection.
class TestServer {
public:
	explicit TestServer(std::string_view answer = Accepted, std::uint16_t port = 0)
		: _acceptor{_context, {asio::ip::address_v4::loopback(), port}}
		, _answer{answer}
		, _thread{[this]() { serve(); }}
	{}

	~TestServer() {
		_isStopping = true;
		// Closing the acceptor in another thread is no safe way to end accept()
		auto socket  = asio::ip::tcp::socket{_context};
		auto ignored = asio::error_code{};
		socket.connect({asio::ip::address_v4::loopback(), port()}, ignored);
		_thread.join();
	}

	std::uint16_t port() const { return _acceptor.local_endpoint().port(); }

	Texts requests{};

private:
	void serve() {
		while (true) {
			auto error  = asio::error_code{};
			auto socket = _acceptor.accept(error);
			if (_isStopping || error) {
				return;
			}
			auto       text   = std::string{};
			auto const head   = asio::read_until(socket, asio::dynamic_buffer(text), "\r\n\r\n", error);
			auto const length = text.find("Content-Length: ");
			if (error || length == std::string::npos) {
				continue;
			}
			auto const size = head + std::stoul(text.substr(length + 16));
			if (text.size() < size) {
				asio::read(socket, asio::dynamic_buffer(text), asio::transfer_exactly(size - text.size()), error);
			}
			if (!error) {
				requests.add(text);
				asio::write(socket, asio::buffer(_answer), error);
			}
		}
	}

	asio::io_context        _context{};
	asio::ip::tcp::acceptor _acceptor;
	std::string             _answer;
	std::atomic<bool>       _isStopping{false};
	std::thread             _thread;
};


/// Lets connections come, but never reads nor answers.
struct SilentServer {
	asio::io_context        context{};
	asio::ip::tcp::acceptor acceptor{context, {asio::ip::address_v4::loopback(), 0}};
};


/// An exporter at work.
class Running {
public:
	explicit Running(ExporterSettings settings)
		: exporter{std::move(settings)}
		, _thread{[this]() noexcept { exporter.run(); }}
	{}
	~Running() { stop(); }

	void stop() {
		if (_thread.joinable()) {
			exporter.stop();
			_thread.join();
		}
	}

	Exporter exporter;

private:
	std::thread _thread;
};


ExporterSettings
settingsFor(std::uint16_t port, Texts& problems) {
	return {
			.collector = {.address = 0x7F000001U, .port = port, .interval = 1},
			.resource  = {"program", "1.2.3", "host/7", "host"},
			.write     = [](Writer& writer) { writer.gauge("answer", "1", 42U); },
			.report    = [&problems](std::string_view problem) { problems.add(problem); },
	};
}

bool
contains(std::string const& text, std::string_view part) {
	return text.find(part) != std::string::npos;
}

}  // anonymous namespace


TEST(TestExporter, sendsAtIntervalsAndAtTheEnd) {
	TestServer server;
	Texts      problems;
	Running    running{settingsFor(server.port(), problems)};
	ASSERT_TRUE(server.requests.waitFor(2));
	auto const before = server.requests.all().size();
	running.stop();

	auto const requests = server.requests.all();
	EXPECT_EQ(before + 1, requests.size());
	auto const& request = requests.back();
	EXPECT_TRUE(request.starts_with("POST /v1/metrics HTTP/1.1\r\nHost: 127.0.0.1:"));
	EXPECT_TRUE(contains(request, "\r\nUser-Agent: program\r\nContent-Type: application/json\r\n"));
	EXPECT_TRUE(contains(request, R"("name":"program.answer")"));
	EXPECT_TRUE(request.ends_with("}]}]}]}"));
	EXPECT_FALSE(contains(request, "loop."));  // It asks nobody
	EXPECT_TRUE(problems.all().empty());
}


TEST(TestExporter, canBeStoppedBeforeItRuns) {
	TestServer server;
	Texts      problems;
	Exporter   exporter{settingsFor(server.port(), problems)};
	exporter.stop();
	auto const begin = Clock::now();
	exporter.run();
	EXPECT_LT(Clock::now() - begin, 1s);
	EXPECT_EQ(1U, server.requests.all().size());
	exporter.stop();  // Once more does no harm
}


TEST(TestExporter, neverNeedsToRun) {
	Texts    problems;
	Exporter exporter{settingsFor(1, problems)};
	EXPECT_TRUE(problems.all().empty());
}


TEST(TestExporter, tellsOnceThatTheCollectorIsGoneAndOnceThatItIsBack) {
	auto const port = TestServer{}.port();
	Texts      problems;
	Running    running{settingsFor(port, problems)};
	ASSERT_TRUE(problems.waitFor(1));
	std::this_thread::sleep_for(2200ms);
	ASSERT_EQ(1U, problems.all().size());
	EXPECT_FALSE(problems.all()[0].empty());
	{
		TestServer const server{Accepted, port};
		ASSERT_TRUE(problems.waitFor(2));
		EXPECT_EQ("", problems.all()[1]);
	}
	ASSERT_TRUE(problems.waitFor(3));
	EXPECT_FALSE(problems.all()[2].empty());
}


TEST(TestExporter, answersThatAreNoSuccess) {
	std::pair<std::string_view, std::string_view> const cases[] = {
			{"HTTP/1.1 404 Not Found\r\n\r\n", "it answered with status 404"},
			{"HTTP/1.1 \"\n\x01 \r\n\r\n", "it answered with status \\\"??"},
			{"SSH-2.0-OpenSSH_9.6\r\n", "its answer is not HTTP"},
			{"HTTP/1.1 20", "it has closed the connection without an answer"},
			{"", "it has closed the connection without an answer"},
	};
	for (auto const& [answer, problem] : cases) {
		TestServer server{answer};
		Texts      problems;
		Exporter   exporter{settingsFor(server.port(), problems)};
		exporter.stop();
		exporter.run();
		ASSERT_EQ(1U, problems.all().size()) << problem;
		EXPECT_EQ(problem, problems.all()[0]);
	}
}


TEST(TestExporter, silentCollectorDoesNotHoldUpTheEnd) {
	SilentServer const server;
	Texts              problems;
	Running            running{settingsFor(server.acceptor.local_endpoint().port(), problems)};
	std::this_thread::sleep_for(1500ms);  // The first request waits for its answer
	auto const begin = Clock::now();
	running.stop();
	auto const time = Clock::now() - begin;
	EXPECT_GT(time, 1500ms);  // Once for this one, and once for the last numbers
	EXPECT_LT(time, 3s);
	ASSERT_EQ(1U, problems.all().size());
	EXPECT_EQ("it does not answer", problems.all()[0]);
}


TEST(TestExporter, collectorThatDoesNotRead) {
	SilentServer const server;
	Texts              problems;
	auto               settings = settingsFor(server.acceptor.local_endpoint().port(), problems);
	settings.write              = [](Writer& writer) {
		writer.beginMetric("large", "1", Writer::Kind::Gauge);
		writer.number({{"text", std::string(8U << 20U, 'x')}}, 1U);
		writer.endMetric();
	};
	Exporter exporter{std::move(settings)};
	exporter.stop();
	exporter.run();
	ASSERT_EQ(1U, problems.all().size());
	EXPECT_EQ("it takes too long to read", problems.all()[0]);
}


TEST(TestExporter, givesUpOnASilentCollectorWhileTheProgramRuns) {
	SilentServer const server;
	Texts              problems;
	Running            running{settingsFor(server.acceptor.local_endpoint().port(), problems)};
	auto const         begin = Clock::now();
	ASSERT_TRUE(problems.waitFor(1));
	EXPECT_GT(Clock::now() - begin, Exporter::RequestTime);
	EXPECT_EQ("it does not answer", problems.all()[0]);
}


TEST(TestExporter, readsInTheThreadOfTheProgram) {
	TestServer       server;
	Texts            problems;
	asio::io_context program;
	auto             work     = asio::make_work_guard(program);
	auto             updates  = 0;  // Not atomic: only the thread of the program may touch it
	Exporter*        exporter = nullptr;
	auto             settings = settingsFor(server.port(), problems);
	settings.ask              = [&]() { asio::post(program, [&exporter]() { exporter->answer(); }); };
	settings.update           = [&updates, &program]() {
		if (++updates == 3) {
			program.stop();
		}
	};
	Running running{std::move(settings)};
	exporter = &running.exporter;
	exporter->answer();  // Nobody has asked: that does not count
	program.run();
	EXPECT_EQ(3, updates);
	running.stop();

	auto const request = server.requests.all().back();
	EXPECT_TRUE(contains(request, R"("name":"program.loop.delay")"));
	EXPECT_TRUE(contains(request, R"(,"count":"3","sum":)"));
	EXPECT_TRUE(contains(request, R"("name":"program.loop.stalled")"));
}


TEST(TestExporter, tellsHowLongTheProgramIsStuck) {
	TestServer        server;
	Texts             problems;
	std::atomic<int>  asked{0};
	auto              settings = settingsFor(server.port(), problems);
	settings.ask               = [&asked]() noexcept { ++asked; };  // There is no answer
	Running running{std::move(settings)};
	ASSERT_TRUE(server.requests.waitFor(3));
	running.stop();
	EXPECT_EQ(1, asked);  // It still owes that one
	auto const request = server.requests.all().back();
	auto const stalled = request.find("loop.stalled");
	ASSERT_NE(std::string::npos, stalled);
	auto const value = request.find("asDouble\":", stalled);
	ASSERT_NE(std::string::npos, value);
	EXPECT_GT(std::stod(request.substr(value + 10)), 1.0);
}


TEST(TestExporter, outOfMemoryItTriesAgain) {
	TestServer       server;
	Texts            problems;
	std::atomic<int> asked{0};
	std::atomic<int> writes{0};
	auto             settings = settingsFor(server.port(), problems);
	settings.ask              = [&asked]() {
		++asked;
		throw std::bad_alloc{};
	};
	settings.write = [&writes](Writer& writer) {
		if (++writes == 1) {
			throw std::bad_alloc{};
		}
		writer.gauge("answer", "1", 42U);
	};
	Running running{std::move(settings)};
	ASSERT_TRUE(server.requests.waitFor(1));
	running.stop();
	EXPECT_GE(writes, 2);
	EXPECT_GE(asked, 2);
	EXPECT_TRUE(problems.all().empty());
}

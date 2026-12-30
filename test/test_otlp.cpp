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
 * @file: test/test_otlp.cpp
 *******************************************************************************/
#include "metriq/otlp.hpp"  // Class being tested

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>

using namespace metriq;
using namespace std::chrono_literals;


namespace {

Period
period() {
	auto const start = std::chrono::system_clock::time_point{100s};

	// The clock of some systems counts microseconds
	return {.startedAt = start, .now = start + 1us};
}

Writer
makeWriter(Resource const& resource = {"program", "1.2.3", "host/7", "host"}) {
	return Writer{resource, period()};
}

constexpr std::string_view Times =
		R"("startTimeUnixNano":"100000000000","timeUnixNano":"100000001000")";

}  // anonymous namespace


TEST(TestOtlp, wholeRequest) {
	auto writer = makeWriter();
	writer.total("sent", "By", 5U);
	writer.gauge("load", "1", 1.5);
	auto const times = std::string{Times};
	EXPECT_EQ(R"({"resourceMetrics":[{"resource":{"attributes":[)"
			  R"({"key":"service.name","value":{"stringValue":"program"}},)"
			  R"({"key":"service.version","value":{"stringValue":"1.2.3"}},)"
			  R"({"key":"service.instance.id","value":{"stringValue":"host/7"}},)"
			  R"({"key":"host.name","value":{"stringValue":"host"}}]},)"
			  R"("scopeMetrics":[{"scope":{"name":"program"},"metrics":[)"
			  R"({"name":"program.sent","unit":"By","sum":{"aggregationTemporality":2,"isMonotonic":true,)"
			  R"("dataPoints":[{"attributes":[],)" + times + R"(,"asInt":"5"}]}},)"
			  R"({"name":"program.load","unit":"1","gauge":{"dataPoints":[{"attributes":[],)" + times
			  + R"(,"asDouble":1.5}]}}]}]}]})",
			  writer.take());
}


TEST(TestOtlp, namesCanNotBreakTheText) {
	EXPECT_EQ(R"(a\"b\\c?d??)", escape("a\"b\\c\nd\xc3\xa9"));

	auto writer = makeWriter({"program", "\"", "a\"b", "\n"});
	writer.beginMetric("x", "1", Writer::Kind::Gauge);
	writer.number({{"for", "\"}]"}}, 1U);
	writer.endMetric();
	auto const text = writer.take();
	EXPECT_NE(std::string::npos, text.find(R"("stringValue":"a\"b")"));
	EXPECT_NE(std::string::npos, text.find(R"({"key":"for","value":{"stringValue":"\"}]"}})"));
	EXPECT_EQ(std::string::npos, text.find('\n'));
}


// std::format of Apple's clang 21 ends the program.
TEST(TestOtlp, longTexts) {
	for (auto const size : {255U, 256U, 257U, 1000U, 100000U}) {
		auto const text   = std::string(size, 'x');
		auto       writer = makeWriter({text, "1", "2", text});
		writer.beginMetric(text, "1", Writer::Kind::Gauge);
		writer.number({{"for", text}}, 1U);
		writer.endMetric();
		auto const all = writer.take();
		EXPECT_NE(std::string::npos, all.find(R"({"key":"host.name","value":{"stringValue":")" + text + R"("}})"));
		EXPECT_NE(std::string::npos, all.find(R"({"name":")" + text + "." + text + R"(","unit":"1",)"));
		EXPECT_NE(std::string::npos, all.find(R"({"key":"for","value":{"stringValue":")" + text + R"("}})"));
	}
}


TEST(TestOtlp, severalNumbersOfAMetric) {
	auto writer = makeWriter();
	writer.beginMetric("io", "By", Writer::Kind::Total);
	writer.number({{"direction", "read"}, {"kind", "file"}}, 1U);
	writer.number({{"direction", "write"}}, std::numeric_limits<std::uint64_t>::max());
	writer.endMetric();
	auto const text = writer.take();
	EXPECT_NE(std::string::npos,
			  text.find(R"("dataPoints":[{"attributes":[{"key":"direction","value":{"stringValue":"read"}},)"
						R"({"key":"kind","value":{"stringValue":"file"}}],)"));
	EXPECT_NE(std::string::npos, text.find(R"(,"asInt":"1"},{"attributes":[)"));
	EXPECT_NE(std::string::npos, text.find(R"("asInt":"18446744073709551615"}]}})"));
}


TEST(TestOtlp, histogramInSeconds) {
	auto histogram = Histogram{};
	histogram.add(20us);
	histogram.add(30s);
	auto writer = makeWriter();
	writer.histogram("duration", histogram);
	auto const text = writer.take();
	EXPECT_NE(std::string::npos, text.find(R"("name":"program.duration","unit":"s","histogram":)"));
	EXPECT_NE(std::string::npos, text.find(R"("count":"2","sum":30.00002,"bucketCounts":["0","1","0",)"));
	EXPECT_NE(std::string::npos, text.find(R"("explicitBounds":[1e-05,2.5e-05,5e-05,)"));
	EXPECT_EQ(std::ranges::count(text, '{'), std::ranges::count(text, '}'));
	EXPECT_EQ(std::ranges::count(text, '['), std::ranges::count(text, ']'));
}


TEST(TestOtlp, numbersThatJsonDoesNotHave) {
	auto writer = makeWriter();
	writer.gauge("a", "1", std::numeric_limits<double>::infinity());
	writer.gauge("b", "1", std::numeric_limits<double>::quiet_NaN());
	auto const text = writer.take();
	EXPECT_EQ(std::string::npos, text.find("inf"));
	EXPECT_EQ(std::string::npos, text.find("nan"));
}

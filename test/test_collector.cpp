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
 * @file: test/test_collector.cpp
 *******************************************************************************/
#include "metriq/collector.hpp"  // Class being tested

#include <gtest/gtest.h>

using namespace metriq;


namespace {

std::string
nameOf(std::string_view url) {
	auto const collector = parseCollector(url);

	return collector ? collector->name() : "none";
}

}  // anonymous namespace


TEST(TestCollector, addressesOfThisComputer) {
	EXPECT_EQ("127.0.0.1:4318", nameOf("http://127.0.0.1"));
	EXPECT_EQ("127.0.0.1:9", nameOf("http://127.0.0.1:9"));
	EXPECT_EQ("127.1.20.255:65535", nameOf("http://127.1.20.255:65535"));
	EXPECT_EQ("[::1]:4318", nameOf("http://[::1]"));
	EXPECT_EQ("[::1]:80", nameOf("http://[::1]:80"));
	EXPECT_EQ(Collector::DefaultInterval, parseCollector("http://127.0.0.1")->interval);
}


TEST(TestCollector, nothingElseIsAccepted) {
	for (auto const* url :
		 {"", "yes", "127.0.0.1:4318", "https://127.0.0.1", "http://", "http://localhost:4318", "http://10.0.0.1:4318",
		  "http://127.0.0", "http://127.0.0.", "http://127.0.0.256", "http://127.0.0.1.1", "http://127.0.0.-1",
		  "http://127.0.0.1:", "http://127.0.0.1:0", "http://127.0.0.1:65536", "http://127.0.0.1:+80",
		  "http://127.0.0.1:4318/", "http://127.0.0.1/v1/metrics", "http://127.0.0.1 ", "http://127.0.0.1@10.0.0.1",
		  "http://[::]", "http://[::1", "http://[::1]4318"}) {
		EXPECT_EQ("none", nameOf(url)) << url;
	}
}

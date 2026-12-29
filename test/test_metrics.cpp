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
 * @file: test/test_metrics.cpp
 *******************************************************************************/
#include "metriq/metrics.hpp"  // Class being tested

#include <gtest/gtest.h>

using namespace metriq;
using namespace std::chrono_literals;


namespace {

/// Index of the bucket that a duration is counted in
std::size_t
bucketOf(std::chrono::nanoseconds duration) {
	auto histogram = Histogram{};
	histogram.add(duration);
	for (std::size_t i = 0; i < histogram.buckets().size(); ++i) {
		if (histogram.buckets()[i].get() == 1) {
			return i;
		}
	}

	return histogram.buckets().size();
}

}  // anonymous namespace


TEST(TestMetrics, boundsBelongToTheirBucket) {
	EXPECT_EQ(0U, bucketOf(0ns));
	EXPECT_EQ(0U, bucketOf(-5us));
	EXPECT_EQ(0U, bucketOf(10us));
	EXPECT_EQ(1U, bucketOf(10us + 1ns));
	EXPECT_EQ(1U, bucketOf(25us));
	EXPECT_EQ(6U, bucketOf(1ms));
	EXPECT_EQ(17U, bucketOf(10s));
	EXPECT_EQ(18U, bucketOf(10s + 1ns));
	EXPECT_EQ(19U, bucketOf(60s));
	EXPECT_EQ(20U, bucketOf(60s + 1ns));
	EXPECT_EQ(20U, bucketOf(24h * 365));
}


TEST(TestMetrics, histogramHasTheSum) {
	auto histogram = Histogram{};
	histogram.add(3ms);
	histogram.add(4s);
	histogram.add(-1s);
	EXPECT_EQ(4003ms, histogram.sum());
}


TEST(TestMetrics, peakBeginsAnewOnceItIsRead) {
	auto peak = Peak{};
	peak.add(3);
	peak.add(7);
	peak.add(5);
	EXPECT_EQ(7U, peak.take());
	EXPECT_EQ(0U, peak.take());
	peak.add(2);
	EXPECT_EQ(2U, peak.take());
}


TEST(TestMetrics, counterCountsAndCanBeSet) {
	auto counter = Counter{};
	counter.add(2);
	counter.add(3);
	EXPECT_EQ(5U, counter.get());
	counter.set(1);
	EXPECT_EQ(1U, counter.get());
}

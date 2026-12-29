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
#include <metriq/exporter.hpp>

#include <cstdlib>  // EXIT_SUCCESS
#include <iostream>


int main() {
	metriq::Exporter exporter{{
			.collector = {.address = 0x7F000001U, .port = 1},
			.resource  = {"example", "1.0", "1", "localhost"},
			.write     = [](metriq::Writer& writer) { writer.gauge("answer", "1", 42U); },
			.report    = [](std::string_view problem) { std::cout << "Nobody there, as expected: " << problem << '\n'; },
	}};
	exporter.stop();
	exporter.run();

	return EXIT_SUCCESS;
}

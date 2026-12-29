libmetriq
==================
[![CI][ci-shield]][ci-link]
[![License][license-shield]][license-link]

[ci-shield]: https://github.com/abbyssoul/libmetriq/actions/workflows/ci.yml/badge.svg
[ci-link]: https://github.com/abbyssoul/libmetriq/actions/workflows/ci.yml
[license-shield]: https://img.shields.io/badge/License-Apache%202.0-blue.svg
[license-link]: https://opensource.org/licenses/Apache-2.0

**libmetriq** sends the metrics of a server to an [OpenTelemetry](https://opentelemetry.io) collector, such as Grafana
Alloy or the OpenTelemetry Collector, without the server ever waiting for it.

- It speaks OTLP over HTTP with JSON: small, and nothing but [Asio](https://think-async.com/Asio/) is needed for it.
- `Counter`, `Peak` and `Histogram` have a fixed size. One thread adds to them, and another one may read them meanwhile.
- A collector that is slow or gone costs nothing but its numbers, which it gets next time: they are totals. The problem is
  reported once, and once more when it is over.
- The last numbers are sent when the program ends, which takes 2 seconds at most.
- It can tell how long others wait for the thread that does the work of the program, and for how long it is stuck.
- The collector has to run on the same computer. That one can pass the numbers on, with encryption and a password.

```cpp
#include <metriq/exporter.hpp>

#include <thread>

int
main() {
	metriq::Counter requests;

	metriq::Exporter exporter{{
			.collector = metriq::parseCollector("http://127.0.0.1:4318").value(),
			.resource  = {.service = "example", .version = "1.0", .instance = "1", .host = "localhost"},
			.write     = [&](metriq::Writer& writer) { writer.total("requests", "{request}", requests.get()); },
	}};
	std::thread thread{[&]() { exporter.run(); }};  // The library has no threads of its own

	requests.add(1);

	exporter.stop();
	thread.join();
}
```

This sends `example.requests` every 15 seconds. It is for applications: a library should only count, and let the
application read its numbers.

## Building

It needs a C++23 compiler, [Conan 2](https://conan.io) and CMake:

```shell
./configure
make test
```

`conan create . -s compiler.cppstd=23` builds and tests the package. CMake projects link `libmetriq::libmetriq`.

## Licensing

Apache License 2.0, see [LICENSE](LICENSE).

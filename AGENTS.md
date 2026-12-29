# Working on libmetriq

libmetriq sends the metrics of applications, such as apsiod and libtribe's `tribe_peer`, to a collector: OTLP over HTTP with
JSON. Read [the conventions](docs/coding_convention.md) before writing or reviewing C++ here.

- **The program never waits for the collector.** Only the thread in `Exporter::run` talks to it, and the application owns
  that thread: the library creates none.
- **The end is limited too**: `ClosingTime`, twice at most. Every wait goes through `perform`, which notices `stop`. An
  operation of Asio that is given up is still waited for, as its handler uses variables of the caller.
- `stop` is `io_context::stop`, so that it can not fail and works before `run`. Never post it as a job.
- Out of memory, or with a collector that is gone, it goes on and tries again. A problem is reported once.
- Never use the name of a client or a file as an attribute: each value is a series of its own at the collector.
- Only collectors on the same computer: nothing is encrypted. Names are not resolved, as that can take long.
- Asio is not in the public headers. Windows and macOS can only be tested by CI.
- Users pin a commit: after a change, move the pin in their `ci/export-deps.sh`.
- Follow [CONTRIBUTING.md](CONTRIBUTING.md): register new test files in `test/CMakeLists.txt`, and run `make test` and
  `make codecheck`.

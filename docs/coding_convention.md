# C++ coding conventions

libmetriq follows [libsolace's conventions](https://github.com/abbyssoul/libsolace/blob/master/docs/coding_convention.md) for
formatting, naming, `const` and documentation, with these differences:

- It does not depend on libsolace, so that any application can use it. It uses the standard library and Asio.
- It starts one thread and allocates its queue in the constructor of `Log`. That is what an application asks for when it
  creates one. Nothing else in it may start threads, and libraries that need to log must not depend on it: they take an
  interface from the application, as libapsio does with `LogSink`.
- Public code lives in `namespace metriq`. Public headers go in `include/metriq/<name>.hpp` and use `#pragma once` plus a
  `METRIQ_<BASENAME>_HPP` include guard.
- Require C++23 or newer.
- Run `make test` and `make codecheck` before submitting.

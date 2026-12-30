# TinyLogLibrary (vendored)

- Upstream: https://github.com/xyhez/TinyLogLibrary
- Snapshot commit: `b2191269ef25ae2eb3f8d61864e6bd9328f995bf`
- License: MIT (see upstream `docs/README.md`)

## Local modifications

1. `include/tiny_log/src/Registry.cpp`: the default logger no longer opens the
   hard-coded `TINY_LOG_PROJECT_ROOT/logfile/log.txt`; DNote configures its
   `RotatingFileSink` destination in `src/util/Logging.cpp`.
2. `CMakeLists.txt`: minimal library-only target (`tiny_log`, C++20) instead of
   the upstream test/benchmark build.

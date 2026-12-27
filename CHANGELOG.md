## v0.6.0

- Close log files before reopening them in the Windows concurrency test (a45b90c)
- Allow MSVC STL transitive C headers in lightweight checks (b28849c)
- Reduce default header dependencies and benchmark consumer compilation (ec3cf46)
- Automate version PRs and prereleases, add repository rulesets and C++23 CI (2e2b12d)
- Optimize file logging and add bounded async writes and framework benchmarks (88f2eee)
- Retrigger CI after macos runner cancellation (5df40a0)
- Keep fuzz regression tests buildable on C++11 and C++14 (8d905c2)
- Add fuzz failure shrinking, richer domains, and corpus IO (a51be85)
- Complete fuzzing with a built-in domain runner and TDD regressions (#56) (7ed2724)
- Default CHECK to errors; auto fixture setup; timeout and death tests (#55) (789119d)

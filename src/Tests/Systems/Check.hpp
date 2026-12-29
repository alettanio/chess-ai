#pragma once
#include <chrono>
#include <cmath>
#include <iostream>

// Works in every configuration, unlike assert, and names the failed condition.
inline int g_Failures = 0, g_Checks = 0;
#define CHECK(condition) do { ++g_Checks; if (!(condition)) { ++g_Failures; std::cout << "FAILED " << __FILE__ << ":" << __LINE__ << "  " << #condition << "\n"; } } while (0)
#define CHECK_NEAR(a, b, tolerance) do { ++g_Checks; const double left = double(a), right = double(b); if (!(std::abs(left - right) <= (tolerance))) { ++g_Failures; \
    std::cout << "FAILED " << __FILE__ << ":" << __LINE__ << "  " << #a << " = " << left << ", expected " << right << "\n"; } } while (0)
inline int Finish(const char* name) {
    std::cout << name << ": " << g_Checks - g_Failures << " of " << g_Checks << " checks passed\n";
    return g_Failures ? 1 : 0;
}
template<class F> double Milliseconds(F&& run) {
    const auto start = std::chrono::steady_clock::now();
    run();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

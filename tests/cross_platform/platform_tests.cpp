#include <gtest/gtest.h>

#include "utils/profiler.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace sivert::tests {

// Cross-platform tests that exercise behavior guaranteed by std::filesystem
// and host intrinsics, without depending on compiler subprocesses, standard
// library modules, or timing-based assertions.

class CrossPlatformTest : public ::testing::Test {
 protected:
  void SetUp() override {
    test_dir =
        std::filesystem::temp_directory_path() / "sivert_cross_platform_tests";
    std::filesystem::remove_all(test_dir);
    std::filesystem::create_directories(test_dir);
  }

  void TearDown() override { std::filesystem::remove_all(test_dir); }

  std::filesystem::path test_dir;
};

TEST_F(CrossPlatformTest, TempDirRoundTrip) {
  auto nested = test_dir / "a" / "b" / "c";
  std::filesystem::create_directories(nested);
  ASSERT_TRUE(std::filesystem::exists(nested));

  auto file = nested / "data.txt";
  {
    std::ofstream out(file);
    out << "content";
  }
  ASSERT_TRUE(std::filesystem::exists(file));
  EXPECT_EQ(std::filesystem::file_size(file), 7);
  EXPECT_TRUE(std::filesystem::is_regular_file(file));
}

TEST_F(CrossPlatformTest, PathSeparatorUsesPlatformConvention) {
  auto sep = std::filesystem::path::preferred_separator;

  // A path built from components always uses the native separator.
  std::filesystem::path joined = std::filesystem::path("a") / "b";
  EXPECT_EQ(joined.string().find('\\') != std::string::npos,
            sep == '\\');
  EXPECT_EQ(joined.string().find('/') != std::string::npos, sep == '/');

#if defined(_WIN32)
  EXPECT_EQ(sep, L'\\');
  // Windows paths are case-insensitive by default, POSIX paths are not.
  EXPECT_EQ(std::filesystem::path("A") == std::filesystem::path("a"), true);
#else
  EXPECT_EQ(sep, '/');
  EXPECT_EQ(std::filesystem::path("A") == std::filesystem::path("a"), false);
#endif
}

TEST_F(CrossPlatformTest, UnicodePathSupport) {
  auto unicode_file = test_dir / "t\u00e9st\u00e9.txt";
  {
    std::ofstream out(unicode_file);
    out << "unicode";
  }
  EXPECT_TRUE(std::filesystem::exists(unicode_file));
}

TEST_F(CrossPlatformTest, RemoveAllIsIdempotent) {
  EXPECT_TRUE(std::filesystem::remove_all(test_dir) > 0 ||
              !std::filesystem::exists(test_dir));
  EXPECT_FALSE(std::filesystem::exists(test_dir));
  // Removing a non-existent path is not an error.
  std::error_code ec;
  std::filesystem::remove_all(test_dir, ec);
  EXPECT_FALSE(ec);
}

TEST_F(CrossPlatformTest, PermissionsBitmask) {
  auto file = test_dir / "exec.sh";
  {
    std::ofstream out(file);
    out << "#!/bin/sh\n";
  }

#if defined(_WIN32)
  // Windows has no POSIX permissions; read-only is the meaningful bit.
  EXPECT_TRUE(std::filesystem::is_regular_file(file));
#else
  auto perms = std::filesystem::status(file).permissions();
  EXPECT_NE(perms & std::filesystem::perms::owner_read,
            std::filesystem::perms::none);
  EXPECT_NE(perms & std::filesystem::perms::owner_write,
            std::filesystem::perms::none);
#endif
}

class ArchitectureTest : public ::testing::Test {};

TEST_F(ArchitectureTest, PointerSizeConsistency) {
  // Pointer width must match the host address width across all platforms.
  EXPECT_EQ(sizeof(void*), sizeof(std::uintptr_t));
  EXPECT_EQ(sizeof(void*), sizeof(std::size_t));
  EXPECT_TRUE(sizeof(void*) == 4 || sizeof(void*) == 8);
}

TEST_F(ArchitectureTest, IntegerWidths) {
  EXPECT_EQ(sizeof(std::int8_t), 1);
  EXPECT_EQ(sizeof(std::int16_t), 2);
  EXPECT_EQ(sizeof(std::int32_t), 4);
  EXPECT_EQ(sizeof(std::int64_t), 8);
}

TEST_F(ArchitectureTest, EndiannessDetectionIsConsistent) {
  // Self-check: whether the host is little- or big-endian must agree with a
  // run-time memcpy probe.
  const std::uint32_t value = 0x12345678u;
  std::uint8_t bytes[4];
  std::memcpy(bytes, &value, sizeof(value));

  const bool little_endian = bytes[0] == 0x78u;
  const bool big_endian = bytes[0] == 0x12u;
  EXPECT_TRUE(little_endian || big_endian);
  EXPECT_NE(little_endian, big_endian);
}

class PerformanceInfrastructureTest : public ::testing::Test {
 protected:
  void SetUp() override { profiler::Profiler::instance().clear(); }

  void TearDown() override { profiler::Profiler::instance().clear(); }
};

TEST_F(PerformanceInfrastructureTest, TimerReportsNonNegativeElapsed) {
  profiler::Timer timer;
  EXPECT_GE(timer.elapsed_ms(), 0.0);
  EXPECT_GE(timer.elapsed_us(), 0.0);

  timer.reset();
  EXPECT_GE(timer.elapsed().count(), 0);
}

TEST_F(PerformanceInfrastructureTest, ProfilerRecordsMeasurements) {
  auto& profiler = profiler::Profiler::instance();
  profiler.enable(true);

  profiler.begin_measurement("phase_a");
  profiler.end_measurement("phase_a");

  auto measurements = profiler.get_measurements();
  ASSERT_EQ(measurements.size(), 1);
  EXPECT_EQ(measurements[0].name, "phase_a");
  EXPECT_EQ(measurements[0].call_count, 1);

  profiler.enable(false);
}

TEST_F(PerformanceInfrastructureTest, DisabledProfilerRecordsNothing) {
  auto& profiler = profiler::Profiler::instance();
  profiler.enable(false);

  profiler.begin_measurement("ignored");
  profiler.end_measurement("ignored");

  EXPECT_TRUE(profiler.get_measurements().empty());
}

TEST_F(PerformanceInfrastructureTest, MemoryTrackingTracksAllocations) {
  auto& profiler = profiler::Profiler::instance();
  profiler.enable(true);

  profiler.record_allocation(100);
  auto snapshot = profiler.get_memory_snapshot();
  EXPECT_GE(snapshot.heap_allocated, 100);
  EXPECT_EQ(snapshot.current_usage, 100);
  EXPECT_GE(snapshot.peak_usage, 100);

  profiler.record_deallocation(40);
  snapshot = profiler.get_memory_snapshot();
  EXPECT_EQ(snapshot.current_usage, 60);

  profiler.enable(false);
}

TEST_F(PerformanceInfrastructureTest, ClearResetsState) {
  auto& profiler = profiler::Profiler::instance();
  profiler.enable(true);

  profiler.begin_measurement("x");
  profiler.end_measurement("x");
  profiler.record_allocation(50);

  profiler.clear();
  EXPECT_TRUE(profiler.get_measurements().empty());
  EXPECT_EQ(profiler.get_memory_snapshot().heap_allocated, 0);

  profiler.enable(false);
}

TEST_F(PerformanceInfrastructureTest, BenchmarkRecordsIterationCount) {
  auto result = profiler::Benchmark::run(
      "busy_loop", []() {}, 25);

  EXPECT_EQ(result.name, "busy_loop");
  EXPECT_EQ(result.iterations, 25);
  EXPECT_GE(result.total_time.count(), 0);
  EXPECT_GE(result.average_ns(), 0.0);
  EXPECT_GE(result.ops_per_second(), 0.0);
}

}  // namespace sivert::tests
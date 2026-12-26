#include "bench/income_math.h"

#include <cmath>
#include <cstdio>
#include <vector>

// Tests for the engine-free half of incomebench: what the measured incomes
// say about how many workers to make.

static int g_income_fails = 0;

static void income_check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: income: %s\n", what);
    ++g_income_fails;
  }
}

static bool income_near(double a, double b) { return std::fabs(a - b) < 1e-6; }

static void test_income_payback() {
  // 40 minerals more per 1000 frames: 62.5 come back in 1562.5 frames, after
  // the 300 it took to make the worker.
  income_check(income_near(income_payback(40, 62.5, 300), 1862.5), "payback counts the build time and the cost");
  income_check(income_payback(0, 62.5, 300) < 0, "a worker that adds nothing never pays back");
  income_check(income_payback(-3, 62.5, 300) < 0, "a worker that costs income never pays back");
}

static void test_income_saturation() {
  const std::vector<IncomePatch> even(8, IncomePatch{160, 80});
  income_check(income_near(income_saturation(even), 16), "eight patches, two workers each");
  income_check(income_near(income_saturation({{120, 80}, {200, 80}}), 4), "far patches take more workers than near ones");
}

static void test_income_ideal() {
  const std::vector<IncomePatch> two = {{200, 80}, {120, 80}};
  income_check(income_near(income_ideal(0, two), 0), "no workers, no income");
  income_check(income_near(income_ideal(1, two), 8000.0 / 120), "the first worker takes the short trip");
  income_check(income_near(income_ideal(2.5, two), 8000.0 / 80 + 8000.0 / 200), "the near patch full, one worker on the far one");
  income_check(income_near(income_ideal(4, two), 200), "both patches busy all the time");
  income_check(income_near(income_ideal(30, two), 200), "more workers than that add nothing");
}

static void test_income_best_count() {
  // 50 each up to four workers, 10 for the fifth, nothing for the sixth.
  const std::vector<IncomePoint> p = {{1, 50}, {2, 100}, {3, 150}, {4, 200}, {5, 210}, {6, 210}};
  income_check(income_best_count(p, 2000, 62.5, 300) == 4, "2000 frames: the fifth worker brings 17 and costs 62.5");
  income_check(income_best_count(p, 10000, 62.5, 300) == 5, "10000 frames: the fifth worker brings 97");
  income_check(income_best_count(p, 1000000, 62.5, 300) == 5, "the sixth never brings anything");
  income_check(income_best_count(p, 200, 62.5, 300) == 1, "less time than it takes to build one: make none");
  income_check(income_best_count({}, 1000, 62.5, 300) == 0, "nothing measured");
}

static void test_income_parse_counts() {
  income_check(income_parse_counts("3-6") == std::vector<int>({3, 4, 5, 6}), "a range");
  income_check(income_parse_counts("16,4,8-9") == std::vector<int>({4, 8, 9, 16}), "a list with a range, in order");
  income_check(income_parse_counts("4,4,3-5") == std::vector<int>({3, 4, 5}), "every count once");
  income_check(income_parse_counts("").empty(), "empty text");
  income_check(income_parse_counts("0-4").empty(), "zero workers earn nothing to measure");
  income_check(income_parse_counts("6-3").empty(), "a range that runs backwards");
  income_check(income_parse_counts("4,x").empty(), "not a number");
  income_check(income_parse_counts("1-500").empty(), "more workers than a player can have");
}

int run_income_tests() {
  g_income_fails = 0;
  test_income_payback();
  test_income_saturation();
  test_income_ideal();
  test_income_best_count();
  test_income_parse_counts();
  return g_income_fails;
}

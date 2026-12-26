#pragma once

// What the incomes measured by incomebench say about how many workers to
// make. No engine in here; see bench/incomebench.cpp.
//
// Incomes are minerals per 1000 frames, times are frames.

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

// One mineral field, in mean frames from one load to the next.
struct IncomePatch {
  double trip = 0;  // with one worker that has the field to itself
  double hold = 0;  // with a queue that never runs dry
};

struct IncomePoint {
  int workers = 0;
  double income = 0;
};

enum { IncomeLoad = 8 };         // minerals a worker carries
enum { IncomeMaxWorkers = 200 };

// Frames from the order to train a worker until it has brought back its
// cost, when it adds `gain` to the income. Negative: never.
inline double income_payback(double gain, double cost, double build_frames) {
  if (gain <= 0) {
    return -1;
  }
  return build_frames + cost * 1000 / gain;
}

// The number of workers that keep every patch busy if none ever waits.
inline double income_saturation(const std::vector<IncomePatch>& patches) {
  double n = 0;
  for (const IncomePatch& p : patches) {
    n += p.trip / p.hold;
  }
  return n;
}

// About the most `workers` can bring in: short trips first, and no worker
// ever finds its patch taken.
inline double income_ideal(double workers, std::vector<IncomePatch> patches) {
  std::sort(patches.begin(), patches.end(), [](const IncomePatch& a, const IncomePatch& b) { return a.trip < b.trip; });
  double income = 0;
  for (const IncomePatch& p : patches) {
    const double n = std::min(workers, p.trip / p.hold);
    income += n * IncomeLoad * 1000 / p.trip;
    workers -= n;
  }
  return income;
}

// How many workers to have if the game's next `frames` frames are all that
// counts: the measured count that is furthest ahead by then, with every
// worker paid for and mining only once it is built. The fewest of them when
// several are equally good. 0: nothing measured.
inline int income_best_count(const std::vector<IncomePoint>& points, double frames, double cost, double build_frames) {
  const double mining = std::max(0.0, frames - build_frames);
  int best = 0;
  double best_value = 0;
  for (const IncomePoint& p : points) {
    const double value = p.income * mining / 1000 - cost * p.workers;
    if (best == 0 || value > best_value || (value == best_value && p.workers < best)) {
      best = p.workers;
      best_value = value;
    }
  }
  return best;
}

// "1-30", "4,8,12-16": every count once, ascending. Empty if the text is not
// such a list.
inline std::vector<int> income_parse_counts(const std::string& text) {
  std::vector<int> out;
  const char* s = text.c_str();
  auto number = [&](int* v) {
    if (*s < '0' || *s > '9') {
      return false;
    }
    char* end = nullptr;
    const long n = std::strtol(s, &end, 10);
    s = end;
    if (n < 1 || n > IncomeMaxWorkers) {
      return false;
    }
    *v = (int)n;
    return true;
  };
  for (;;) {
    int a = 0;
    if (!number(&a)) {
      return {};
    }
    int b = a;
    if (*s == '-') {
      ++s;
      if (!number(&b) || b < a) {
        return {};
      }
    }
    for (int i = a; i <= b; ++i) {
      out.push_back(i);
    }
    if (!*s) {
      break;
    }
    if (*s++ != ',') {
      return {};
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

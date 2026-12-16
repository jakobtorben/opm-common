/*
  Copyright 2026 SINTEF Digital, Mathematics and Cybernetics.

  This file is part of the Open Porous Media project (OPM).

  OPM is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  OPM is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with OPM.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef OPM_SUMMARY_EVAL_TIMINGS_HPP
#define OPM_SUMMARY_EVAL_TIMINGS_HPP

#include <array>
#include <chrono>
#include <cstdlib>
#include <string_view>

/// Wall-clock time of the evaluation of the summary vectors
/// (Summary::eval()), by vector category and by the parts of the
/// evaluation of one vector.  Diagnostics only, enabled with the
/// environment variable OPM_SUMMARY_TIMINGS=1; the simulator prints the
/// totals at the end of the run.
namespace Opm::SummaryEvalTimings {

enum Part : int {
    Total = 0,          //!< all evaluators of one evaluation
    WellVectors,        //!< function vectors of wells
    GroupVectors,       //!< function vectors of groups and network nodes
    FieldVectors,       //!< function vectors of the field
    RegionVectors,      //!< function vectors of regions
    ConnectionVectors,  //!< function vectors of connections and completions
    SegmentVectors,     //!< function vectors of segments
    OtherVectors,       //!< other function vectors (block, aquifer, misc)
    WellLists,          //!< wells of a vector (find_wells())
    EfficiencyFactors,  //!< efficiency factors of these wells
    Functions,          //!< the vector's function, incl. its arguments
    StateUpdates,       //!< storing the value in the summary state
    NumParts
};

struct Accumulator
{
    std::array<double, NumParts> seconds {};
    std::array<long long, NumParts> calls {};
};

inline Accumulator& accumulator()
{
    static Accumulator acc;
    return acc;
}

inline bool enabled()
{
    static const bool on = [] {
        const char* v = std::getenv("OPM_SUMMARY_TIMINGS");
        return (v != nullptr) && (std::string_view{v} == "1");
    }();
    return on;
}

/// Splits the time from construction into consecutive parts (lap()), and
/// adds the time from construction to the last lap to a category.
class Laps
{
public:
    explicit Laps(bool on)
        : on_(on)
    {
        if (on_) {
            start_ = last_ = std::chrono::steady_clock::now();
        }
    }

    void lap(Part part)
    {
        if (on_) {
            const auto now = std::chrono::steady_clock::now();
            add(part, now - last_);
            last_ = now;
        }
    }

    void finish(Part category)
    {
        if (on_) {
            add(category, last_ - start_);
            on_ = false;
        }
    }

private:
    bool on_{false};
    std::chrono::steady_clock::time_point start_{};
    std::chrono::steady_clock::time_point last_{};

    static void add(Part part, std::chrono::steady_clock::duration d)
    {
        auto& acc = accumulator();
        acc.seconds[part] += std::chrono::duration<double>(d).count();
        ++acc.calls[part];
    }
};

} // namespace Opm::SummaryEvalTimings

#endif // OPM_SUMMARY_EVAL_TIMINGS_HPP

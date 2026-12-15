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

#ifndef OPM_SCHEDULE_RERUN_TIMINGS_HPP
#define OPM_SCHEDULE_RERUN_TIMINGS_HPP

#include <array>
#include <chrono>

/// Wall-clock time of the parts of the schedule iteration that is rerun
/// after an action has been applied (Schedule::iterateScheduleSection with
/// log_to_debug, as called from applyAction, modifyCompletions and
/// runPyAction).  The initial schedule load is not counted.  Diagnostics
/// only; the simulator prints the totals at the end of the run.
namespace Opm::ScheduleRerunTimings {

enum Part : int {
    Total = 0,       //!< whole rerun
    StateCopies,     //!< new report step states (copies of the previous one)
    Keywords,        //!< keyword handlers, incl. re-parsing ACTIONX blocks
    IcdScaling,      //!< ICD flow scaling factors of the multisegment wells
    SegmentChecks,   //!< WELSEGS/COMPSEGS/COMPTRAJ consistency checks
    NetworkChecks,   //!< network and GCONSUMP consistency checks
    ConnectionOrder, //!< connection ordering of changed wells
    EndOfStep,       //!< MSW consistency, WPIMULT, end of report step, restart output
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

/// Adds the time from construction to stop() (or destruction) to a part,
/// if enabled.
class Scoped
{
public:
    Scoped(Part part, bool enabled)
        : part_(part)
        , enabled_(enabled)
    {
        if (enabled_) {
            start_ = std::chrono::steady_clock::now();
        }
    }

    Scoped(const Scoped&) = delete;
    Scoped& operator=(const Scoped&) = delete;

    ~Scoped()
    {
        stop();
    }

    void stop()
    {
        if (!enabled_) {
            return;
        }
        enabled_ = false;
        const auto elapsed = std::chrono::steady_clock::now() - start_;
        accumulator().seconds[part_] += std::chrono::duration<double>(elapsed).count();
        ++accumulator().calls[part_];
    }

private:
    Part part_;
    bool enabled_;
    std::chrono::steady_clock::time_point start_ {};
};

} // namespace Opm::ScheduleRerunTimings

#endif // OPM_SCHEDULE_RERUN_TIMINGS_HPP

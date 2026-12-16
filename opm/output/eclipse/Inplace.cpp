/*
  Copyright 2020 Equinor ASA.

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

#include <opm/output/eclipse/Inplace.hpp>

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>

namespace {

static const std::string FIELD_NAME = std::string{"FIELD"};
static const std::size_t FIELD_ID   = 0;

template <typename PhaseMap>
std::size_t phase_region_max(const PhaseMap& phase_map)
{
    return std::accumulate(phase_map.begin(),
                           phase_map.end(),
                           std::size_t{0},
        [](const std::size_t max, const auto& region_values)
    {
        return std::max(max, region_values.second.maxId());
    });
}

template <typename Vector>
Vector append(Vector first, const Vector& second)
{
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

} // Anonymous namespace

namespace Opm {

Inplace Inplace::serializationTestObject()
{
    Inplace result;
    result.add("test1", Phase::WaterResVolume, 1, 2.0);

    return result;
}

std::string Inplace::EclString(const Phase phase)
{
    using namespace std::string_literals;
    static const auto phaseToEcl = std::unordered_map<Phase, std::string>{
        {Phase::WATER,                               "WIP"s},
        {Phase::OIL,                                 "OIP"s},
        {Phase::GAS,                                 "GIP"s},
        {Phase::OilInLiquidPhase,                    "OIPL"s},
        {Phase::OilInGasPhase,                       "OIPG"s},
        {Phase::GasInLiquidPhase,                    "GIPL"s},
        {Phase::GasInLiquidPhase,                    "GIPL"s},
        {Phase::GasInGasPhase,                       "GIPG"s},
        {Phase::PoreVolume,                          "PORV"s},
        {Phase::DynamicPoreVolume,                   "RPV"s},
        {Phase::WaterResVolume,                      "WIPR"s},
        {Phase::OilResVolume,                        "OIPR"s},
        {Phase::GasResVolume,                        "GIPR"s},
        {Phase::SALT,                                "SIP"s},
        {Phase::CO2InWaterPhase,                     "WCD"s},
        {Phase::CO2InGasPhaseInMob,                  "GCDI"s},
        {Phase::CO2InGasPhaseMob,                    "GCDM"s},
        {Phase::CO2InGasPhaseInMobKrg,               "GKDI"s},
        {Phase::CO2InGasPhaseMobKrg,                 "GKDM"s},
        {Phase::WaterInGasPhase,                     "WIPG"s},
        {Phase::WaterInWaterPhase,                   "WIPL"s},
        {Phase::CO2Mass,                             "GMIP"s},
        {Phase::CO2MassInWaterPhase,                 "GMDS"s},
        {Phase::CO2MassInGasPhase,                   "GMGP"s},
        {Phase::CO2MassInGasPhaseInMob,              "GCDI_KG"s}, // Not used
        {Phase::CO2MassInGasPhaseMob,                "GKDM_KG"s}, // Not used
        {Phase::CO2MassInGasPhaseInMobKrg,           "GKTR"s},
        {Phase::CO2MassInGasPhaseMobKrg,             "GKMO"s},
        {Phase::CO2MassInGasPhaseMaximumTrapped,     "GMTR"s},
        {Phase::CO2MassInGasPhaseMaximumUnTrapped,   "GMMO"s},
        {Phase::CO2MassInGasPhaseEffectiveTrapped,   "GMST"s},
        {Phase::CO2MassInGasPhaseEffectiveUnTrapped, "GMUS"s},
        {Phase::MicrobialMass,                       "MMIP"s},
        {Phase::OxygenMass,                          "MOIP"s},
        {Phase::UreaMass,                            "MUIP"s},
        {Phase::BiofilmMass,                         "MBIP"s},
        {Phase::CalciteMass,                         "MCIP"s},
        {Phase::WaterMass,                           "AMIP"s},
    };

    const auto it = phaseToEcl.find(phase);

    if (it == phaseToEcl.end()) {
        throw std::logic_error {
            fmt::format("Phase enum with integer value: "
                        "{} not recognized", static_cast<int>(phase))
        };
    }

    return it->second;
}

void Inplace::RegionValues::set(const std::size_t region_id, const double value)
{
    if (region_id >= this->values_.size()) {
        this->values_.resize(region_id + 1, 0.0);
        this->assigned_.resize(region_id + 1, 0);
    }

    if (! this->assigned_[region_id]) {
        this->assigned_[region_id] = 1;
        ++this->count_;
        this->max_id_ = std::max(this->max_id_, region_id);
    }

    this->values_[region_id] = value;
}

void Inplace::RegionValues::set(const std::vector<double>& values)
{
    const auto n = values.size();
    if (n + 1 > this->values_.size()) {
        this->values_.resize(n + 1, 0.0);
        this->assigned_.resize(n + 1, 0);
    }

    for (std::size_t i = 0; i < n; ++i) {
        const auto region_id = i + 1;
        if (! this->assigned_[region_id]) {
            this->assigned_[region_id] = 1;
            ++this->count_;
        }

        this->values_[region_id] = values[i];
    }

    if (n > 0) {
        this->max_id_ = std::max(this->max_id_, n);
    }
}

const double* Inplace::RegionValues::find(const std::size_t region_id) const
{
    return ((region_id < this->assigned_.size()) && this->assigned_[region_id])
        ? &this->values_[region_id]
        : nullptr;
}

bool Inplace::RegionValues::operator==(const RegionValues& rhs) const
{
    if ((this->count_ != rhs.count_) || (this->max_id_ != rhs.max_id_)) {
        return false;
    }

    // Both have assigned_ entries up to max_id_ if anything is assigned.
    const auto n = (this->count_ == 0) ? std::size_t{0} : this->max_id_ + 1;
    for (std::size_t id = 0; id < n; ++id) {
        if (this->assigned_[id] != rhs.assigned_[id]) {
            return false;
        }

        if (this->assigned_[id] && !(this->values_[id] == rhs.values_[id])) {
            return false;
        }
    }

    return true;
}

void Inplace::add(const std::string&   region,
                  const Inplace::Phase phase,
                  const std::size_t    region_id,
                  const double         value)
{
    this->phase_values[region][phase].set(region_id, value);
}

void Inplace::add(const std::string&         region,
                  const Inplace::Phase       phase,
                  const std::vector<double>& values)
{
    if (values.empty()) {
        return;
    }

    this->phase_values[region][phase].set(values);
}

void Inplace::add(Inplace::Phase phase, double value)
{
    this->add(FIELD_NAME, phase, FIELD_ID, value);
}

double Inplace::get(const std::string&   region,
                    const Inplace::Phase phase,
                    const std::size_t    region_id) const
{
    auto region_iter = this->phase_values.find(region);
    if (region_iter == this->phase_values.end()) {
        throw std::logic_error {
            fmt::format("No such region: {}", region)
        };
    }

    auto phase_iter = region_iter->second.find(phase);
    if (phase_iter == region_iter->second.end()) {
        throw std::logic_error {
            fmt::format("No such phase: {}:{}",
                        region, static_cast<int>(phase))
        };
    }

    const auto* value = phase_iter->second.find(region_id);
    if (value == nullptr) {
        throw std::logic_error {
            fmt::format("No such region id: {}:{}:{}",
                        region, static_cast<int>(phase), region_id)
        };
    }

    return *value;
}

double Inplace::get(Inplace::Phase phase) const
{
    return this->get(FIELD_NAME, phase, FIELD_ID);
}

bool Inplace::has(const std::string& region,
                  const Phase        phase,
                  const std::size_t  region_id) const
{
    auto region_iter = this->phase_values.find(region);
    if (region_iter == this->phase_values.end()) {
        return false;
    }

    auto phase_iter = region_iter->second.find(phase);
    if (phase_iter == region_iter->second.end()) {
        return false;
    }

    return phase_iter->second.find(region_id) != nullptr;
}

bool Inplace::has(Phase phase) const
{
    return this->has(FIELD_NAME, phase, FIELD_ID);
}

std::size_t Inplace::max_region() const
{
    return std::accumulate(this->phase_values.begin(),
                           this->phase_values.end(),
                           std::size_t{0},
        [](const std::size_t max, const auto& phase_map)
    {
        return std::max(max, phase_region_max(phase_map.second));
    });
}

std::size_t Inplace::max_region(const std::string& region_name) const
{
    auto region_iter = this->phase_values.find(region_name);
    if (region_iter == this->phase_values.end()) {
        throw std::logic_error {
            fmt::format("No such region: {}", region_name)
        };
    }

    return phase_region_max(region_iter->second);
}

std::vector<double>
Inplace::get_vector(const std::string& region,
                    const Phase        phase) const
{
    std::vector<double> v(this->max_region(region), 0.0);

    auto region_iter = this->phase_values.find(region);
    if (region_iter == this->phase_values.end()) {
        throw std::logic_error {
            fmt::format("No such region: {}", region)
        };
    }

    auto phase_iter = region_iter->second.find(phase);
    if (phase_iter == region_iter->second.end()) {
        throw std::logic_error {
            fmt::format("Phase {} does not exist in region {}",
                        static_cast<int>(phase), region)
        };
    }

    phase_iter->second.forEach([&v](const std::size_t region_id, const double value)
    {
        if (region_id > 0) {
            v[region_id - 1] = value;
        }
    });

    return v;
}

const std::vector<Inplace::Phase>& Inplace::phases()
{
    static const auto phases_ = append(std::vector {
        Inplace::Phase::WATER,
        Inplace::Phase::OIL,
        Inplace::Phase::GAS,
        }, mixingPhases());

    return phases_;
}

const std::vector<Inplace::Phase>& Inplace::mixingPhases()
{
    static const auto mixingPhases_ = std::vector {
        Inplace::Phase::OilInLiquidPhase,
        Inplace::Phase::OilInGasPhase,
        Inplace::Phase::GasInLiquidPhase,
        Inplace::Phase::GasInGasPhase,
        Inplace::Phase::PoreVolume,
        Inplace::Phase::DynamicPoreVolume,
        Inplace::Phase::WaterResVolume,
        Inplace::Phase::OilResVolume,
        Inplace::Phase::GasResVolume,
        Inplace::Phase::SALT,
        Inplace::Phase::CO2InWaterPhase,
        Inplace::Phase::CO2InGasPhaseInMob,
        Inplace::Phase::CO2InGasPhaseMob,
        Inplace::Phase::CO2InGasPhaseInMobKrg,
        Inplace::Phase::CO2InGasPhaseMobKrg,
        Inplace::Phase::WaterInGasPhase,
        Inplace::Phase::WaterInWaterPhase,
        Inplace::Phase::CO2Mass,
        Inplace::Phase::CO2MassInWaterPhase,
        Inplace::Phase::CO2MassInGasPhase,
        Inplace::Phase::CO2MassInGasPhaseInMob,
        Inplace::Phase::CO2MassInGasPhaseMob,
        Inplace::Phase::CO2MassInGasPhaseInMobKrg,
        Inplace::Phase::CO2MassInGasPhaseMobKrg,
        Inplace::Phase::CO2MassInGasPhaseEffectiveTrapped,
        Inplace::Phase::CO2MassInGasPhaseEffectiveUnTrapped,
        Inplace::Phase::CO2MassInGasPhaseMaximumTrapped,
        Inplace::Phase::CO2MassInGasPhaseMaximumUnTrapped,
        Inplace::Phase::MicrobialMass,
        Inplace::Phase::OxygenMass,
        Inplace::Phase::UreaMass,
        Inplace::Phase::BiofilmMass,
        Inplace::Phase::CalciteMass,
        Inplace::Phase::WaterMass,
    };

    return mixingPhases_;
}

bool Inplace::operator==(const Inplace& rhs) const
{
    return this->phase_values == rhs.phase_values;
}

Inplace::ValueMaps Inplace::valueMaps() const
{
    auto values = ValueMaps{};
    for (const auto& [region, phase_map] : this->phase_values) {
        auto& phases = values[region];
        for (const auto& [phase, region_values] : phase_map) {
            auto& value_map = phases[phase];
            region_values.forEach([&value_map](const std::size_t region_id, const double value)
            {
                value_map.emplace(region_id, value);
            });
        }
    }

    return values;
}

void Inplace::assignValueMaps(const ValueMaps& values)
{
    this->phase_values.clear();
    for (const auto& [region, phases] : values) {
        auto& phase_map = this->phase_values[region];
        for (const auto& [phase, value_map] : phases) {
            auto& region_values = phase_map[phase];
            for (const auto& [region_id, value] : value_map) {
                region_values.set(region_id, value);
            }
        }
    }
}

} // namespace Opm

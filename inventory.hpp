#pragma once
#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include "errors.hpp"

namespace ReliefOps::Logistics { class IncidentCommander; }

namespace ReliefOps::Inventory {

enum class CargoKind { Ration = 0, Medicine, Water, Blanket };
enum class TriageTag { Red, Yellow, Green };

inline const char* kindName(CargoKind k) {
    switch (k) {
        case CargoKind::Ration:   return "ration-kit";
        case CargoKind::Medicine: return "trauma-med";
        case CargoKind::Water:    return "water-tank";
        default:                  return "thermal-blanket";
    }
}

inline bool kindFromName(const std::string& s, CargoKind& out) {
    for (int i = 0; i < 4; ++i) {
        if (s == kindName(static_cast<CargoKind>(i))) {
            out = static_cast<CargoKind>(i);
            return true;
        }
    }
    return false;
}

struct MissionParams {
    std::string destination;
    int ticket = 0;
    double allocatedKg = 0.0;
    int urgency = 1;
};

class ReliefCargo {
    std::string code_;
    CargoKind kind_;
    double kg_;
    int priority_;
    friend class Logistics::IncidentCommander;
public:
    ReliefCargo() : code_("RC-0"), kind_(CargoKind::Ration), kg_(0.0), priority_(1) {}
    ReliefCargo(std::string code, CargoKind kind, double kg, int priority = 1)
        : code_(std::move(code)), kind_(kind), kg_(kg), priority_(priority) {}

    const std::string& code() const { return code_; }
    CargoKind kind() const { return kind_; }
    double weight() const { return kg_; }
    int priority() const { return priority_; }

    bool operator==(const ReliefCargo& o) const { return code_ == o.code_ && kind_ == o.kind_; }
    bool operator!=(const ReliefCargo& o) const { return !(*this == o); }
};

inline std::ostream& operator<<(std::ostream& os, const ReliefCargo& c) {
    return os << c.code() << ' ' << kindName(c.kind()) << ' ' << std::to_string(c.weight()) << ' ' << c.priority();
}

inline std::istream& operator>>(std::istream& is, ReliefCargo& c) {
    std::string code, kname;
    double kg;
    int prio;
    if (!(is >> code >> kname >> kg >> prio)) return is;
    CargoKind k;
    if (!kindFromName(kname, k)) {
        is.setstate(std::ios::failbit);
        return is;
    }
    c = ReliefCargo(code, k, kg, prio);
    return is;
}

class DistributionDepot {
    std::string name_;
    std::array<double, 4> stock_{}, reserve_{}, committed_{};
    static std::size_t slot(CargoKind k) { return static_cast<std::size_t>(k); }
    friend class Logistics::IncidentCommander;
public:
    explicit DistributionDepot(std::string name) : name_(std::move(name)) {}

    const std::string& name() const { return name_; }
    double onHand(CargoKind k) const { return stock_[slot(k)]; }
    double uncommitted(CargoKind k) const { return stock_[slot(k)] - committed_[slot(k)]; }
    double openStock(CargoKind k) const { return std::max(0.0, uncommitted(k) - reserve_[slot(k)]); }
    void holdBack(CargoKind k, double kg) { reserve_[slot(k)] = kg; }

    DistributionDepot& operator+=(const ReliefCargo& c) {
        stock_[slot(c.kind())] += c.weight();
        return *this;
    }

    DistributionDepot& operator-=(const ReliefCargo& c) {
        std::size_t i = slot(c.kind());
        if (stock_[i] < c.weight())
            throw StockShortfallException(name_, kindName(c.kind()), c.weight(), stock_[i]);
        stock_[i] -= c.weight();
        committed_[i] = std::max(0.0, committed_[i] - c.weight());
        return *this;
    }

    void release(const ReliefCargo& c) {
        std::size_t i = slot(c.kind());
        committed_[i] = std::max(0.0, committed_[i] - c.weight());
    }

    ReliefCargo allocate(CargoKind k, double kg, MissionParams& mp) {
        if (openStock(k) < kg)
            throw StockShortfallException(name_, kindName(k), kg, openStock(k));
        committed_[slot(k)] += kg;
        mp.allocatedKg += kg;
        return ReliefCargo("RC-" + std::to_string(++mp.ticket), k, kg, mp.urgency);
    }

    ReliefCargo allocate(TriageTag tag, int patients, MissionParams& mp) {
        CargoKind k;
        double perHead;
        int prio;
        switch (tag) {
            case TriageTag::Red:    k = CargoKind::Medicine; perHead = 2.5; prio = 5; break;
            case TriageTag::Yellow: k = CargoKind::Water;    perHead = 4.0; prio = 3; break;
            default:                k = CargoKind::Ration;   perHead = 1.5; prio = 1; break;
        }
        double kg = perHead * patients;
        if (uncommitted(k) < kg)
            throw StockShortfallException(name_, kindName(k), kg, uncommitted(k));
        committed_[slot(k)] += kg;
        mp.allocatedKg += kg;
        mp.urgency = prio;
        return ReliefCargo("RC-" + std::to_string(++mp.ticket), k, kg, prio);
    }
};

inline std::ostream& operator<<(std::ostream& os, const DistributionDepot& d) {
    os << d.name() << " [";
    for (int i = 0; i < 4; ++i) {
        CargoKind k = static_cast<CargoKind>(i);
        os << (i ? ", " : "") << kindName(k) << ' ' << fixed1(d.onHand(k));
    }
    return os << "]";
}

}

#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "errors.hpp"
#include "inventory.hpp"

namespace ReliefOps::Logistics {

using Inventory::CargoKind;
using Inventory::DistributionDepot;
using Inventory::ReliefCargo;
using Inventory::TriageTag;

inline double approxKm(double lat1, double lon1, double lat2, double lon2) {
    return 111.0 * std::hypot(lat2 - lat1, (lon2 - lon1) * std::cos(lat1 * 0.0174533));
}
inline double loadFactor(double loadKg, double capKg) { return capKg > 0 ? loadKg / capKg : 0.0; }
inline double litresNeeded(double km, double burnPerKm) { return km * burnPerKm; }

struct Corridor {
    std::string name;
    double km = 0;
    double lat = 0, lon = 0;
    bool roadOpen = false, waterwayOpen = false, airOpen = false;
};

struct RouteVerdict {
    double hours;
    double fuelUsed;
};

// ---- manipulators for tabular output ----
struct cell { int w; };
inline std::ostream& operator<<(std::ostream& os, cell c) { return os << std::left << std::setw(c.w); }

struct dashes { int n; };
inline std::ostream& operator<<(std::ostream& os, dashes d) { return os << std::string(d.n, '-') << '\n'; }

struct kgval { double v; };
inline std::ostream& operator<<(std::ostream& os, kgval k) { return os << fixed1(k.v) + " kg"; }

inline std::ostream& manifestHead(std::ostream& os) {
    return os << std::left << std::setw(10) << "CODE" << std::setw(18) << "ITEM"
              << std::setw(12) << "WEIGHT" << "PRIO\n";
}

// ---- small parts that vehicles are made of ----
class GPSBeacon {
    double lat_, lon_;
public:
    GPSBeacon(double lat = 30.3165, double lon = 78.0322) : lat_(lat), lon_(lon) {}
    void ping(double lat, double lon) { lat_ = lat; lon_ = lon; }
    std::string fix() const {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(3) << lat_ << "N " << lon_ << "E";
        return ss.str();
    }
};

class EmergencyLifeSupportUnit {
    int oxygenMin_, kits_;
public:
    EmergencyLifeSupportUnit() : oxygenMin_(600), kits_(6) {}
    void consume(int minutes) { oxygenMin_ = std::max(0, oxygenMin_ - minutes); }
    void refill() { oxygenMin_ = 600; kits_ = 6; }
    int oxygen() const { return oxygenMin_; }
    int kits() const { return kits_; }
};

class IncidentCommander;

class TransportVehicle {
    std::string callsign_;
    double maxKg_;
    std::size_t slots_, used_;
    ReliefCargo* bay_;
    friend class IncidentCommander;

    void grow() {
        std::size_t ns = slots_ * 2;
        ReliefCargo* nb = new ReliefCargo[ns];
        for (std::size_t i = 0; i < used_; ++i) nb[i] = bay_[i];
        delete[] bay_;
        bay_ = nb;
        slots_ = ns;
    }
public:
    TransportVehicle(std::string callsign = "UNASSIGNED", double maxKg = 0, std::size_t slots = 4)
        : callsign_(std::move(callsign)), maxKg_(maxKg), slots_(slots ? slots : 1), used_(0),
          bay_(new ReliefCargo[slots_]) {}

    TransportVehicle(const TransportVehicle& o)
        : callsign_(o.callsign_), maxKg_(o.maxKg_), slots_(o.slots_), used_(o.used_),
          bay_(new ReliefCargo[o.slots_]) {
        for (std::size_t i = 0; i < used_; ++i) bay_[i] = o.bay_[i];
    }

    TransportVehicle& operator=(TransportVehicle o) {
        std::swap(callsign_, o.callsign_);
        std::swap(maxKg_, o.maxKg_);
        std::swap(slots_, o.slots_);
        std::swap(used_, o.used_);
        std::swap(bay_, o.bay_);
        return *this;
    }

    ~TransportVehicle() { delete[] bay_; }

    const std::string& callsign() const { return callsign_; }
    double capacity() const { return maxKg_; }
    std::size_t count() const { return used_; }
    void clear() { used_ = 0; }

    const ReliefCargo& at(std::size_t i) const {
        if (i >= used_) throw std::out_of_range("manifest index");
        return bay_[i];
    }

    double loadedKg() const {
        double sum = 0;
        for (std::size_t i = 0; i < used_; ++i) sum += bay_[i].weight();
        return sum;
    }

    bool hasEntry(const ReliefCargo& c) const { return std::find(bay_, bay_ + used_, c) != bay_ + used_; }

    void load(const ReliefCargo& c) {
        if (hasEntry(c)) throw DuplicateManifestException(c.code());
        double after = loadedKg() + c.weight();
        if (after > maxKg_) throw CargoOverweightException(callsign_, after - maxKg_);
        if (used_ == slots_) grow();
        bay_[used_++] = c;
    }

    bool operator==(const TransportVehicle& o) const {
        if (used_ != o.used_) return false;
        for (std::size_t i = 0; i < used_; ++i)
            if (!o.hasEntry(bay_[i])) return false;
        return true;
    }
};

inline std::ostream& operator<<(std::ostream& os, const TransportVehicle& v) {
    os << v.callsign() << ' ' << std::to_string(v.capacity()) << ' ' << v.count() << '\n';
    for (std::size_t i = 0; i < v.count(); ++i) os << v.at(i) << '\n';
    return os;
}

inline std::istream& operator>>(std::istream& is, TransportVehicle& v) {
    std::string cs;
    double cap;
    std::size_t n;
    if (!(is >> cs >> cap >> n)) return is;
    TransportVehicle tmp(cs, cap, n ? n : 1);
    for (std::size_t i = 0; i < n; ++i) {
        ReliefCargo c;
        if (!(is >> c)) return is;
        try {
            tmp.load(c);
        } catch (const ReliefException&) {
            is.setstate(std::ios::failbit);
            return is;
        }
    }
    v = tmp;
    return is;
}

inline void printManifest(std::ostream& os, const TransportVehicle& v) {
    os << manifestHead << dashes{44};
    for (std::size_t i = 0; i < v.count(); ++i) {
        const ReliefCargo& c = v.at(i);
        os << cell{10} << c.code() << cell{18} << Inventory::kindName(c.kind())
           << cell{12} << kgval{c.weight()} << c.priority() << '\n';
    }
    os << dashes{44} << "total " << kgval{v.loadedKg()} << " of " << kgval{v.capacity()} << '\n';
}

// ---- vehicle hierarchy ----
class ReliefVehicle {
    std::string callsign_;
    double fuel_, tank_;
    bool down_ = false;
    GPSBeacon beacon_;
    EmergencyLifeSupportUnit support_;
    TransportVehicle hold_;
    static inline int operational_ = 0;
    static inline double dispatchedKg_ = 0.0;
protected:
    RouteVerdict assess(const Corridor& c, bool passable, double kmh, double burn) const {
        if (!passable) throw DamagedCorridorException(c.name, kindLabel());
        double need = litresNeeded(c.km, burn * (1.0 + 0.35 * loadFactor(hold_.loadedKg(), hold_.capacity())));
        if (need > fuel_) throw FuelDepletionException(callsign_, need, fuel_);
        return {c.km / kmh, need};
    }
public:
    ReliefVehicle(const std::string& callsign, double tank, double payloadKg, std::size_t slots)
        : callsign_(callsign), fuel_(tank), tank_(tank), hold_(callsign, payloadKg, slots) {
        ++operational_;
    }
    ReliefVehicle(const ReliefVehicle&) = delete;
    ReliefVehicle& operator=(const ReliefVehicle&) = delete;
    virtual ~ReliefVehicle() { if (!down_) --operational_; }

    virtual std::string kindLabel() const = 0;
    virtual RouteVerdict evaluateRoute(const Corridor& c) const = 0;

    RouteVerdict dispatch(const Corridor& c) {
        RouteVerdict v = evaluateRoute(c);
        fuel_ -= v.fuelUsed;
        dispatchedKg_ += hold_.loadedKg();
        support_.consume(static_cast<int>(v.hours * 60));
        beacon_.ping(c.lat, c.lon);
        hold_.clear();
        if (fuelPct() < 0.2) setDown(true);
        return v;
    }

    void turnaround() {
        fuel_ = tank_;
        support_.refill();
        setDown(false);
    }

    void setDown(bool d) {
        if (d && !down_) --operational_;
        else if (!d && down_) ++operational_;
        down_ = d;
    }

    const std::string& callsign() const { return callsign_; }
    double fuel() const { return fuel_; }
    double fuelPct() const { return tank_ > 0 ? fuel_ / tank_ : 0.0; }
    bool isDown() const { return down_; }
    TransportVehicle& bay() { return hold_; }
    const TransportVehicle& bay() const { return hold_; }
    const GPSBeacon& beacon() const { return beacon_; }
    const EmergencyLifeSupportUnit& support() const { return support_; }

    static int operationalCount() { return operational_; }
    static double dispatchedTonnes() { return dispatchedKg_ / 1000.0; }
};

class AerialTransport : public virtual ReliefVehicle {
public:
    AerialTransport(const std::string& cs, double fuel = 1200)
        : ReliefVehicle(cs, fuel, 3500, 6) {}
    std::string kindLabel() const override { return "air-lifter"; }
    RouteVerdict evaluateRoute(const Corridor& c) const override { return assess(c, c.airOpen, 210.0, 2.9); }
};

class GroundConvoy : public virtual ReliefVehicle {
public:
    GroundConvoy(const std::string& cs, double fuel = 450)
        : ReliefVehicle(cs, fuel, 12000, 12) {}
    std::string kindLabel() const override { return "ground-convoy"; }
    RouteVerdict evaluateRoute(const Corridor& c) const override { return assess(c, c.roadOpen, 38.0, 0.8); }
};

class AmphibiousCraft : public virtual ReliefVehicle {
public:
    AmphibiousCraft(const std::string& cs, double fuel = 500)
        : ReliefVehicle(cs, fuel, 5000, 8) {}
    std::string kindLabel() const override { return "amphibious"; }
    RouteVerdict evaluateRoute(const Corridor& c) const override {
        return assess(c, c.waterwayOpen || c.roadOpen, c.waterwayOpen ? 22.0 : 15.0, 1.3);
    }
};

class AmphibiousMedicalUnit : public GroundConvoy, public AmphibiousCraft {
public:
    AmphibiousMedicalUnit(const std::string& cs, double fuel = 600)
        : ReliefVehicle(cs, fuel, 4200, 8), GroundConvoy(cs, fuel), AmphibiousCraft(cs, fuel) {}
    std::string kindLabel() const override { return "amphib-medical"; }
    RouteVerdict evaluateRoute(const Corridor& c) const override {
        double speed = (c.roadOpen && c.waterwayOpen) ? 34.0 : (c.roadOpen ? 30.0 : 20.0);
        return assess(c, c.roadOpen || c.waterwayOpen, speed, 1.5);
    }
};

// ---- scheduling ----
struct DispatchRequest {
    int seq = 0;
    std::string depot, destination;
    bool medical = false;
    CargoKind kind = CargoKind::Ration;
    double kg = 0;
    TriageTag tag = TriageTag::Red;
    int patients = 0;
    int score = 1;
};

struct UrgencyOrder {
    bool operator()(const DispatchRequest& a, const DispatchRequest& b) const {
        if (a.score != b.score) return a.score < b.score;
        return a.seq > b.seq;
    }
};

struct ByFuelDesc {
    bool operator()(const ReliefVehicle* a, const ReliefVehicle* b) const { return a->fuel() > b->fuel(); }
};

template <typename T, typename Order = std::less<T>>
class PriorityDispatchQueue {
    std::vector<T> heap_;
    Order order_;
public:
    explicit PriorityDispatchQueue(Order o = Order()) : order_(o) {}

    void push(const T& item) {
        heap_.push_back(item);
        std::push_heap(heap_.begin(), heap_.end(), order_);
    }

    T pop() {
        if (heap_.empty()) throw ReliefException("dispatch queue is empty");
        std::pop_heap(heap_.begin(), heap_.end(), order_);
        T top = std::move(heap_.back());
        heap_.pop_back();
        return top;
    }

    const T& peek() const { return heap_.front(); }
    bool empty() const { return heap_.empty(); }
    std::size_t size() const { return heap_.size(); }
};

// ---- the one person allowed to bend the rules ----
class IncidentCommander {
    std::string name_;
public:
    explicit IncidentCommander(std::string name) : name_(std::move(name)) {}
    const std::string& name() const { return name_; }

    double requisition(DistributionDepot& d, CargoKind k, double kg) const {
        double& stock = d.stock_[DistributionDepot::slot(k)];
        double taken = std::min(stock, kg);
        stock -= taken;
        return taken;
    }

    void liftReserve(DistributionDepot& d, CargoKind k) const { d.reserve_[DistributionDepot::slot(k)] = 0.0; }

    bool reprioritise(TransportVehicle& v, const std::string& code, int prio) const {
        for (std::size_t i = 0; i < v.used_; ++i) {
            if (v.bay_[i].code_ == code) {
                v.bay_[i].priority_ = prio;
                return true;
            }
        }
        return false;
    }

    std::string audit(const DistributionDepot& d) const {
        std::ostringstream ss;
        for (std::size_t i = 0; i < 4; ++i)
            ss << Inventory::kindName(static_cast<CargoKind>(i)) << ": stock " << fixed1(d.stock_[i])
               << ", reserve " << fixed1(d.reserve_[i]) << ", committed " << fixed1(d.committed_[i]) << '\n';
        return ss.str();
    }
};

}

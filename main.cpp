#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <unordered_map>
#include "archive.hpp"
#include "logistics.hpp"

using namespace ReliefOps;
using namespace ReliefOps::Logistics;
using Inventory::MissionParams;
using Inventory::kindName;

namespace {

Corridor makeCorridor(const std::string& name, double lat, double lon, bool road, bool water, bool air) {
    const double baseLat = 30.3165, baseLon = 78.0322;
    Corridor c;
    c.name = name;
    c.lat = lat;
    c.lon = lon;
    c.km = std::round(approxKm(baseLat, baseLon, lat, lon) * 1.3);
    c.roadOpen = road;
    c.waterwayOpen = water;
    c.airOpen = air;
    return c;
}

template <typename T>
T ask(const std::string& prompt) {
    T v;
    std::cout << prompt;
    while (!(std::cin >> v)) {
        if (std::cin.eof()) throw ReliefException("input closed");
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "  try again: ";
    }
    return v;
}

CargoKind askKind() {
    int n = ask<int>("  item (1 ration, 2 medicine, 3 water, 4 blanket): ");
    return static_cast<CargoKind>(std::clamp(n, 1, 4) - 1);
}

class FieldHub {
    std::unordered_map<std::string, DistributionDepot> depots_;
    std::unordered_map<std::string, Corridor> corridors_;
    std::vector<ReliefVehicle*> fleet_;
    PriorityDispatchQueue<DispatchRequest, UrgencyOrder> pending_;
    MissionParams mission_;
    BinaryArchive<TransitRecord> transit_{"transit_log.bin"};
    BinaryArchive<CargoRecord> audit_{"manifest_audit.bin"};
    IncidentCommander commander_{"Cdr. Bisht"};
    int seq_ = 0;

    std::vector<std::string> depotNames() const {
        std::vector<std::string> names;
        for (const auto& kv : depots_) names.push_back(kv.first);
        std::sort(names.begin(), names.end());
        return names;
    }

public:
    FieldHub() = default;
    FieldHub(const FieldHub&) = delete;
    FieldHub& operator=(const FieldHub&) = delete;
    ~FieldHub() {
        for (ReliefVehicle* v : fleet_) delete v;
    }

    MissionParams& mission() { return mission_; }

    void seed() {
        depots_.emplace("Dehradun-Base", DistributionDepot("Dehradun-Base"));
        depots_.emplace("Rishikesh-Fwd", DistributionDepot("Rishikesh-Fwd"));

        corridors_["Uttarkashi"] = makeCorridor("Uttarkashi", 30.7268, 78.4354, false, false, true);
        corridors_["Tehri"]      = makeCorridor("Tehri", 30.3780, 78.4800, true, true, true);
        corridors_["Pauri"]      = makeCorridor("Pauri", 30.1536, 78.7803, true, false, false);
        corridors_["Chamoli"]    = makeCorridor("Chamoli", 30.4000, 79.3200, false, false, true);

        fleet_.push_back(new AerialTransport("HELI-01", 1200));
        fleet_.push_back(new AerialTransport("HELI-02", 380));
        fleet_.push_back(new GroundConvoy("TRK-11", 450));
        fleet_.push_back(new GroundConvoy("TRK-12", 300));
        fleet_.push_back(new AmphibiousCraft("BOAT-03", 500));
        fleet_.push_back(new AmphibiousMedicalUnit("AMU-07", 600));

        restock("Dehradun-Base", CargoKind::Ration, 18000);
        restock("Dehradun-Base", CargoKind::Medicine, 900);
        restock("Dehradun-Base", CargoKind::Water, 9000);
        restock("Dehradun-Base", CargoKind::Blanket, 7000);
        restock("Rishikesh-Fwd", CargoKind::Ration, 4000);
        restock("Rishikesh-Fwd", CargoKind::Medicine, 250);
        depots_.at("Dehradun-Base").holdBack(CargoKind::Medicine, 200);
        depots_.at("Rishikesh-Fwd").holdBack(CargoKind::Medicine, 60);
    }

    void restock(const std::string& depot, CargoKind k, double kg) {
        ReliefCargo c("IN-" + std::to_string(++mission_.ticket), k, kg);
        depots_.at(depot) += c;
    }

    void submit(DispatchRequest r) {
        r.seq = ++seq_;
        pending_.push(r);
        std::cout << "  queued request #" << r.seq << " for " << r.destination
                  << " (score " << r.score << ")\n";
    }

    void queueSupply(const std::string& depot, const std::string& dest, CargoKind k, double kg, int bump = 0) {
        DispatchRequest r;
        r.depot = depot;
        r.destination = dest;
        r.kind = k;
        r.kg = kg;
        r.score = (k == CargoKind::Water ? 5 : k == CargoKind::Medicine ? 7 : 3) + bump;
        submit(r);
    }

    void queueTriage(const std::string& depot, const std::string& dest, TriageTag t, int patients) {
        DispatchRequest r;
        r.depot = depot;
        r.destination = dest;
        r.medical = true;
        r.tag = t;
        r.patients = patients;
        r.score = t == TriageTag::Red ? 10 : t == TriageTag::Yellow ? 7 : 4;
        submit(r);
    }

    bool serveNext() {
        if (pending_.empty()) {
            std::cout << "  nothing waiting in the queue\n";
            return false;
        }
        DispatchRequest req = pending_.pop();
        std::cout << "\n> serving request #" << req.seq << " -> " << req.destination << '\n';

        auto depotIt = depots_.find(req.depot);
        auto corrIt = corridors_.find(req.destination);
        if (depotIt == depots_.end() || corrIt == corridors_.end()) {
            std::cout << "  unknown depot or destination, request dropped\n";
            return false;
        }
        DistributionDepot& depot = depotIt->second;
        const Corridor& corridor = corrIt->second;

        ReliefCargo cargo;
        mission_.destination = req.destination;
        mission_.urgency = std::clamp(req.score / 2, 1, 5);
        try {
            cargo = req.medical ? depot.allocate(req.tag, req.patients, mission_)
                                : depot.allocate(req.kind, req.kg, mission_);
        } catch (const StockShortfallException& e) {
            std::cout << "  stalled: " << e.what() << '\n';
            return false;
        }

        std::vector<ReliefVehicle*> order(fleet_);
        std::sort(order.begin(), order.end(), ByFuelDesc());

        for (ReliefVehicle* v : order) {
            if (v->isDown()) continue;
            RouteVerdict rv{};
            try {
                v->bay().load(cargo);
                rv = v->dispatch(corridor);
            } catch (const ReliefException& e) {
                std::cout << "  " << v->callsign() << " passed: " << e.what() << '\n';
                v->bay().clear();
                continue;
            }

            depot -= cargo;
            std::cout << "  " << v->callsign() << " (" << v->kindLabel() << ") left with " << cargo.code() << " ("
                      << kindName(cargo.kind()) << ", " << kgval{cargo.weight()} << ", prio " << cargo.priority()
                      << ")\n  eta " << fixed1(rv.hours) << " h, burned " << fixed1(rv.fuelUsed) << " L\n";

            TransitRecord tr;
            std::memset(&tr, 0, sizeof tr);
            copyText(tr.callsign, v->callsign());
            copyText(tr.destination, req.destination);
            copyText(tr.cargoCode, cargo.code());
            tr.kg = cargo.weight();
            tr.km = corridor.km;
            tr.hours = rv.hours;
            tr.medical = req.medical ? 1 : 0;
            transit_.append(tr);

            CargoRecord cr;
            std::memset(&cr, 0, sizeof cr);
            copyText(cr.code, cargo.code());
            copyText(cr.vehicle, v->callsign());
            cr.kind = static_cast<int>(cargo.kind());
            cr.priority = cargo.priority();
            cr.kg = cargo.weight();
            audit_.append(cr);
            return true;
        }

        depot.release(cargo);
        std::cout << "  no vehicle could take " << cargo.code() << ", stock released back to " << depot.name() << '\n';
        return false;
    }

    void serveAll() {
        while (!pending_.empty()) serveNext();
    }

    void showDepots() const {
        for (const auto& n : depotNames()) std::cout << "  " << depots_.at(n) << '\n';
    }

    void showFleet() const {
        std::cout << cell{9} << "CALLSIGN" << cell{16} << "TYPE" << cell{7} << "FUEL" << cell{9} << "STATE"
                  << cell{9} << "O2(min)" << "LAST GPS FIX\n" << dashes{66};
        std::for_each(fleet_.begin(), fleet_.end(), [](const ReliefVehicle* v) {
            std::cout << cell{9} << v->callsign() << cell{16} << v->kindLabel()
                      << cell{7} << (std::to_string(static_cast<int>(v->fuelPct() * 100)) + "%")
                      << cell{9} << (v->isDown() ? "grounded" : "ready")
                      << cell{9} << v->support().oxygen() << v->beacon().fix() << '\n';
        });
        std::cout << dashes{66} << "operational: " << ReliefVehicle::operationalCount() << " of " << fleet_.size()
                  << "   dispatched so far: " << fixed1(ReliefVehicle::dispatchedTonnes()) << " t\n";
    }

    void showTransitLog() const {
        std::vector<TransitRecord> rows = transit_.restore();
        if (rows.empty()) {
            std::cout << "  transit log is empty\n";
            return;
        }
        std::cout << cell{10} << "VEHICLE" << cell{13} << "DEST" << cell{9} << "CARGO" << cell{12} << "WEIGHT"
                  << cell{8} << "KM" << "HOURS\n" << dashes{58};
        std::for_each(rows.begin(), rows.end(), [](const TransitRecord& r) {
            std::cout << cell{10} << r.callsign << cell{13} << r.destination << cell{9} << r.cargoCode
                      << cell{12} << kgval{r.kg} << cell{8} << fixed1(r.km) << fixed1(r.hours)
                      << (r.medical ? "  [med]" : "") << '\n';
        });
        double total = std::accumulate(rows.begin(), rows.end(), 0.0,
                                       [](double a, const TransitRecord& r) { return a + r.kg; });
        std::cout << dashes{58} << rows.size() << " trips, " << kgval{total} << " moved in total\n";
    }

    void showAudit() const {
        for (const CargoRecord& r : audit_.restore())
            std::cout << "  " << cell{8} << r.code << cell{9} << r.vehicle << cell{16}
                      << kindName(static_cast<CargoKind>(r.kind)) << kgval{r.kg} << '\n';
    }

    void commanderOverride() {
        std::string dep = ask<std::string>("  depot: ");
        DistributionDepot& d = depots_.at(dep);
        std::cout << commander_.audit(d);
        CargoKind k = askKind();
        double kg = ask<double>("  kg to requisition: ");
        commander_.liftReserve(d, k);
        double got = commander_.requisition(d, k, kg);
        std::cout << "  " << commander_.name() << " pulled " << kgval{got} << " of " << kindName(k)
                  << " past the reserve lock\n";
    }

    void refuelAll() {
        for (ReliefVehicle* v : fleet_) v->turnaround();
        std::cout << "  fleet refuelled, operational: " << ReliefVehicle::operationalCount() << '\n';
    }

    void chooseRestock() {
        showDepots();
        std::string dep = ask<std::string>("  depot: ");
        CargoKind k = askKind();
        double kg = ask<double>("  kg: ");
        restock(dep, k, kg);
        std::cout << "  " << depots_.at(dep) << '\n';
    }

    void chooseSupply() {
        showDepots();
        std::string dep = ask<std::string>("  from depot: ");
        std::string dest = ask<std::string>("  to (Uttarkashi/Tehri/Pauri/Chamoli): ");
        CargoKind k = askKind();
        double kg = ask<double>("  kg: ");
        queueSupply(dep, dest, k, kg);
    }

    void chooseTriage() {
        std::string dep = ask<std::string>("  from depot: ");
        std::string dest = ask<std::string>("  to (Uttarkashi/Tehri/Pauri/Chamoli): ");
        int t = ask<int>("  tag (1 red, 2 yellow, 3 green): ");
        int n = ask<int>("  patients: ");
        queueTriage(dep, dest, static_cast<TriageTag>(std::clamp(t, 1, 3) - 1), n);
    }

    void demo() {
        std::cout << "\nDay-1 scenario: four requests land at once\n";
        queueSupply("Dehradun-Base", "Pauri", CargoKind::Ration, 9000);
        queueSupply("Dehradun-Base", "Chamoli", CargoKind::Blanket, 6000);
        queueSupply("Dehradun-Base", "Tehri", CargoKind::Water, 3200);
        queueTriage("Dehradun-Base", "Uttarkashi", TriageTag::Red, 12);
        serveAll();
        std::cout << "\nState afterwards:\n";
        showDepots();
        std::cout << '\n';
        showFleet();
    }
};

void serializationCheck() {
    TransportVehicle a("CHK-1", 1000, 1);
    a.load(ReliefCargo("T-1", CargoKind::Water, 300, 2));
    a.load(ReliefCargo("T-2", CargoKind::Medicine, 150.5, 5));
    a.load(ReliefCargo("T-3", CargoKind::Ration, 90, 1));

    std::stringstream wire;
    wire << a;
    TransportVehicle b;
    wire >> b;

    TransportVehicle c = a;
    std::cout << "round trip through stream keeps manifest identity: " << (a == b ? "yes" : "NO") << '\n';
    printManifest(std::cout, b);

    try {
        c.load(ReliefCargo("T-2", CargoKind::Medicine, 10));
    } catch (const DuplicateManifestException& e) {
        std::cout << "duplicate caught: " << e.what() << '\n';
    }
    try {
        c.load(ReliefCargo("T-9", CargoKind::Blanket, 900));
    } catch (const CargoOverweightException& e) {
        std::cout << "overweight caught: " << e.what() << '\n';
    }
    c.clear();
    std::cout << "copy cleared, original still holds " << a.count() << " items, copy holds " << c.count() << '\n';
}

void menu() {
    std::cout << "\n 1 depot stock        2 restock depot       3 fleet status\n"
                 " 4 queue supply run   5 queue triage run    6 serve next request\n"
                 " 7 transit log        8 manifest audit      9 commander override\n"
                 "10 refuel fleet      11 run demo           12 stream/copy self-check\n"
                 " 0 exit\n";
}

}

int main() {
    FieldHub hub;
    hub.seed();
    std::cout << "ERL-HUB field console\n";

    for (;;) {
        menu();
        int pick;
        try {
            pick = ask<int>("> ");
        } catch (const ReliefException&) {
            break;
        }
        if (pick == 0) break;
        try {
            switch (pick) {
                case 1:  hub.showDepots(); break;
                case 2:  hub.chooseRestock(); break;
                case 3:  hub.showFleet(); break;
                case 4:  hub.chooseSupply(); break;
                case 5:  hub.chooseTriage(); break;
                case 6:  hub.serveNext(); break;
                case 7:  hub.showTransitLog(); break;
                case 8:  hub.showAudit(); break;
                case 9:  hub.commanderOverride(); break;
                case 10: hub.refuelAll(); break;
                case 11: hub.demo(); break;
                case 12: serializationCheck(); break;
                default: std::cout << "  not an option\n";
            }
        } catch (const std::out_of_range&) {
            std::cout << "  unknown depot name\n";
        } catch (const std::exception& e) {
            std::cout << "  error: " << e.what() << '\n';
        }
    }
    std::cout << "console closed\n";
    return 0;
}

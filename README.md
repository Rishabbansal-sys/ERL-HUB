# ERL-HUB: Post-Earthquake Relief Logistics Hub (CIC-211, Option 2)

Console application that manages depots, a mixed fleet and a prioritised dispatch queue.

Build and run (C++17):

    g++ -std=c++17 -Wall -Wextra -o erlhub main.cpp
    ./erlhub

Menu option 11 runs a full scenario; 12 runs a stream/copy self-check.

## Files
| File | Contents |
|---|---|
| errors.hpp | exception hierarchy |
| inventory.hpp | `ReliefOps::Inventory`: ReliefCargo, DistributionDepot, MissionParams |
| logistics.hpp | `ReliefOps::Logistics`: TransportVehicle, vehicle hierarchy, queue, IncidentCommander, manipulators |
| archive.hpp | binary persistence (`BinaryArchive<T>`) |
| main.cpp | FieldHub controller and menu |

## Syllabus mapping
**Unit I**: namespaces Inventory/Logistics; overloaded `DistributionDepot::allocate` (volume vs triage tag); call by reference (`MissionParams&`), return by reference (`ReliefVehicle::bay()`, `operator+=`); inline `approxKm`, `loadFactor`, `litresNeeded`; friend class `IncidentCommander` (reserve override, raw audit, re-prioritising cargo).

**Unit II**: ADTs ReliefCargo / DistributionDepot / TransportVehicle; static `operationalCount()` and `dispatchedTonnes()`; TransportVehicle has a dynamic constructor, deep copy constructor, copy-and-swap assignment and destructor (checked with AddressSanitizer); `+=` restock, `-=` deduct on departure, `==` manifest identity / duplicate check, `<<` and `>>` for serialization.

**Unit III**: ReliefVehicle -> AerialTransport, GroundConvoy, AmphibiousCraft via virtual inheritance; AmphibiousMedicalUnit resolves the diamond; GPSBeacon, EmergencyLifeSupportUnit and TransportVehicle are composed inside ReliefVehicle; `std::vector<ReliefVehicle*>` with virtual `evaluateRoute` and virtual destructor.

**Unit IV**: exceptions derived from `std::exception` (CargoOverweight, FuelDepletion, DamagedCorridor, StockShortfall, ...); `BinaryArchive<T>` writes to a temp file, uses `seekp` to patch the header, then renames over the original (a failed write leaves the old file intact); restore validates with `seekg`/size check; `PriorityDispatchQueue<T, Order>`, `std::unordered_map`, `std::sort`, `std::for_each`, `std::accumulate`, functors (`UrgencyOrder`, `ByFuelDesc`), manipulators (`manifestHead`, `cell`, `dashes`, `kgval`).

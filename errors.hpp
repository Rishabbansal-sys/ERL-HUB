#pragma once
#include <exception>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

namespace ReliefOps {

inline std::string fixed1(double v) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1) << v;
    return ss.str();
}

class ReliefException : public std::exception {
    std::string text_;
public:
    explicit ReliefException(std::string text) : text_(std::move(text)) {}
    const char* what() const noexcept override { return text_.c_str(); }
};

class CargoOverweightException : public ReliefException {
    double excessKg_;
public:
    CargoOverweightException(const std::string& vehicle, double excessKg)
        : ReliefException(vehicle + " is " + fixed1(excessKg) + " kg over its payload limit"),
          excessKg_(excessKg) {}
    double excess() const { return excessKg_; }
};

class FuelDepletionException : public ReliefException {
public:
    FuelDepletionException(const std::string& vehicle, double need, double have)
        : ReliefException(vehicle + " needs " + fixed1(need) + " L but only has " + fixed1(have) + " L") {}
};

class DamagedCorridorException : public ReliefException {
public:
    DamagedCorridorException(const std::string& corridor, const std::string& vehicleType)
        : ReliefException("route to " + corridor + " is impassable for a " + vehicleType) {}
};

class StockShortfallException : public ReliefException {
public:
    StockShortfallException(const std::string& depot, const std::string& item, double want, double have)
        : ReliefException(depot + " cannot release " + fixed1(want) + " kg of " + item +
                          " (only " + fixed1(have) + " kg free)") {}
};

class DuplicateManifestException : public ReliefException {
public:
    explicit DuplicateManifestException(const std::string& code)
        : ReliefException("cargo " + code + " is already on this manifest") {}
};

class ArchiveCorruptException : public ReliefException {
public:
    explicit ArchiveCorruptException(const std::string& path)
        : ReliefException("archive file " + path + " is damaged or has an unknown format") {}
};

}

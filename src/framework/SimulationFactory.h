// Makes the Simulation that a configuration asks for.
//
// The framework and the GUI only know the Simulation interface.  This is the
// one place where a method name ("MD", "MC") is tied to a class.  A new method
// is added with add(); nothing else in the framework has to change.
#ifndef SIMULATIONFACTORY_H
#define SIMULATIONFACTORY_H
#include "RunConfig.h"
#include "Simulation.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class System;

class SimulationFactory {
public:
    using Creator = std::function<std::unique_ptr<Simulation>(System&, const RunConfig&)>;

    // An empty factory
    SimulationFactory() = default;

    // A factory that knows molecular dynamics ("MD") and Monte Carlo ("MC")
    static SimulationFactory standard();

    void add(const std::string& method, Creator creator);
    bool knows(const std::string& method) const;
    std::vector<std::string> methods() const;

    // Throws std::invalid_argument if the method is not known
    std::unique_ptr<Simulation> create(System& system, const RunConfig& config) const;

private:
    std::map<std::string, Creator> _creators;
};

#endif

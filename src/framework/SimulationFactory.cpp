#include "SimulationFactory.h"
#include "MolecularDynamics.h"
#include "MonteCarlo.h"
#include <stdexcept>

SimulationFactory SimulationFactory::standard() {
    SimulationFactory factory;
    factory.add("MD", [](System& system, const RunConfig& c) {
        auto md = std::make_unique<MolecularDynamics>(system, c.timeStep, c.temperature, c.rescaleEvery);
        if (c.thermostat == "andersen") md->setBath(c.collisions, c.seed + 7919u);
        return md;
    });
    factory.add("MC", [](System& system, const RunConfig& c) {
        // not the seed that placed the atoms
        return std::make_unique<MonteCarlo>(system, c.temperature, c.displacement, c.seed + 104729u);
    });
    return factory;
}

void SimulationFactory::add(const std::string& method, Creator creator) {
    _creators[method] = std::move(creator);
}

bool SimulationFactory::knows(const std::string& method) const {
    return _creators.count(method) > 0;
}

std::vector<std::string> SimulationFactory::methods() const {
    std::vector<std::string> names;
    for (const auto& entry : _creators) names.push_back(entry.first);
    return names;
}

std::unique_ptr<Simulation> SimulationFactory::create(System& system, const RunConfig& config) const {
    auto found = _creators.find(config.method);
    if (found == _creators.end()) throw std::invalid_argument("run '" + config.name + "': unknown method '" + config.method + "'");
    return found->second(system, config);
}

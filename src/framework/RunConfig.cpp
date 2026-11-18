#include "RunConfig.h"
#include "Units.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

void RunConfig::validate() const {
    auto fail = [this](const std::string& what) { throw std::invalid_argument("run '" + name + "': " + what); };
    if (name.empty()) fail("the name is empty");
    if (method.empty()) fail("the method is empty");
    if (!(temperature > 0)) fail("temperature must be positive");
    if (!(density > 0)) fail("density must be positive");
    if (cells < 1 || cells > 12) fail("cells must be between 1 and 12");
    if (!(cutoff > 0)) fail("cutoff must be positive");
    if (start != "fcc" && start != "random") fail("start must be fcc or random");
    if (production == 0) fail("production must be at least 1");
    if (sampleEvery == 0) fail("sample must be at least 1");
    if (rdfEvery == 0) fail("rdf must be at least 1");
    if (!(rdfBin > 0) || !(rdfMax > rdfBin)) fail("rdfmax must be larger than rdfbin, and both positive");
    if (!(timeStep > 0)) fail("timestep must be positive");
    if (rescaleEvery == 0) fail("rescale must be at least 1");
    if (!(displacement > 0)) fail("displacement must be positive");
    if (endTemperature < 0) fail("endtemperature cannot be negative");
    if (endDensity < 0) fail("enddensity cannot be negative");
    if (frames > 100000) fail("frames must be at most 100000");
    if (pace < 0) fail("pace cannot be negative");
    if (thermostat != "rescale" && thermostat != "andersen") fail("thermostat must be rescale or andersen");
    if (!(collisions > 0)) fail("collisions must be positive");
    if (barostat && endDensity > 0) fail("a run at constant pressure cannot also be given a density to end at");
}

RunConfig preset(const std::string& state, const std::string& method) {
    const StatePoint* point = nullptr;
    for (const StatePoint& p : STATE_POINTS)
        if (state == p.name) point = &p;
    if (!point) throw std::invalid_argument("unknown state point '" + state + "' (gas, liquid or solid)");

    RunConfig c;
    c.method = method;
    c.name = state + (method == "MC" ? "-mc" : "-md");
    c.temperature = point->temperature;
    c.density = point->density;
    const bool gas = state == "gas";
    c.start = gas ? "random" : "fcc";
    if (method == "MC") {
        c.warmup = gas ? 2000 : 5000;
        c.production = 50000;
        c.sampleEvery = 1;
        c.rdfEvery = 10;
        c.displacement = gas ? 1.0 : 0.1;
    } else {
        // The gas needs many more steps: an atom flies about 50 t0 between
        // collisions, so everything in it happens slowly.  Its steps are cheap.
        c.timeStep = gas ? 0.005 : 0.004;
        c.warmup = gas ? 200000 : 20000;
        c.production = gas ? 1000000 : 200000;
        c.sampleEvery = gas ? 20 : 10;
        c.rdfEvery = gas ? 400 : 100;
    }
    return c;
}

RunConfig process(const std::string& name) {
    RunConfig c;
    c.name = name;
    c.method = "MD";
    c.cells = 4;
    c.timeStep = 0.004;
    c.sampleEvery = 20;
    c.rdfEvery = 200;
    c.frames = 300;
    c.warmup = 6000;
    c.production = 120000;
    if (name == "melt") {              // solid of the handout, heated
        c.temperature = 0.584;
        c.density = 0.98;
        c.endTemperature = 2.0;
    } else if (name == "freeze") {     // back down from the melt
        c.temperature = 2.0;
        c.density = 0.98;
        c.endTemperature = 0.584;
    } else if (name == "condense") {   // through the top of the liquid-gas region
        c.temperature = 1.6;
        c.density = 0.30;
        c.endTemperature = 0.70;
        c.cells = 5;
    } else if (name == "evaporate") {
        c.temperature = 0.70;
        c.density = 0.30;
        c.endTemperature = 1.6;
        c.cells = 5;
    } else if (name == "compress") {   // along an isotherm below the critical point
        c.temperature = 1.0;
        c.density = 0.02;
        c.endDensity = 0.80;
        c.start = "random";
        c.cells = 5;
    } else if (name == "isobar") {     // the solid heated at the 10 bar of the handout: the box is free to grow
        c.temperature = 0.45;
        c.density = 0.98;
        c.endTemperature = 1.05;
        c.barostat = true;
        c.pressure = 0.0239;
        c.thermostat = "andersen";
        c.production = 240000;
    } else {
        throw std::invalid_argument("unknown process '" + name + "' (melt, freeze, condense, evaporate, compress or isobar)");
    }
    return c;
}

std::vector<std::string> processNames() {
    return {"melt", "freeze", "condense", "evaporate", "compress", "isobar"};
}

std::vector<RunConfig> processSet() {
    std::vector<RunConfig> runs;
    for (const std::string& name : processNames()) runs.push_back(process(name));
    return runs;
}

std::vector<RunConfig> hackathonSet() {
    std::vector<RunConfig> runs;
    for (const StatePoint& p : STATE_POINTS)
        for (const char* method : {"MD", "MC"}) runs.push_back(preset(p.name, method));
    return runs;
}

namespace {

std::string trim(const std::string& s) {
    const char* blank = " \t\r\n";
    size_t first = s.find_first_not_of(blank);
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(blank) - first + 1);
}

double number(const std::string& text) {
    try {
        size_t used = 0;
        double v = std::stod(text, &used);
        if (used == text.size() && std::isfinite(v)) return v;
    } catch (const std::exception&) {
    }
    throw std::runtime_error("'" + text + "' is not a number");
}

// 20000, 2e4 and 20000.0 are all accepted
unsigned long whole(const std::string& text) {
    double v = number(text);
    if (v < 0 || v > 9e15 || v != std::floor(v)) throw std::runtime_error("'" + text + "' is not a whole number");
    return static_cast<unsigned long>(v);
}

void set(RunConfig& c, const std::string& key, const std::string& value) {
    if (key == "method") c.method = value;
    else if (key == "start") c.start = value;
    else if (key == "temperature") c.temperature = number(value);
    else if (key == "density") c.density = number(value);
    else if (key == "cells") c.cells = static_cast<unsigned int>(whole(value));
    else if (key == "cutoff") c.cutoff = number(value);
    else if (key == "seed") c.seed = static_cast<unsigned int>(whole(value));
    else if (key == "warmup") c.warmup = whole(value);
    else if (key == "production") c.production = whole(value);
    else if (key == "sample") c.sampleEvery = static_cast<unsigned int>(whole(value));
    else if (key == "rdf") c.rdfEvery = static_cast<unsigned int>(whole(value));
    else if (key == "rdfmax") c.rdfMax = number(value);
    else if (key == "rdfbin") c.rdfBin = number(value);
    else if (key == "timestep") c.timeStep = number(value);
    else if (key == "rescale") c.rescaleEvery = static_cast<unsigned int>(whole(value));
    else if (key == "displacement") c.displacement = number(value);
    else if (key == "endtemperature") c.endTemperature = number(value);
    else if (key == "enddensity") c.endDensity = number(value);
    else if (key == "frames") c.frames = static_cast<unsigned int>(whole(value));
    else if (key == "pace") c.pace = number(value);
    else if (key == "thermostat") c.thermostat = value;
    else if (key == "collisions") c.collisions = number(value);
    else if (key == "pressure") {
        c.pressure = number(value);
        c.barostat = true;
    } else if (key == "startfile") c.startFile = value;
    else throw std::runtime_error("unknown key '" + key + "'");
}

}   // namespace

std::vector<RunConfig> readConfig(std::istream& in) {
    std::vector<RunConfig> runs;
    std::string line;
    int lineNumber = 0;
    while (std::getline(in, line)) {
        ++lineNumber;
        auto fail = [lineNumber](const std::string& what) {
            throw std::runtime_error("line " + std::to_string(lineNumber) + ": " + what);
        };
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        line = trim(line);
        if (line.empty()) continue;

        if (line.front() == '[') {
            if (line.back() != ']') fail("missing ]");
            RunConfig c;
            c.name = trim(line.substr(1, line.size() - 2));
            if (c.name.empty()) fail("the run has no name");
            for (const RunConfig& other : runs)
                if (other.name == c.name) fail("there are two runs called '" + c.name + "'");
            runs.push_back(c);
            continue;
        }

        size_t equals = line.find('=');
        if (equals == std::string::npos) fail("expected  key = value");
        if (runs.empty()) fail("a value before the first [run name]");
        std::string key = trim(line.substr(0, equals)), value = trim(line.substr(equals + 1));
        if (value.empty()) fail("no value for '" + key + "'");
        try {
            set(runs.back(), key, value);
        } catch (const std::exception& e) {
            fail(e.what());
        }
    }
    for (const RunConfig& c : runs) c.validate();
    return runs;
}

std::vector<RunConfig> readConfigFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    try {
        return readConfig(in);
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ", " + e.what());
    }
}

void writeConfig(std::ostream& out, const std::vector<RunConfig>& runs) {
    out << "# Argon runs.  Lennard-Jones units: T* = T / 119.8 K, rho* = N sigma^3 / V.\n";
    out << std::setprecision(10);
    for (const RunConfig& c : runs) {
        out << "\n[" << c.name << "]\n";
        out << "method       = " << c.method << "\n";
        out << "temperature  = " << c.temperature << "\n";
        out << "density      = " << c.density << "\n";
        out << "cells        = " << c.cells << "        # N = " << c.particles() << "\n";
        out << "cutoff       = " << c.cutoff << "\n";
        out << "start        = " << c.start << "\n";
        out << "seed         = " << c.seed << "\n";
        out << "warmup       = " << c.warmup << "\n";
        out << "production   = " << c.production << "\n";
        out << "sample       = " << c.sampleEvery << "\n";
        out << "rdf          = " << c.rdfEvery << "\n";
        out << "rdfmax       = " << c.rdfMax << "\n";
        out << "rdfbin       = " << c.rdfBin << "\n";
        if (c.method != "MC") {
            out << "timestep     = " << c.timeStep << "\n";
            out << "rescale      = " << c.rescaleEvery << "\n";
        }
        if (c.method != "MD") out << "displacement = " << c.displacement << "\n";
        if (c.endTemperature > 0) out << "endtemperature = " << c.endTemperature << "\n";
        if (c.endDensity > 0) out << "enddensity   = " << c.endDensity << "\n";
        if (c.frames > 0) out << "frames       = " << c.frames << "\n";
        if (c.pace > 0) out << "pace         = " << c.pace << "\n";
        if (c.thermostat != "rescale") out << "thermostat   = " << c.thermostat << "\ncollisions   = " << c.collisions << "\n";
        if (c.barostat) out << "pressure     = " << c.pressure << "\n";
        if (!c.startFile.empty()) out << "startfile    = " << c.startFile << "\n";
    }
}

void writeConfigFile(const std::string& path, const std::vector<RunConfig>& runs) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot write " + path);
    writeConfig(out, runs);
}

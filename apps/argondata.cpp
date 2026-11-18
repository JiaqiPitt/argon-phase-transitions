// Looks into a folder of results and gets data out of it.
//
//   argondata results/production                         the runs of a set and their averages
//   argondata results/processes/melt                     what one run has left behind
//   argondata results/processes/melt --xyz melt.xyz      its frames as an XYZ film for OVITO or VMD
//   argondata results/processes/melt --frames melt.dat   one line of numbers per frame
//
// The files of a run are text, apart from frames.bin; this program is for
// finding one's way and for turning the frames into text.  For analysis in
// C++, src/framework/Data.h reads all of them; apps/analyse.cpp shows how.
#include "Data.h"
#include "Frame.h"
#include "Statistics.h"
#include "Units.h"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int usage() {
    std::printf("usage: argondata folder                      what is in a set of runs, or in one run\n"
                "       argondata run-folder --xyz film.xyz   the frames of a run as an XYZ film\n"
                "       argondata run-folder --frames table   the frames of a run as lines of numbers\n"
                "a file of frames can be given in place of the folder of a run\n");
    return 1;
}

static double mean(const std::vector<double>& values) {
    return values.empty() ? 0.0 : Statistics::mean(values);
}

// The file of frames in a folder, or the file itself
static std::string framesOf(const std::string& where) {
    return fs::is_directory(where) ? (fs::path(where) / "frames.bin").string() : where;
}

static void describeSet(const std::string& folder) {
    const std::vector<Record> runs = readSummaryTable((fs::path(folder) / "summary.csv").string());
    std::printf("%s: %zu runs\n\n", folder.c_str(), runs.size());
    std::printf("  %-18s %-6s %5s  %-8s %-20s %-22s %s\n", "run", "method", "atoms", "T*", "U/N", "P*", "C_V/Nk");
    for (const Record& r : runs) {
        std::printf("  %-18s %-6s %5.0f  %-8.4f %9.5f +- %-7.5f %10.6f +- %-8.6f %6.3f%s\n", r.name.c_str(), r.method.c_str(), r["atoms"],
                    r["T"], r["U"], r["U_err"], r["P"], r["P_err"], r["Cv"], r["process"] != 0 ? "   (a process: the state changes)" : "");
    }
    std::printf("\n  summary.csv has every number of this table and more; summary.txt is the same for reading;\n"
                "  runs.cfg is the configuration that makes these runs again.\n"
                "  Each run has a folder: argondata %s\n", (fs::path(folder) / (runs.empty() ? "run" : runs.front().name)).string().c_str());
}

static void describeRun(const std::string& folder) {
    std::printf("%s\n", folder.c_str());
    const fs::path here(folder);
    bool anything = false;

    if (fs::exists(here / "series.dat")) {
        const Table series = readTable((here / "series.dat").string());
        const std::vector<double> temperature = series.where("production", "T");
        std::string names;
        for (const std::string& name : series.names()) names += name + " ";
        std::printf("  series.dat           %zu samples, %zu of them in production\n", series.rows(), temperature.size());
        std::printf("                       columns: %s\n", names.c_str());
        if (!temperature.empty())
            std::printf("                       in production: T* = %.4f (%.1f K), U/N = %.4f, P* = %.5f, order = %.3f\n", mean(temperature),
                        Units::kelvin(mean(temperature)), mean(series.where("production", "U/N")), mean(series.where("production", "P")),
                        mean(series.where("production", "order")));
        anything = true;
    }
    if (fs::exists(here / "rdf.dat")) {
        const Table g = readTable((here / "rdf.dat").string());
        const std::vector<double>& values = g["g"];
        const size_t peak = values.empty() ? 0 : size_t(std::max_element(values.begin(), values.end()) - values.begin());
        if (!values.empty())
            std::printf("  rdf.dat              g(r) in %zu bins out to r = %.2f; highest peak %.2f at r = %.3f\n", g.rows(), g["r"].back(),
                        values[peak], g["r"][peak]);
        anything = true;
    }
    if (fs::exists(here / "autocorrelation.dat")) {
        const Table c = readTable((here / "autocorrelation.dat").string());
        std::printf("  autocorrelation.dat  of the potential energy, %zu lags\n", c.rows());
        anything = true;
    }
    if (fs::exists(here / "final.xyz")) {
        const Snapshot last = readConfiguration((here / "final.xyz").string());
        std::printf("  final.xyz            the last moment: %zu atoms in a box of %.4f sigma, positions and velocities\n",
                    last.positions.size(), last.boxLength);
        anything = true;
    }
    if (fs::exists(here / "frames.bin")) {
        const std::vector<Frame> frames = readFrames((here / "frames.bin").string());
        if (!frames.empty())
            std::printf("  frames.bin           %zu frames of %u atoms, steps %lu to %lu, T* from %.3f to %.3f, rho* from %.4f to %.4f\n",
                        frames.size(), frames.front().atoms(), frames.front().sample.step, frames.back().sample.step,
                        frames.front().sample.temperature, frames.back().sample.temperature, frames.front().sample.density,
                        frames.back().sample.density);
        std::printf("                       as text: argondata %s --xyz film.xyz, or --frames table.dat\n", folder.c_str());
        anything = true;
    }
    if (!anything) std::printf("  nothing of ours is in this folder\n");
}

// One line per frame: the numbers of the moment and what its atoms were doing
static void writeFrameTable(const std::string& path, const std::vector<Frame>& frames) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot write " + path);
    out << "# frame step time T density Phi/N P order neighbours travel moved\n";
    char line[300];
    for (size_t i = 0; i < frames.size(); ++i) {
        const Frame& f = frames[i];
        const double n = std::max(1u, f.atoms());
        double near = 0, travel = 0, moved = 0;
        for (unsigned char count : f.neighbours) near += count;
        for (float distance : f.travel) {
            travel += distance;
            if (distance > 0.5) moved += 1;   // further than a vibration in a crystal takes an atom
        }
        std::snprintf(line, sizeof line, "%zu %lu %.4f %.6f %.6f %.6f %.6f %.4f %.3f %.4f %.4f\n", i, f.sample.step, f.sample.time,
                      f.sample.temperature, f.sample.density, (f.sample.potential + f.sample.energyCorrection) / n,
                      f.sample.pressure + f.sample.pressureCorrection, f.sample.order, near / n, travel / n, moved / n);
        out << line;
    }
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 4) return usage();
    const std::string where = argv[1];
    if (where == "--help" || where == "-h") {
        usage();
        return 0;
    }
    try {
        if (argc == 4) {
            const std::string what = argv[2], target = argv[3];
            if (what != "--xyz" && what != "--frames") return usage();
            const std::vector<Frame> frames = readFrames(framesOf(where));
            if (what == "--xyz") writeFramesAsXYZ(target, frames);
            else writeFrameTable(target, frames);
            std::printf("%zu frames -> %s\n", frames.size(), target.c_str());
            return 0;
        }
        if (!fs::exists(where)) throw std::runtime_error("there is no " + where);
        if (!fs::is_directory(where)) {   // a file of frames
            const std::vector<Frame> frames = readFrames(where);
            std::printf("%s: %zu frames", where.c_str(), frames.size());
            if (!frames.empty())
                std::printf(" of %u atoms, steps %lu to %lu, T* from %.3f to %.3f", frames.front().atoms(), frames.front().sample.step,
                            frames.back().sample.step, frames.front().sample.temperature, frames.back().sample.temperature);
            std::printf("\n");
            return 0;
        }
        if (fs::exists(fs::path(where) / "summary.csv")) describeSet(where);
        else describeRun(where);
        return 0;
    } catch (const std::exception& e) {
        std::printf("argondata: %s\n", e.what());
        return 1;
    }
}

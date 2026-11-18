// Runs a set of simulations without any window: one thread per run, a line of
// progress every few seconds, and the results written to a folder.
//
//   argonbatch runs.cfg results          the runs of a configuration file
//   argonbatch --hackathon results       gas, liquid and solid, MD and MC
//   argonbatch --processes results       melting, freezing, condensing, evaporating, compressing
//   argonbatch --write runs.cfg          write that standard set to a file and stop
//   argonbatch ... --threads 4           at most four runs at once
#include "Results.h"
#include "RunConfig.h"
#include "RunManager.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

static int usage() {
    std::printf("usage: argonbatch runs.cfg [folder] [--threads n]\n"
                "       argonbatch --hackathon [folder] [--threads n]\n"
                "       argonbatch --processes [folder] [--threads n]\n"
                "       argonbatch --write runs.cfg            (with --processes: the processes)\n");
    return 1;
}

int main(int argc, char** argv) {
    std::vector<std::string> words;
    unsigned int threads = 0;
    bool standard = false, processes = false, writeOnly = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--hackathon") standard = true;
        else if (a == "--processes") processes = true;
        else if (a == "--write") writeOnly = true;
        else if (a == "--threads" && i + 1 < argc) threads = static_cast<unsigned int>(std::atoi(argv[++i]));
        else if (a == "--help" || a == "-h") {
            usage();
            return 0;
        } else if (a.rfind("--", 0) == 0) return usage();
        else words.push_back(a);
    }

    try {
        if (writeOnly) {
            if (words.size() != 1) return usage();
            writeConfigFile(words[0], processes ? processSet() : hackathonSet());
            std::printf("wrote %s\n", words[0].c_str());
            return 0;
        }

        std::vector<RunConfig> configs;
        std::string folder = "results";
        if (standard || processes) {
            configs = processes ? processSet() : hackathonSet();
            if (!words.empty()) folder = words[0];
        } else {
            if (words.empty()) return usage();
            configs = readConfigFile(words[0]);
            if (words.size() > 1) folder = words[1];
        }
        if (configs.empty()) {
            std::printf("no runs to do\n");
            return 1;
        }

        RunManager manager(SimulationFactory::standard(), threads);
        for (const RunConfig& c : configs) manager.add(c);
        std::printf("%zu runs, at most %u at once\n", manager.size(), manager.maxThreads());
        for (size_t i = 0; i < manager.size(); ++i) {
            const Run& run = manager.run(i);
            const RunConfig& c = run.config();
            std::printf("  %-12s %s  N = %u  T* = %.4f  rho* = %.4f  L = %.3f  cutoff = %.3f  %lu + %lu steps\n", c.name.c_str(),
                        c.method.c_str(), run.particles(), c.temperature, c.density, run.boxLength(), run.cutoff(), c.warmup,
                        c.production);
        }

        using Clock = std::chrono::steady_clock;
        const Clock::time_point begin = Clock::now();
        Clock::time_point lastPrint = begin;
        manager.startAll();
        manager.waitAll([&] {
            Clock::time_point now = Clock::now();
            if (manager.busy() && now - lastPrint < std::chrono::seconds(5)) return;
            lastPrint = now;
            std::printf("[%4.0f s]", std::chrono::duration<double>(now - begin).count());
            for (size_t i = 0; i < manager.size(); ++i) {
                const Run& run = manager.run(i);
                if (run.state() == Run::State::FAILED) std::printf("  %s FAILED", run.config().name.c_str());
                else std::printf("  %s %3.0f%%", run.config().name.c_str(), 100 * run.progress());
            }
            std::printf("\n");
            std::fflush(stdout);
        });

        std::vector<const Run*> runs;
        int failed = 0;
        for (size_t i = 0; i < manager.size(); ++i) {
            const Run& run = manager.run(i);
            runs.push_back(&run);
            if (run.state() == Run::State::FAILED) {
                std::printf("%s failed: %s\n", run.config().name.c_str(), run.error().c_str());
                ++failed;
            }
        }
        std::vector<Summary> summaries = writeResults(folder, runs);

        std::printf("\n");
        printSummaries(std::cout, summaries);
        std::printf("\nresults are in %s/\n", folder.c_str());
        return failed == 0 ? 0 : 2;
    } catch (const std::exception& e) {
        std::printf("argonbatch: %s\n", e.what());
        return 1;
    }
}

#include "Recorder.h"
#include "Structure.h"
#include <algorithm>
#include <cmath>

Recorder::Recorder(const System& system, bool smooth) : _smooth(smooth) {
    const unsigned int n = system.size();
    _before.resize(n);
    for (unsigned int i = 0; i < n; ++i) _before[i] = system.position(i) / system.boxLength();
    _travelled.assign(n, System::Vector::Zero());
    _marks.push_back({0, _travelled});
}

void Recorder::track(const System& system, unsigned long step) {
    const double L = system.boxLength();
    for (unsigned int i = 0; i < system.size(); ++i) {
        System::Vector now = system.position(i) / L, moved = now - _before[i];
        for (int k = 0; k < 3; ++k) moved[k] -= std::rint(moved[k]);   // the short way round the box
        _travelled[i] += L * moved;
        _before[i] = now;
    }
    if (step >= _marks.back().step + MARK_EVERY) {
        _marks.push_back({step, _travelled});
        while (_marks.size() > 1 && _marks[1].step + WINDOW <= step) _marks.pop_front();
    }
}

void Recorder::addStructure(const System& system) {
    std::vector<double> g = Structure::pairCorrelation(system.positions(), system.boxLength(), G_MAX, G_BIN);
    if (_gSum.size() != g.size()) {
        _gSum.assign(g.size(), 0.0);
        _gCount = 0;
    }
    for (size_t bin = 0; bin < g.size(); ++bin) _gSum[bin] += g[bin];
    ++_gCount;
}

Frame Recorder::capture(const System& system, const Sample& sample) {
    Frame frame;
    frame.sample = sample;
    frame.boxLength = system.boxLength();
    frame.positions = system.positions();
    const unsigned int n = system.size();

    frame.speed2.resize(n);
    frame.travel.resize(n);
    const std::vector<System::Vector>& then = _marks.front().travelled;
    for (unsigned int i = 0; i < n; ++i) {
        frame.speed2[i] = static_cast<float>(system.velocity(i).squaredNorm());
        frame.travel[i] = static_cast<float>((_travelled[i] - then[i]).norm());
    }
    std::vector<int> near = Structure::coordination(frame.positions, frame.boxLength, NEAR);
    frame.neighbours.resize(n);
    for (unsigned int i = 0; i < n; ++i) frame.neighbours[i] = static_cast<unsigned char>(std::min(near[i], 255));

    // g(r): the mean over the configurations added since the last frame
    if (_gCount == 0) addStructure(system);
    std::vector<float> g(_gSum.size());
    for (size_t bin = 0; bin < g.size(); ++bin) g[bin] = static_cast<float>(_gSum[bin] / _gCount);
    if (_smooth && _gShown.size() == g.size()) {
        for (size_t bin = 0; bin < g.size(); ++bin) _gShown[bin] += 0.15f * (g[bin] - _gShown[bin]);
    } else {
        _gShown = g;
    }
    frame.g = _gShown;
    frame.gBin = G_BIN;
    _gSum.assign(_gSum.size(), 0.0);
    _gCount = 0;
    return frame;
}

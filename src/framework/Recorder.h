// Makes the frames of a run.  It is used by the thread of the run only.
//
// Besides copying positions it keeps two things that need a memory of the
// past: how far each atom has travelled lately (an atom in a crystal rattles
// in its cage, an atom in a liquid wanders off), and g(r) gathered over the
// configurations since the last frame.
#ifndef RECORDER_H
#define RECORDER_H
#include "Frame.h"
#include <deque>
#include <vector>

class Recorder {
public:
    // smooth: blend g(r) with that of the frames before, for a live view
    Recorder(const System& system, bool smooth);

    // Call every few steps: follows the atoms across the periodic box
    void track(const System& system, unsigned long step);

    // Call a few times between frames: adds this configuration to g(r)
    void addStructure(const System& system);

    // The frame of this moment
    Frame capture(const System& system, const Sample& sample);

    static constexpr double G_MAX = 4.0;        // g(r) out to here
    static constexpr double G_BIN = 0.025;
    static constexpr double NEAR = 1.35;        // neighbours are counted inside this distance: past the first shell of the crystal (1.13), short of the second (1.6)
    static constexpr unsigned long MARK_EVERY = 150;   // steps between remembered positions
    static constexpr unsigned long WINDOW = 750;       // "lately" is this many steps

private:
    struct Mark {
        unsigned long step;
        std::vector<System::Vector> travelled;
    };

    bool _smooth;
    std::vector<System::Vector> _before;      // positions at the last look, in box lengths
    std::vector<System::Vector> _travelled;   // path of every atom since the start, in sigma
    std::deque<Mark> _marks;
    std::vector<double> _gSum;
    unsigned int _gCount = 0;
    std::vector<float> _gShown;
};

#endif

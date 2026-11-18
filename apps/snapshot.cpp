// Renders the atoms of a run to a PNG file without opening a window.
//
//   snapshot liquid picture.png                 the liquid state point, warmed up
//   snapshot solid picture.png 0                the starting lattice (no steps)
//   snapshot gas picture.png 20000 6            20000 steps, 6 cells along each side
//   snapshot liquid picture.png 20000 4 speed   atoms coloured by speed, dark background
//
// The last word is the colouring: plain (the default, on white), or speed,
// neighbours, motion (on the dark background of the viewer).
#include "AtomColours.h"
#include "MoleculeScene.h"
#include "MoleculeViewer.h"
#include "OffscreenRenderer.h"
#include "Run.h"
#include "RunConfig.h"
#include <Inventor/nodes/SoSeparator.h>
#ifdef ARGON_OFFSCREEN_QT
#include <QGuiApplication>
#endif
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: snapshot gas|liquid|solid picture.png [steps] [cells] [plain|speed|neighbours|motion]\n");
        return 1;
    }
#ifdef ARGON_OFFSCREEN_QT
    QGuiApplication app(argc, argv);   // Qt's OpenGL context needs one; no window is made
#endif
    try {
        RunConfig config = preset(argv[1], "MD");
        long steps = argc > 3 ? std::atol(argv[3]) : 20000;
        if (argc > 4) config.cells = static_cast<unsigned int>(std::atoi(argv[4]));
        std::string look = argc > 5 ? argv[5] : "plain";
        Colouring colouring = look == "speed" ? Colouring::SPEED : look == "neighbours" ? Colouring::DENSITY
                              : look == "motion" ? Colouring::MOTION : Colouring::PLAIN;
        config.warmup = steps > 0 ? steps : 0;
        config.production = 2000;
        config.frames = 1;          // so that the last frame knows how far the atoms have travelled
        config.sampleEvery = 1000;
        Run run(config, SimulationFactory::standard());
        if (steps > 0) {
            run.start();
            run.wait();
            if (run.state() != Run::State::FINISHED) throw std::runtime_error(run.error());
        }
        Frame frame = run.lastFrame();

        const int size = 900;
        OffscreenRenderer renderer(size, size);
        MoleculeScene molecules;
        molecules.setAtomRadius(MoleculeViewer::radiusFor(frame.boxLength));
        molecules.showAtoms(frame.positions, frame.boxLength);
        molecules.colourAtoms(AtomColours::of(frame, colouring));
        const bool dark = colouring != Colouring::PLAIN;
        if (dark) molecules.setBoxColour({0.55f, 0.62f, 0.78f});
        SoSeparator* stage = molecules.withCamera();
        QImage picture = renderer.render(stage, dark ? QColor(16, 20, 28) : QColor(Qt::white));
        stage->unref();
        if (!picture.save(argv[2])) throw std::runtime_error(std::string("cannot write ") + argv[2]);
        std::printf("%s: %u atoms, box %.2f sigma, step %lu -> %s\n", argv[1], run.particles(), frame.boxLength,
                    frame.sample.step, argv[2]);
        return 0;
    } catch (const std::exception& e) {
        std::printf("snapshot: %s\n", e.what());
        return 1;
    }
}

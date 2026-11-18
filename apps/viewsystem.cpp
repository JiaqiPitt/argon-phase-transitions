// The test program of the visualization: the atoms of one run in an Open
// Inventor viewer.
//
//   viewsystem solid          the starting lattice of the solid; nothing moves
//   viewsystem liquid MD      a molecular dynamics run, shown while it goes
//   viewsystem gas MC 6       Monte Carlo, 6 cells along each side (864 atoms)
//
// The first form is the check of the starting positions.  With a method the
// run goes in its own thread, and a timer takes a copy of its newest frame
// thirty times a second (Run::lastFrame()), which is all the viewer ever sees
// of it.  The atoms are coloured by their speed.
#include "MoleculeViewer.h"
#include "Run.h"
#include "RunConfig.h"
#include <Inventor/Qt/SoQt.h>
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>

int main(int argc, char** argv) {
    if (argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {   // before a window is made
        std::printf("usage: viewsystem gas|liquid|solid          the starting positions of a state\n"
                    "       viewsystem gas|liquid|solid MD|MC [cells]   a run, shown while it goes\n");
        return 0;
    }
    QApplication app(argc, argv);
    std::string state = argc > 1 ? argv[1] : "liquid";
    std::string method = argc > 2 ? argv[2] : "";

    std::unique_ptr<Run> run;
    try {
        RunConfig config = preset(state, method.empty() ? "MD" : method);
        if (argc > 3) config.cells = static_cast<unsigned int>(std::atoi(argv[3]));
        config.production = 100000000;   // until the window is closed
        run = std::make_unique<Run>(config, SimulationFactory::standard());
    } catch (const std::exception& e) {
        std::printf("viewsystem: %s\nusage: viewsystem gas|liquid|solid [MD|MC] [cells]\n", e.what());
        return 1;
    }

    QWidget window;
    window.setWindowTitle(QString::fromStdString("Argon: " + state + (method.empty() ? ", starting positions" : ", " + method)));
    window.resize(900, 900);
    SoQt::init(&window);

    QVBoxLayout* layout = new QVBoxLayout(&window);
    MoleculeViewer* viewer = new MoleculeViewer(&window);
    layout->addWidget(viewer, 1);
    QHBoxLayout* bottom = new QHBoxLayout;
    QLabel* label = new QLabel;
    bottom->addWidget(label, 1);
    QPushButton* pause = new QPushButton("Pause");
    pause->setVisible(!method.empty());
    bottom->addWidget(pause);
    layout->addLayout(bottom);

    bool paused = false;
    QObject::connect(pause, &QPushButton::clicked, [&] {
        paused = !paused;
        if (paused) run->pause();
        else run->resume();
        pause->setText(paused ? "Resume" : "Pause");
    });

    auto show = [&] {
        Frame frame = run->lastFrame();
        viewer->showFrame(frame, method.empty() ? Colouring::PLAIN : Colouring::SPEED);
        label->setText(QString("%1 atoms, box %2 sigma, T* = %3, rho* = %4, step %L5%6")
                           .arg(run->particles())
                           .arg(run->boxLength(), 0, 'f', 2)
                           .arg(run->config().temperature)
                           .arg(run->config().density)
                           .arg(qulonglong(frame.sample.step))
                           .arg(method.empty() ? "" : frame.sample.production ? "" : " (warm-up)"));
    };
    show();

    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, show);
    if (!method.empty()) {
        run->start();
        timer.start(33);
    }

    SoQt::show(&window);
    SoQt::mainLoop();
    run->stop();
    return 0;
}

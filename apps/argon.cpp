// The graphical program.  Its first page is the live view: atoms that move,
// steered on the phase diagram.  Its second page is the bench: configure runs,
// start them in threads, and watch the results come in.
//
//   argon                     the window, on the live view
//   argon runs.cfg            with the runs of a configuration file on the bench
//   argon --hackathon         with the six runs of the handout on the bench
//   argon --no-3d ...         the atoms as pictures instead of Open Inventor viewers
#include "MainWindow.h"
#include "Theme.h"
#include <Inventor/Qt/SoQt.h>
#include "PlotPane.h"
#include <QApplication>
#include <QFontInfo>
#include <QGuiApplication>
#include <QStyle>
#include <QStyleHints>
#include <QTabWidget>
#include <QTimer>
#include "Explorer.h"
#include "Intro.h"
#include <cstdio>
#include <string>

static void usage() {
    std::printf("usage: argon                 the window, on the live view\n"
                "       argon runs.cfg        with the runs of a configuration file on the bench\n"
                "       argon --hackathon     with the six runs of the handout on the bench\n"
                "       argon --no-3d ...     the atoms as pictures instead of Open Inventor viewers\n"
                "       argon --no-intro ...  without the introduction at the start (F1 shows it)\n"
                "the other programs: argonbatch (runs without a window), argondata (what is in a folder of results),\n"
                "analyse (an example of analysis), makeplots (the figures of the report), animate (a film of a process),\n"
                "viewsystem and snapshot (the atoms alone).  docs/GUIDE.md shows how they are used.\n");
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {   // before anything is put on the screen
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            usage();
            return 0;
        }
        if (a.rfind("--", 0) == 0 && a != "--no-3d" && a != "--hackathon" && a != "--no-intro") {
            std::printf("argon: there is no option %s\n", a.c_str());
            usage();
            return 1;
        }
    }
    QApplication app(argc, argv);
    Theme::apply(app);
    PlotPane::setFamily(QFontInfo(Theme::mono(10)).family().toStdString(), 0.88);   // the plots in the typeface of the window

    bool molecules = true, hackathon = false, introduce = true;
    QString file;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--no-3d") molecules = false;
        else if (a == "--no-intro") introduce = false;
        else if (a == "--hackathon") hackathon = true;
        else file = QString::fromLocal8Bit(argv[i]);
    }

    MainWindow window;
    if (molecules) {
        SoQt::init(&window);
        window.addMoleculeView();
    } else {
        window.drawOffScreen();
    }
    if (hackathon) window.addHackathonRuns();
    if (!file.isEmpty()) window.loadConfigFile(file);
    if (hackathon || !file.isEmpty()) window.pages()->setCurrentIndex(1);   // straight to the bench

    // the introduction, once the window has its size, on the live view only
    const bool tour = introduce && window.pages()->currentIndex() == 0;
    window.setIntroductions(introduce);   // the bench introduces itself when it is first opened
    window.introduceBenchOnce();          // which is now, if the window starts there
    if (molecules) {
        SoQt::show(&window);
        if (tour) QTimer::singleShot(600, &window, [&window] { window.explorer()->intro()->start(); });
        SoQt::mainLoop();
        return 0;
    }
    window.show();
    if (tour) QTimer::singleShot(600, &window, [&window] { window.explorer()->intro()->start(); });
    return app.exec();
}

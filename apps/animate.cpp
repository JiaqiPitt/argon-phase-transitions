// Makes a film of recorded frames: every frame drawn as the whole stage
// (atoms, phase diagram, g(r), energy, order, readouts).
//
//   animate results/processes/melt/frames.bin melt.gif --title "Melting the solid"
//   animate film.frames pictures/                       a folder of PNG pictures instead
//
//   --title "..."     the line above the atoms
//   --colour speed | neighbours | motion | plain        what the colours of the atoms show
//   --every n         only every n-th frame        (GIF: 2, pictures: 1)
//   --scale s         the size of the pictures     (GIF: 0.6, pictures: 1)
//   --rate r          pictures a second in the GIF (10)
//   --size WxH        the stage before scaling     (1280x760)
//   --images n        the periodic images of the box drawn round it: n boxes a side (3: 27 boxes, 5: 125)
//
// No window is opened and no screen is needed: the atoms are drawn by Open
// Inventor off screen, the charts by Qat, and the GIF is written by GifWriter.
#include "AtomColours.h"
#include "Frame.h"
#include "GifWriter.h"
#include "StagePanel.h"
#include "Theme.h"
#include "PlotPane.h"
#include <QFontInfo>
#include <QApplication>
#include <QDir>
#include <QPixmap>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

static int usage() {
    std::printf("usage: animate frames film.gif [options]      an animated GIF\n"
                "       animate frames folder [options]        PNG pictures in a folder\n"
                "options: --title \"...\"  --colour speed|neighbours|motion|plain  --every n  --scale s  --rate r  --size WxH  --images n\n");
    return 1;
}

int main(int argc, char** argv) {
#ifndef ARGON_OFFSCREEN_QT
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");   // never a window
#endif   // with Qt's OpenGL context the platform has to have OpenGL; the stage is then made but not put on the screen
    QApplication app(argc, argv);

    std::vector<std::string> words;
    std::string title, look = "speed";
    double scale = 0, rate = 10;
    int every = 0, width = 1280, height = 760;
    int images = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--title" && more) title = argv[++i];
        else if (a == "--colour" && more) look = argv[++i];
        else if (a == "--every" && more) every = std::atoi(argv[++i]);
        else if (a == "--scale" && more) scale = std::atof(argv[++i]);
        else if (a == "--rate" && more) rate = std::atof(argv[++i]);
        else if (a == "--images" && more) images = std::atoi(argv[++i]);
        else if (a == "--size" && more) {
            if (std::sscanf(argv[++i], "%dx%d", &width, &height) != 2) return usage();
        } else if (a.rfind("--", 0) == 0) return usage();
        else words.push_back(a);
    }
    if (words.size() != 2) return usage();
    if (look != "speed" && look != "neighbours" && look != "motion" && look != "plain") return usage();
    const QString target = QString::fromStdString(words[1]);
    const bool gif = target.endsWith(".gif", Qt::CaseInsensitive);
    if (every <= 0) every = gif ? 2 : 1;
    if (scale <= 0) scale = gif ? 0.6 : 1.0;
    if (rate <= 0 || width < 400 || height < 300 || scale > 4) return usage();

    try {
        const std::vector<Frame> frames = readFrames(words[0]);
        if (frames.empty()) throw std::runtime_error("there are no frames in " + words[0]);
        const Colouring colouring = look == "neighbours" ? Colouring::DENSITY : look == "motion" ? Colouring::MOTION
                                    : look == "plain" ? Colouring::PLAIN : Colouring::SPEED;

        Theme::loadFonts();
        PlotPane::setFamily(QFontInfo(Theme::mono(10)).family().toStdString(), 0.88);   // the plots in the typeface of the rest
        StagePanel panel;
        panel.setProbeOffered(false);   // a film is not clicked on
        panel.resize(width, height);
        panel.setColouring(colouring);
        panel.setCaption(QString::fromStdString(title));
        panel.setImages(images);
        panel.drawOffScreen();
        panel.setAttribute(Qt::WA_DontShowOnScreen);
        panel.show();
        app.processEvents();

        std::unique_ptr<GifWriter> film;
        if (gif) film = std::make_unique<GifWriter>(target, rate);
        else if (!QDir().mkpath(target)) throw std::runtime_error("cannot make the folder " + words[1]);

        const QSize size(int(width * scale + 0.5), int(height * scale + 0.5));
        int written = 0;
        for (size_t i = 0; i < frames.size(); i += size_t(every)) {
            panel.setCamera(32.0 + 0.2 * double(i), 22.0);   // the camera walks slowly round the box
            panel.setPath(frames, i);
            panel.showFrame(frames[i]);
            app.processEvents();
            QImage picture = panel.grab().toImage();
            if (picture.size() != size) picture = picture.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (film) {
                film->add(picture);
            } else {
                const QString name = QString("%1/frame_%2.png").arg(target).arg(written, 4, 10, QChar('0'));
                if (!picture.save(name)) throw std::runtime_error("cannot write " + name.toStdString());
            }
            ++written;
        }
        if (film) film->finish();
        std::printf("%d pictures of %d x %d in %s\n", written, size.width(), size.height(), words[1].c_str());
        return 0;
    } catch (const std::exception& e) {
        std::printf("animate: %s\n", e.what());
        return 1;
    }
}

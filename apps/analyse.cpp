// An example of analysis after the runs are over.  It reads the files of
// argonbatch with Data.h, works on them with Statistics.h and plots with Qat.
// Copy it and change it for a question of your own.
//
//   analyse results/production results/processes               shows a window
//   analyse results/production results/processes picture.png   writes the picture, no window
//
// Four questions are answered here:
//   1. How long must a block be before its mean is independent of the next?
//      (the pressure of the liquid, molecular dynamics)
//   2. At what temperature does the heated crystal give way?
//      (the recorded frames of the melting process)
//   3. What does g(r) look like before and after?
//   4. Do heating and cooling follow the same path?
#include "Data.h"
#include "Frame.h"
#include "SeriesPlot.h"
#include "PlotPane.h"
#include "Statistics.h"
#include "Units.h"
#include <QApplication>
#include <QGridLayout>
#include <QGuiApplication>
#include <QStyle>
#include <QStyleHints>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

// The means of consecutive blocks of a series
static std::vector<double> blockMeans(const std::vector<double>& x, size_t length) {
    std::vector<double> means;
    for (size_t from = 0; from + length <= x.size(); from += length) {
        double sum = 0;
        for (size_t i = from; i < from + length; ++i) sum += x[i];
        means.push_back(sum / double(length));
    }
    return means;
}

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::printf("usage: analyse results/production results/processes [picture.png]\n");
        return 1;
    }
    const std::string production = argv[1], processes = argv[2], picture = argc == 4 ? argv[3] : "";
    if (!picture.empty()) {   // only a picture is wanted: no screen is needed
        if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
        if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", "2");
    }
    QApplication app(argc, argv);
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    app.setStyle("Fusion");
    app.setPalette(app.style()->standardPalette());

    try {
        // --- 1. the error of a mean from blocks of growing length
        const Table liquid = readTable(production + "/liquid-md/series.dat");
        const std::vector<double> pressure = liquid.where("production", "P");
        const double stated = find(readSummaryTable(production + "/summary.csv"), "liquid-md")["P_err"];
        Curve fromBlocks{"error from blocks of this length", Qt::blue, {}};
        for (size_t length = 1; pressure.size() / length >= 16; length *= 2) {
            const std::vector<double> means = blockMeans(pressure, length);
            fromBlocks.points.push_back(QPointF(double(length), std::sqrt(Statistics::variance(means) / double(means.size() - 1))));
        }
        if (fromBlocks.points.empty()) throw std::runtime_error("the liquid run is too short for block averages");
        Curve fromTau{"error from the autocorrelation time", Qt::red, {}};
        for (const QPointF& p : fromBlocks.points) fromTau.points.push_back(QPointF(p.x(), stated));
        std::printf("1. pressure of the liquid, %zu samples: %.5f\n", pressure.size(), Statistics::mean(pressure));
        std::printf("   error if the samples were independent %.5f, from long blocks %.5f, from the autocorrelation time %.5f\n",
                    fromBlocks.points.front().y(), fromBlocks.points.back().y(), stated);
        SeriesPlot blocks("1. Error of the mean pressure of the liquid", "samples in a block", "");
        blocks.setLogX(true);
        blocks.setKeyPosition(0.06, 0.96);
        blocks.show({fromBlocks, fromTau});

        // --- 2. melting, seen in the frames: how many atoms have left their place
        const std::vector<Frame> melt = readFrames(processes + "/melt/frames.bin");
        if (melt.size() < 20) throw std::runtime_error("the melting process has too few frames");
        Curve left{"atoms that have left their place", Qt::darkYellow, {}, true}, order{"crystal order", Qt::blue, {}, true};
        size_t gone = melt.size() - 1;
        for (size_t i = 0; i < melt.size(); ++i) {
            const Frame& frame = melt[i];
            double moved = 0;
            for (float distance : frame.travel)
                if (distance > 0.5) moved += 1;   // half a diameter: more than a vibration
            moved /= std::max(1u, frame.atoms());
            if (moved > 0.5 && gone == melt.size() - 1) gone = i;
            left.points.push_back(QPointF(frame.sample.wanted, moved));
            order.points.push_back(QPointF(frame.sample.wanted, frame.sample.order));
        }
        std::printf("2. melting: half of the atoms have left their place at T* = %.2f (%.0f K)\n", melt[gone].sample.wanted,
                    Units::kelvin(melt[gone].sample.wanted));
        SeriesPlot melting("2. The crystal gives way", "temperature T*", "");
        melting.setKeyPosition(0.06, 0.62);
        melting.show({left, order});

        // --- 3. g(r) of three moments of the same process
        SeriesPlot structure("3. g(r) before and after", "r (sigma)", "");
        std::vector<Curve> moments;
        const size_t before = gone > 12 ? gone - 12 : 0;
        const std::pair<size_t, QColor> chosen[] = {{0, Qt::blue}, {before, Qt::darkGreen}, {melt.size() - 1, Qt::red}};
        for (const auto& [index, colour] : chosen) {
            const Frame& frame = melt[index];
            char name[60];
            std::snprintf(name, sizeof name, "T* = %.2f", frame.sample.wanted);
            Curve g{name, colour, {}, true};
            for (size_t bin = 0; bin < frame.g.size() && (bin + 0.5) * frame.gBin < 0.5 * frame.boxLength; ++bin)
                g.points.push_back(QPointF((bin + 0.5) * frame.gBin, frame.g[bin]));
            moments.push_back(g);
        }
        structure.show(moments);

        // --- 4. the energy on the way up and on the way down
        SeriesPlot loop("4. Heating and cooling: potential energy per atom", "temperature T*", "");
        std::vector<Curve> branches;
        const std::pair<const char*, QColor> ways[] = {{"melt", Qt::red}, {"freeze", Qt::blue}};
        for (const auto& [run, colour] : ways) {
            const Table series = readTable(processes + "/" + run + "/series.dat");
            const std::vector<double> temperature = series.where("production", "T_wanted"), energy = series.where("production", "Phi/N");
            const size_t length = std::max<size_t>(1, temperature.size() / 80);
            const std::vector<double> x = blockMeans(temperature, length), y = blockMeans(energy, length);
            Curve branch{std::string(run) == "melt" ? "heated" : "cooled", colour, {}, true};
            for (size_t i = 0; i < x.size(); ++i) branch.points.push_back(QPointF(x[i], y[i]));
            branches.push_back(branch);
        }
        loop.setKeyPosition(0.06, 0.96);
        loop.show(branches);

        QWidget window;
        window.setWindowTitle("Analysis of the runs");
        QGridLayout* layout = new QGridLayout(&window);
        layout->addWidget(blocks.pane(), 0, 0);
        layout->addWidget(melting.pane(), 0, 1);
        layout->addWidget(structure.pane(), 1, 0);
        layout->addWidget(loop.pane(), 1, 1);
        window.resize(1200, 860);
        if (picture.empty()) {
            window.show();
            return app.exec();
        }
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        app.processEvents();
        if (!window.grab().save(QString::fromStdString(picture))) throw std::runtime_error("cannot write " + picture);
        std::printf("the four plots are in %s\n", picture.c_str());
        return 0;
    } catch (const std::exception& e) {
        std::printf("analyse: %s\n", e.what());
        return 1;
    }
}

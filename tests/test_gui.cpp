// Test of the window, without a screen:
//
//   QT_QPA_PLATFORM=offscreen ./test_gui [folder for pictures]
//
// It looks at the plots (Qat's PlotView in a pane, our plotables, the phase
// diagram), writes an animated GIF and reads it back, fills in the dialog,
// steers the live view, saves and opens a film, loads runs, lets them go while
// the timer of the window ticks, presses the buttons, and looks at what the
// table and the tabs show.  The Open Inventor viewers need a real screen, so
// here the atoms are drawn off screen into pictures, which uses the same scene.
#include "Chart.h"
#include "Check.h"
#include "Explorer.h"
#include "GifWriter.h"
#include "Intro.h"
#include "MainWindow.h"
#include "MoleculeViewer.h"
#include "MoleculeScene.h"
#include "OffscreenRenderer.h"
#include "PhaseDiagramWidget.h"
#include "PlotPane.h"
#include "Plotables.h"
#include "QatPlotWidgets/PlotView.h"
#include "Results.h"
#include "RunDialog.h"
#include "StagePanel.h"
#include "Theme.h"
#include <Inventor/nodes/SoSeparator.h>
#include <QApplication>
#include <QFontInfo>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGuiApplication>
#include <QImageReader>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QStatusBar>
#include <QStyle>
#include <QStyleHints>
#include <QTabWidget>
#include <QTableWidget>
#include <functional>
#include <string>

// Let the event loop run until the condition holds
static bool spin(const std::function<bool()>& done, int milliseconds) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

// How many items of one kind a plot is made of at this moment
static int count(PlotPane& pane, int type) {
    int n = 0;
    for (const QGraphicsItem* item : pane.view()->scene()->items())
        if (item->type() == type) ++n;
    return n;
}

// A mouse event at a place in a pane, as the view inside it would get it
static void mouse(PlotPane& pane, QEvent::Type type, const QPointF& place, Qt::MouseButton button, Qt::MouseButtons held) {
    QWidget* target = pane.view()->viewport();
    QMouseEvent event(type, place, target->mapToGlobal(place), button, held, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &event);
}

// A film made up for the tests: 256 atoms on the way from a crystal to a liquid
static std::vector<Frame> madeUpFilm(size_t length) {
    std::vector<Frame> film(length);
    for (size_t i = 0; i < length; ++i) {
        Frame& f = film[i];
        const double way = double(i) / double(length);
        f.sample.step = 100 * i;
        f.sample.time = 0.4 * double(i);
        f.sample.temperature = f.sample.wanted = 0.6 + 1.2 * way;
        f.sample.density = 0.98;
        f.sample.potential = 256 * (-7.0 + 2.0 * way);
        f.sample.pressure = 1.0 + 8.0 * way;
        f.sample.order = 0.9 - 0.8 * way;
        f.boxLength = 6.39;
        f.positions.assign(256, System::Vector(1.0, 2.0, 3.0));
        f.speed2.assign(256, 1.0f);
        f.travel.assign(256, float(way));
        f.neighbours.assign(256, 12);
        f.g.resize(160);
        for (size_t k = 0; k < f.g.size(); ++k) f.g[k] = k < 36 ? 0.0f : 1.0f + float(std::cos(0.2 * double(k)) / (1.0 + 0.02 * double(k)));
    }
    return film;
}

static RunConfig quick(const std::string& name, const std::string& method, double temperature, double density) {
    RunConfig c;
    c.name = name;
    c.method = method;
    c.temperature = temperature;
    c.density = density;
    c.cells = 3;
    c.start = density < 0.1 ? "random" : "fcc";
    c.displacement = density < 0.1 ? 1.0 : 0.1;
    c.warmup = method == "MC" ? 1500 : 6000;
    c.production = method == "MC" ? 12000 : 30000;
    c.sampleEvery = method == "MC" ? 1 : 10;
    c.rdfEvery = method == "MC" ? 10 : 100;
    return c;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Theme::apply(app);
    PlotPane::setFamily(QFontInfo(Theme::mono(10)).family().toStdString(), 0.88);   // the plots in the typeface of the window
    const QString pictures = argc > 1 ? argv[1] : "";
    auto picture = [&](QWidget& widget, const char* name) {
        if (!pictures.isEmpty()) widget.grab().save(QDir(pictures).filePath(name));
    };

    section("a Qat plot in a pane");
    {
        PlotPane pane(PlotPane::Look::DARK);
        pane.resize(420, 330);
        pane.show();
        QCoreApplication::processEvents();
        // the view is Qat's own, laid out for a larger pane and shown smaller
        CHECK(pane.view() && pane.view()->parentWidget() == &pane);
        CHECK(pane.view()->width() > 2 * pane.width() && pane.view()->transform().m11() < 0.5);
        CHECK(!pane.view()->isGrid());                  // a dark pane draws its own grid
        CHECK(PlotPane(PlotPane::Look::PAPER).view()->isGrid());

        CHECK(pane.setRange(0.0, 10.0, -1.0, 1.0) && !pane.setRange(0.0, 10.0, -1.0, 1.0));
        CHECK(!pane.setRange(1.0, 1.0, 0.0, 1.0));      // an axis without length is refused
        CHECK_CLOSE(pane.view()->rect()->xmax(), 10.0, 1e-12);
        CHECK_CLOSE(pane.view()->rect()->ymin(), -1.0, 1e-12);
        const QRectF area = pane.plotArea();
        CHECK(area.left() > 30 && area.right() < pane.width() - 30 && area.top() > 30 && area.bottom() < pane.height() - 30);
        CHECK(area.width() > 0.7 * pane.width());       // most of the pane is plot
        const QPointF back = pane.toValue(pane.toPlace(3.0, 0.5));
        CHECK_CLOSE(back.x(), 3.0, 1e-9);
        CHECK_CLOSE(back.y(), 0.5, 1e-9);
        CHECK((pane.toPlace(0.0, 1.0) - area.topLeft()).manhattanLength() < 1e-6);
        CHECK((pane.toPlace(10.0, -1.0) - area.bottomRight()).manhattanLength() < 1e-6);

        // round numbers along the axes
        CHECK(PlotPane::ticks(0.0, 1.0, 5).size() == 6 && PlotPane::ticks(5.0, 5.0, 4).empty());
        CHECK_CLOSE(PlotPane::ticks(-6.93, -6.52, 4)[1], -6.8, 1e-9);
        CHECK(PlotPane::number(0.2, 0.2) == "0.2" && PlotPane::number(-6.95, 0.05) == "-6.95" && PlotPane::number(250, 50) == "250");

        // our plotables describe themselves to the view when it is drawn
        const int paths = count(pane, QGraphicsPathItem::Type), discs = count(pane, QGraphicsEllipseItem::Type),
                  polygons = count(pane, QGraphicsPolygonItem::Type), words = count(pane, QGraphicsSimpleTextItem::Type);
        PlotCurve* curve = pane.keep(std::make_unique<PlotCurve>());
        curve->points = {{1, -0.5}, {2, 0.5}, {3, 0.0}, {4, 0.8}, {5, -0.2}};
        curve->pen = QPen(Qt::white, 2);
        pane.redraw();
        CHECK(count(pane, QGraphicsPathItem::Type) == paths + 1);
        CHECK_CLOSE(curve->rectHint().width(), 4.0, 1e-12);
        curve->fading = true;
        pane.redraw();
        CHECK(count(pane, QGraphicsPathItem::Type) == paths + 4);   // in pieces, each brighter than the one before
        curve->points.resize(1);
        pane.redraw();
        CHECK(count(pane, QGraphicsPathItem::Type) == paths);       // one point is no line
        PlotMarker* marker = pane.keep(std::make_unique<PlotMarker>());
        marker->at = QPointF(5, 0);
        marker->shape = PlotMarker::Shape::BEACON;
        pane.redraw();
        CHECK(count(pane, QGraphicsEllipseItem::Type) == discs + 3);   // halo, dot, light
        marker->shown = false;
        pane.redraw();
        CHECK(count(pane, QGraphicsEllipseItem::Type) == discs);
        PlotRegion* region = pane.keep(std::make_unique<PlotRegion>());
        region->corners = {{1, -1}, {9, -1}, {5, 1}};
        region->brush = QColor(52, 56, 128);
        PlotLabel* label = pane.keep(std::make_unique<PlotLabel>());
        label->at = QPointF(5, -0.5);
        label->text = "solid";
        label->colour = Qt::white;
        pane.redraw();
        CHECK(count(pane, QGraphicsPolygonItem::Type) == polygons + 1 && count(pane, QGraphicsSimpleTextItem::Type) == words + 1);
        label->shown = false;
        region->corners.resize(2);                      // two corners are no region
        pane.redraw();
        CHECK(count(pane, QGraphicsPolygonItem::Type) == polygons && count(pane, QGraphicsSimpleTextItem::Type) == words);

        // picking a point with the mouse
        std::vector<QPointF> pointed;
        QObject::connect(&pane, &PlotPane::pointed, [&](double x, double y) { pointed.push_back(QPointF(x, y)); });
        mouse(pane, QEvent::MouseButtonPress, pane.toPlace(5.0, 0.0), Qt::LeftButton, Qt::LeftButton);
        CHECK(pointed.empty());                          // not asked for
        pane.setPicking(true);
        mouse(pane, QEvent::MouseButtonPress, pane.toPlace(5.0, 0.0), Qt::LeftButton, Qt::LeftButton);
        CHECK(pointed.size() == 1);
        if (!pointed.empty()) {
            CHECK_CLOSE(pointed.back().x(), 5.0, 1e-6);
            CHECK_CLOSE(pointed.back().y(), 0.0, 1e-6);
        }
        mouse(pane, QEvent::MouseButtonPress, QPointF(3, 3), Qt::LeftButton, Qt::LeftButton);
        CHECK(pointed.size() == 1);                      // in the margin
        mouse(pane, QEvent::MouseMove, pane.toPlace(7.0, 0.5), Qt::NoButton, Qt::LeftButton);
        CHECK(pointed.size() == 2 && std::fabs(pointed.back().x() - 7.0) < 1e-6);   // dragged
        mouse(pane, QEvent::MouseMove, pane.toPlace(8.0, 0.5), Qt::NoButton, Qt::NoButton);
        CHECK(pointed.size() == 2);                      // moved without a button

        // the tip of the pane is shown although the mouse rests on the view inside it
        pane.setToolTip("click to pick");
        QHelpEvent rest(QEvent::ToolTip, QPoint(200, 150), pane.view()->viewport()->mapToGlobal(QPoint(200, 150)));
        QCoreApplication::sendEvent(pane.view()->viewport(), &rest);
        CHECK(QToolTip::text() == "click to pick");
        QToolTip::hideText();

        // a chart of curves: the axes follow the data unless they are fixed
        Chart chart("", "temperature T*", "");
        chart.resize(400, 320);
        chart.QWidget::show();
        const std::vector<Chart::Series> one = {{"energy", Qt::cyan, {{0.6, -6.9}, {0.7, -6.8}, {0.8, -6.5}}, 2.2, true}};
        chart.plot(one, {{QPointF(0.8, -6.5), Qt::cyan}});
        CHECK(chart.series().size() == 1 && chart.series()[0].points.size() == 3);
        CHECK(chart.xLow() < 0.6 && chart.xHigh() > 0.8 && chart.yLow() < -6.9 && chart.yHigh() > -6.5);
        CHECK(count(chart, QGraphicsEllipseItem::Type) == 3 && count(chart, QGraphicsPathItem::Type) == 2);
        CHECK(chart.titleWidth() > 20);                  // without a heading the names of the curves are the title
        chart.setYRange(-8.0, -4.0);
        chart.setSmallestSpan(1.0, 0.0);
        chart.plot(one);
        CHECK(chart.yLow() == -8.0 && chart.yHigh() == -4.0 && chart.xHigh() - chart.xLow() >= 1.0);
        CHECK(count(chart, QGraphicsEllipseItem::Type) == 0);   // no marker this time

        // the phase diagram
        PhaseDiagramWidget diagram;
        diagram.resize(460, 380);
        diagram.show();
        QCoreApplication::processEvents();
        CHECK(diagram.xLow() == 0.0 && diagram.xHigh() == PhaseDiagramWidget::DENSITY_MAX && diagram.yLow() == PhaseDiagramWidget::TEMPERATURE_MIN);
        CHECK(count(diagram, QGraphicsPolygonItem::Type) == 7 + 3);   // seven regions, and a diamond for each state of the handout
        std::vector<QPointF> picked;
        QObject::connect(&diagram, &PhaseDiagramWidget::picked, [&](double density, double temperature) { picked.push_back(QPointF(density, temperature)); });
        mouse(diagram, QEvent::MouseButtonPress, diagram.toPlace(0.5, 1.0), Qt::LeftButton, Qt::LeftButton);
        CHECK(picked.empty());
        diagram.setInteractive(true);
        mouse(diagram, QEvent::MouseButtonPress, diagram.toPlace(0.5, 1.0), Qt::LeftButton, Qt::LeftButton);
        CHECK(picked.size() == 1 && std::fabs(picked.back().x() - 0.5) < 1e-6 && std::fabs(picked.back().y() - 1.0) < 1e-6);
        mouse(diagram, QEvent::MouseMove, QPointF(-50, -50), Qt::NoButton, Qt::LeftButton);   // dragged out of the diagram
        CHECK(picked.size() == 2 && picked.back().x() == PhaseDiagramWidget::DENSITY_MIN && picked.back().y() == PhaseDiagramWidget::TEMPERATURE_MAX);
        CHECK(!diagram.hasTarget());
        diagram.setTarget(0.8, 1.2);
        CHECK(diagram.hasTarget());
        diagram.clearTarget();
        CHECK(!diagram.hasTarget());
        const int before = count(diagram, QGraphicsEllipseItem::Type);
        diagram.setTracks({{"here", Theme::AMBER, {{0.8, 0.7}, {0.8, 1.0}}, true}, {"other", Theme::CYAN, {{0.3, 1.5}}, false}});
        CHECK(diagram.tracks().size() == 2);
        CHECK(count(diagram, QGraphicsEllipseItem::Type) == before + 3 + 1);   // a beacon for the bright one, a dot for the other
        picture(diagram, "plot_diagram.png");
    }

    section("the atoms at their true size");
    {
        // a sphere of diameter sigma, in a gas as in a crystal
        CHECK(MoleculeViewer::radiusFor(6.4) == 0.5 && MoleculeViewer::radiusFor(44.5) == 0.5);
        MoleculeScene scene;
        const std::vector<Eigen::Vector3d> atoms(32, Eigen::Vector3d(1, 1, 1));
        scene.showAtoms(atoms, 8.0);
        CHECK(scene.referenceLength() == 8.0);
        scene.showAtoms(atoms, 6.0);      // squeezed: the picture keeps its scale, so the box is seen to shrink
        CHECK(scene.referenceLength() == 8.0 && scene.boxLength() == 6.0);
        scene.showAtoms(atoms, 10.0);     // grown past where it started: the picture makes room
        CHECK(scene.referenceLength() == 10.0);
        scene.setReferenceLength(20.0);   // a film: one scale for all its frames
        scene.showAtoms(atoms, 7.0);
        CHECK(scene.referenceLength() == 20.0);
        scene.setReferenceLength(0);
        CHECK(scene.referenceLength() == 10.0);
        scene.forgetScale();              // a new simulation
        scene.showAtoms(atoms, 7.0);
        CHECK(scene.referenceLength() == 7.0);
        scene.showAtoms(std::vector<Eigen::Vector3d>(108, Eigen::Vector3d(1, 1, 1)), 5.0);   // other atoms: a new scale by itself
        CHECK(scene.referenceLength() == 5.0);

        // the periodic images: copies of the box round it, the atoms themselves still counted once
        CHECK(scene.images() == 1 && scene.atoms() == 108);
        for (int side : {3, 5, 1}) {
            scene.setImages(side);
            scene.showAtoms(std::vector<Eigen::Vector3d>(108, Eigen::Vector3d(1, 1, 1)), 5.0);
            scene.colourAtoms(std::vector<MoleculeScene::Colour>(108, MoleculeScene::Colour{1.0f, 0.5f, 0.0f}));
            CHECK(scene.images() == side && scene.atoms() == 108);
        }
        scene.setImages(4);   // the box sits in the middle, so an even number goes up to the next odd one
        CHECK(scene.images() == 5);
        scene.setImages(0);
        CHECK(scene.images() == 1);

        // the scale bar: a round number of nanometres, at most half the edge of what is shown
        CHECK_CLOSE(MoleculeScene::roundLength(1.15), 1.0, 1e-12);
        CHECK_CLOSE(MoleculeScene::roundLength(2.0), 2.0, 1e-12);
        CHECK_CLOSE(MoleculeScene::roundLength(7.9), 5.0, 1e-12);
        CHECK_CLOSE(MoleculeScene::roundLength(0.37), 0.2, 1e-12);
        CHECK_CLOSE(MoleculeScene::roundLength(34.0), 20.0, 1e-9);
        {
            MoleculeScene measured;
            measured.showAtoms(std::vector<Eigen::Vector3d>(4, Eigen::Vector3d(1, 1, 1)), 6.77);   // 2.31 nm: a bar of 1 nm
            CHECK_CLOSE(measured.scaleBar() * 0.3405, 1.0, 1e-9);
            measured.showAtoms(std::vector<Eigen::Vector3d>(4, Eigen::Vector3d(1, 1, 1)), 44.5);   // the gas, 15.2 nm: 5 nm
            CHECK_CLOSE(measured.scaleBar() * 0.3405, 5.0, 1e-9);
            measured.setImages(3);                                                                 // three boxes a side, 45 nm: 20 nm
            measured.showAtoms(std::vector<Eigen::Vector3d>(4, Eigen::Vector3d(1, 1, 1)), 44.5);
            CHECK_CLOSE(measured.scaleBar() * 0.3405, 20.0, 1e-9);
        }

        {
            // a scene drawn before it has any atoms (the process stage with no run): this crashed
            MoleculeScene empty;
            OffscreenRenderer renderer(200, 200);
            SoSeparator* seen = empty.withCamera();
            CHECK(renderer.render(seen, QColor(0, 0, 0)).width() == 200);
            seen->unref();
        }

        // the probe: one atom singled out, found again under a point of the picture
        std::vector<Eigen::Vector3d> three = {{1, 1, 1}, {3, 3, 3}, {5, 5, 5}};   // the second in the middle of a box of 6
        MoleculeScene probed;
        probed.showAtoms(three, 6.0);
        CHECK(probed.selected() == -1 && probed.trailPieces() == 0);
        SoSeparator* seen = probed.withCamera();
        CHECK(probed.pick(seen, 400, 400, 200, 200) == 1);   // the middle of the picture is the middle of the box
        CHECK(probed.pick(seen, 400, 400, 3, 3) == -1);      // nothing in the corner
        probed.setImages(3);
        probed.showAtoms(three, 6.0);
        seen->unref();
        seen = probed.withCamera();
        const int found = probed.pick(seen, 400, 400, 200, 200);
        CHECK(found >= 0 && found < 3);                      // an image counts as its atom
        seen->unref();
        probed.select(1);
        CHECK(probed.selected() == 1);
        probed.setTrail({{1, 1, 1}, {1.2, 1, 1}, {1.4, 1, 1}});
        CHECK(probed.trailPieces() == 1);
        probed.setTrail({{5.8, 1, 1}, {5.9, 1, 1}, {0.1, 1, 1}, {0.2, 1, 1}});   // across the edge of the box: the line is broken
        CHECK(probed.trailPieces() == 2);
        probed.setTrail({});
        CHECK(probed.trailPieces() == 0);
        probed.select(-1);
        CHECK(probed.selected() == -1);
    }

    section("the stage keeps up with the simulation");
    {
        const std::vector<Frame> film = madeUpFilm(120);
        StagePanel stage;
        stage.resize(1280, 760);
        stage.show();
        QCoreApplication::processEvents();
        QElapsedTimer clock;
        clock.start();
        for (const Frame& frame : film) {
            stage.addToPath(frame);
            stage.showFrame(frame);
            QCoreApplication::processEvents();   // painted, too
        }
        const double each = double(clock.nsecsElapsed()) * 1e-6 / double(film.size());
        std::printf("  a frame on the stage, four Qat plots drawn again: %.1f ms\n", each);
        CHECK(each < 33.0);   // thirty frames a second leave 33 ms
        CHECK(StagePanel::describe(film.front()) == "crystalline" && StagePanel::describe(film.back()) == "dense, disordered");
        CHECK(stage.diagram()->tracks().size() == 1 && stage.diagram()->tracks()[0].path.size() == film.size());

        // what the atoms are said to look like, for neighbour counts as they come out of runs
        auto looks = [&](double density, int neighbours, double order) {
            Frame f = film.back();
            f.sample.density = density;
            f.sample.order = order;
            f.neighbours.assign(256, static_cast<unsigned char>(neighbours));
            return StagePanel::describe(f);
        };
        CHECK(looks(0.003, 0, 0.02) == "dilute gas" && looks(0.10, 1, 0.07) == "dilute gas");
        CHECK(looks(0.30, 3, 0.12) == "dense gas" && looks(0.50, 5, 0.08) == "dense gas");
        CHECK(looks(0.65, 7, 0.08) == "dense, disordered" && looks(0.82, 9, 0.07) == "dense, disordered");   // a liquid all through, not clumps
        CHECK(looks(0.30, 8, 0.09) == "clusters and voids" && looks(0.10, 7, 0.13) == "clusters and voids");   // drops in a gas
        CHECK(looks(1.00, 12, 0.85) == "crystalline" && looks(0.90, 11, 0.63) == "crystalline");
    }

    section("an animated GIF, written here and read by Qt");
    {
        QTemporaryDir scratch;
        const QString path = scratch.filePath("test.gif");
        // five pictures of few colours: a square that moves over stripes
        std::vector<QImage> pictures;
        for (int k = 0; k < 5; ++k) {
            QImage image(96, 64, QImage::Format_RGB32);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 96; ++x) image.setPixel(x, y, qRgb(16, 20 + 8 * (y / 8), 28));
            for (int y = 20; y < 36; ++y)
                for (int x = 10 + 15 * k; x < 26 + 15 * k; ++x) image.setPixel(x, y, qRgb(255, 184, 84));
            pictures.push_back(image);
        }
        {
            GifWriter film(path, 10, 1.5);
            for (const QImage& image : pictures) film.add(image);
            CHECK(film.pictures() == 5);
            CHECK_THROWS(film.add(QImage(10, 10, QImage::Format_RGB32)), std::invalid_argument);   // another size
            CHECK_THROWS(film.add(QImage()), std::invalid_argument);
            film.finish();
            CHECK_THROWS(film.add(pictures[0]), std::logic_error);
        }
        QImageReader reader(path);
        CHECK(reader.format() == "gif" && reader.imageCount() == 5 && reader.size() == QSize(96, 64));
        bool same = true;
        int pause = 0, rest = 0;
        for (int k = 0; k < 5 && same; ++k) {
            const QImage read = reader.read().convertToFormat(QImage::Format_RGB32);
            (k < 4 ? pause : rest) = reader.nextImageDelay();
            same = read == pictures[size_t(k)];
        }
        CHECK(same);                             // so few colours come back exactly
        CHECK(pause == 100 && rest == 1500);     // ten a second, and a rest at the end
        std::printf("  5 pictures of 96 x 64 in %lld bytes\n", static_cast<long long>(QFile(path).size()));

        // more colours than a GIF holds (a smooth shading, as on the atoms):
        // each comes back close to what it was
        QImage rich(128, 128, QImage::Format_RGB32);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) rich.setPixel(x, y, qRgb(2 * x, 2 * y, 100));
        const QString second = scratch.filePath("rich.gif");
        {
            GifWriter one(second, 10);
            one.add(rich);
        }   // finished when it goes out of scope
        const QImage read = QImageReader(second).read().convertToFormat(QImage::Format_RGB32);
        CHECK(read.size() == rich.size());
        double error = 0;
        int worst = 0;
        if (read.size() == rich.size())
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 128; ++x) {
                    const QRgb a = rich.pixel(x, y), b = read.pixel(x, y);
                    const int d = std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
                    error += d / (128.0 * 128.0);
                    worst = std::max(worst, d);
                }
        std::printf("  16384 colours in 255: off by %.1f of 255 on average, %d at worst\n", error, worst);
        // (the pixels are dithered: one of them may be half a palette colour off, so that their neighbourhood is right)
        CHECK(error < 12 && worst < 48);
        CHECK_THROWS(GifWriter("/no/such/folder/film.gif", 10), std::runtime_error);
    }

    section("the configuration dialog");
    {
        RunDialog dialog({"MC", "MD"});
        dialog.choose("solid", "MC");
        RunConfig c = dialog.config();
        CHECK(c.method == "MC" && c.name == "solid-mc");
        CHECK_CLOSE(c.temperature, 0.584, 1e-9);
        CHECK_CLOSE(c.density, 0.98, 1e-9);
        CHECK(c.start == "fcc" && c.particles() == 256);
        dialog.choose("gas", "MD");
        c = dialog.config();
        CHECK(c.method == "MD" && c.start == "random");
        CHECK_CLOSE(c.timeStep, 0.005, 1e-9);

        // what goes in comes out
        RunConfig mine = quick("mine", "MC", 1.25, 0.6);
        mine.seed = 17;
        mine.cutoff = 2.5;
        dialog.setConfig(mine);
        c = dialog.config();
        CHECK(c.name == "mine" && c.method == "MC" && c.cells == 3 && c.seed == 17 && c.start == "fcc");
        CHECK_CLOSE(c.temperature, 1.25, 1e-9);
        CHECK_CLOSE(c.density, 0.6, 1e-9);
        CHECK_CLOSE(c.cutoff, 2.5, 1e-9);
        CHECK(c.warmup == mine.warmup && c.production == mine.production && c.sampleEvery == 1 && c.rdfEvery == 10);
        CHECK_CLOSE(c.displacement, 0.1, 1e-9);

        // OK is refused while a value is wrong
        mine.name = "";
        dialog.setConfig(mine);
        dialog.accept();
        CHECK(dialog.result() != QDialog::Accepted);
        mine.name = "mine";
        dialog.setConfig(mine);
        dialog.accept();
        CHECK(dialog.result() == QDialog::Accepted);
        // a process: an end state and frames
        RunConfig heated = quick("heated", "MD", 0.6, 0.98);
        heated.endTemperature = 1.8;
        heated.frames = 120;
        dialog.setConfig(heated);
        c = dialog.config();
        CHECK(c.process() && c.frames == 120);
        CHECK_CLOSE(c.endTemperature, 1.8, 1e-9);
        CHECK_CLOSE(c.endDensity, 0.0, 1e-12);

        dialog.choose("liquid", "MD");
        dialog.resize(dialog.sizeHint());
        picture(dialog, "gui_dialog.png");
    }

    section("the live view");
    {
        MainWindow window;
        window.drawOffScreen();
        window.resize(1440, 900);
        window.show();
        Explorer* explorer = window.explorer();
        CHECK(window.pages()->count() == 2 && window.pages()->currentIndex() == 0);

        // it starts by itself, as a liquid, and the film grows
        CHECK(explorer->run() && spin([&] { return explorer->run()->step() > 300 && explorer->film().size() >= 5; }, 20000));
        Frame liquid = explorer->film().back();
        CHECK(liquid.atoms() == 256);
        CHECK_CLOSE(liquid.sample.density, 0.8232, 1e-6);
        CHECK(spin([&] { return explorer->run()->step() > 1500; }, 20000));
        picture(window, "explore.png");

        // steering: hotter and thinner
        explorer->setSpeed(8000);
        explorer->steer(0.40, 1.50);
        CHECK(explorer->stage()->caption() == "Supercritical argon at 180 K");   // the caption follows the target
        CHECK_CLOSE(explorer->run()->wantedDensity(), 0.40, 1e-12);
        CHECK(spin([&] { return std::fabs(explorer->run()->lastFrame().sample.density - 0.40) < 1e-6; }, 30000));
        CHECK(spin([&] { return std::fabs(explorer->run()->lastFrame().sample.temperature - 1.5) < 0.2; }, 30000));

        // the introduction: five steps over the page; two of them wait until the thing is done
        Intro* intro = explorer->intro();
        CHECK(!intro->active() && intro->steps() == 5);
        intro->start();
        CHECK(intro->active() && intro->step() == 0 && !explorer->stage()->atomsDimmed());   // the first step is about the atoms
        // at no step does the card lie over the 3D view, which would draw on top of it, or outside the page
        const QRect view(explorer->stage()->mapTo(explorer, explorer->stage()->atomsArea().topLeft()), explorer->stage()->atomsArea().size());
        bool clear = true;
        for (int k = 0; k < intro->steps(); ++k) {
            if (k > 0) intro->next();
            const QRect card = intro->cardArea();
            clear = clear && !card.intersects(view) && explorer->rect().contains(card) && card.width() > 100;
            if (k == 2) {
                spin([] { return false; }, 600);
                picture(window, "explore_intro_readings.png");
            }
        }
        CHECK(clear && intro->step() == 4);
        CHECK(explorer->stage()->atomsDimmed());   // the 3D view stands back while another part is lit
        intro->start();
        explorer->steer(0.82, 0.76);       // not what the first step is about: it stays
        CHECK(intro->step() == 0);
        intro->next();
        CHECK(intro->step() == 1);
        spin([] { return false; }, 600);   // the light travels to the diagram
        picture(window, "explore_intro.png");
        explorer->steer(0.8232, 0.751);    // the diagram is used: on to the next
        CHECK(intro->step() == 2);
        intro->next();
        CHECK(intro->step() == 3);
        explorer->play("melt");            // a scenario is started: on to the last
        CHECK(intro->step() == 4 && intro->active());
        intro->next();                     // DONE
        CHECK(!intro->active() && !explorer->stage()->atomsDimmed());
        intro->start();
        intro->skip();
        CHECK(!intro->active());
        explorer->steer(0.8232, 0.751);    // with the tour over, nothing listens
        CHECK(!intro->active());
        explorer->startAt(0.8232, 0.751, "Liquid argon at 90 K");
        explorer->setSpeed(8000);
        CHECK(spin([&] { return explorer->film().size() >= 5; }, 20000));

        // a state set by hand is a point on the diagram: no track behind it
        CHECK(!explorer->stage()->trackShown() && explorer->stage()->diagram()->tracks().back().path.size() == 1);
        explorer->stage()->setTrackShown(true);
        // the path on the diagram can be wiped; the film is kept and the path grows again
        CHECK(explorer->stage()->diagram()->tracks().back().path.size() > 3);
        const size_t kept = explorer->film().size();
        explorer->clearTrack();
        CHECK(explorer->stage()->diagram()->tracks().back().path.empty() && explorer->film().size() >= kept);
        CHECK(spin([&] { return explorer->stage()->diagram()->tracks().back().path.size() >= 2; }, 10000));
        CHECK(explorer->stage()->diagram()->tracks().back().path.size() < explorer->film().size());
        explorer->stage()->setTrackShown(false);

        // the pressure is held back while a fresh start settles, and shown after
        explorer->startAt(0.8232, 0.751, "Liquid argon at 90 K");
        explorer->setSpeed(8000);
        CHECK(spin([&] { return explorer->film().size() >= 2; }, 20000) && explorer->run()->step() < 1500 ? explorer->stage()->settling() : true);
        CHECK(spin([&] { return explorer->run()->step() > 2500 && !explorer->stage()->settling(); }, 30000));
        explorer->steer(0.8232, 1.2);      // a jump of the temperature: held back again
        CHECK(spin([&] { return explorer->stage()->settling(); }, 10000));
        CHECK(spin([&] { return !explorer->stage()->settling(); }, 30000));
        explorer->startAt(0.8232, 0.751, "Liquid argon at 90 K");
        explorer->setSpeed(8000);
        CHECK(spin([&] { return explorer->run()->step() > 2500 && !explorer->stage()->settling(); }, 30000));

        // what an atom feels, worked out from a frame: in the liquid the forces add up to nothing,
        // and the energies, each pair counted twice, to twice the potential energy
        {
            const Frame now = explorer->run()->lastFrame();
            Eigen::Vector3d sum = Eigen::Vector3d::Zero();
            double energy = 0, largest = 0;
            for (size_t i = 0; i < now.positions.size(); ++i) {
                const StagePanel::Felt felt = StagePanel::felt(now, i);
                sum += felt.force;
                energy += felt.energy;
                largest = std::max(largest, felt.force.norm());
            }
            const double n = double(now.positions.size());
            CHECK(sum.norm() < 1e-9 * n && largest > 1.0);
            CHECK_CLOSE(0.5 * energy / n, (now.sample.potential + now.sample.energyCorrection) / n, 1e-3);
            std::printf("  potential energy per atom from the atoms' own energies: %.5f, from the run: %.5f\n", 0.5 * energy / n,
                        (now.sample.potential + now.sample.energyCorrection) / n);
        }

        // the probe: by number in the box below, or by a double click on the picture
        QSpinBox* number = explorer->findChild<QSpinBox*>("probe");
        CHECK(number && number->value() == 0 && number->maximum() == 256 && explorer->stage()->probe() == -1);
        QPushButton* release = explorer->findChild<QPushButton*>("release");
        CHECK(release && !release->isEnabled());
        number->setValue(5);
        CHECK(release->isEnabled() && explorer->stage()->probe() == 4);
        release->click();              // one press lets go
        CHECK(number->value() == 0 && explorer->stage()->probe() == -1 && !release->isEnabled());
        // the diagram stands alone until PLOTS brings the three charts out
        QPushButton* plots = explorer->findChild<QPushButton*>("plots");
        CHECK(plots && !plots->isChecked() && !explorer->stage()->chartsShown());
        const int alone = explorer->stage()->diagram()->width();
        plots->click();
        QCoreApplication::processEvents();
        CHECK(explorer->stage()->chartsShown() && explorer->stage()->diagram()->width() < alone);
        picture(window, "explore_plots.png");
        plots->click();
        QCoreApplication::processEvents();
        CHECK(!explorer->stage()->chartsShown() && explorer->stage()->diagram()->width() == alone);

        // the same from the column of the probe itself, and the further controls are out of sight until asked for
        QPushButton* advanced = explorer->findChild<QPushButton*>("advanced");
        CHECK(advanced && !advanced->isChecked() && !number->isVisible());
        advanced->click();
        CHECK(number->isVisible());
        advanced->click();
        CHECK(!number->isVisible());
        number->setValue(9);
        {
            // with the next frame the values are there, and once drawn RELEASE has its place
            CHECK(spin([&] {
                explorer->stage()->probeColumn()->grab();
                return explorer->stage()->releaseArea().width() > 10;
            }, 10000));
            const QPointF at = explorer->stage()->releaseArea().center();
            QMouseEvent press(QEvent::MouseButtonPress, at, explorer->stage()->probeColumn()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(explorer->stage()->probeColumn(), &press);
            CHECK(explorer->stage()->probe() == -1 && number->value() == 0);
        }
        number->setValue(137);
        CHECK(explorer->stage()->probe() == 136);
        CHECK(spin([&] { return explorer->stage()->trail().size() >= 4; }, 20000));   // its way is being traced
        int hit = -1;
        for (double across : {0.5, 0.45, 0.55, 0.4, 0.6})   // a liquid: there is an atom near the middle
            if (hit < 0) hit = explorer->stage()->pickInPicture(across, 0.5);
        CHECK(hit >= 0 && hit < 256);
        CHECK(explorer->stage()->pickInPicture(0.004, 0.004) == -1);
        {
            // the click itself, on the middle of the picture and then on its corner
            QWidget* shown = explorer->stage()->pictureWidget();
            const QPointF middle(0.5 * shown->width(), 0.5 * shown->height());
            QMouseEvent click(QEvent::MouseButtonDblClick, middle, shown->mapToGlobal(middle), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(shown, &click);
            const int now = explorer->stage()->probe();
            CHECK(number->value() == now + 1);                           // the box shows what was clicked
            CHECK(now < 0 || now == 136 || explorer->stage()->trail().size() <= 1);    // another atom: its trail starts again
            explorer->setSpeed(300);   // slowly, so that the trail is a smooth line
            if (now >= 0) spin([&] { return explorer->stage()->trail().size() >= 60; }, 20000);
            picture(window, "explore_probe.png");
            explorer->setSpeed(8000);
            QMouseEvent away(QEvent::MouseButtonDblClick, QPointF(1, 1), shown->mapToGlobal(QPointF(1, 1)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(shown, &away);
            CHECK(explorer->stage()->probe() == -1 && number->value() == 0);   // empty space lets go
        }
        explorer->setAtoms(500);
        CHECK(number->maximum() == 500);
        number->setValue(400);
        CHECK(explorer->stage()->probe() == 399);
        explorer->setAtoms(256);       // a smaller system: there is no atom 400 any more
        CHECK(number->maximum() == 256 && number->value() == 0 && explorer->stage()->probe() == -1);
        explorer->startAt(0.8232, 0.751, "Liquid argon at 90 K");
        explorer->setSpeed(8000);
        CHECK(spin([&] { return explorer->film().size() >= 5; }, 20000));

        // a pause holds the film still
        explorer->setPaused(true);
        CHECK(spin([&] { return explorer->run()->state() == Run::State::PAUSED; }, 5000));
        size_t length = explorer->film().size();
        spin([] { return false; }, 300);
        CHECK(explorer->film().size() == length);
        explorer->setPaused(false);

        // a process: starts afresh on the lattice and is led along its path
        explorer->play("melt");
        CHECK(explorer->playing());
        CHECK_CLOSE(explorer->run()->config().density, 0.98, 1e-12);
        CHECK(spin([&] { return explorer->run()->wantedTemperature() > 0.75; }, 60000));   // it has set off
        CHECK(explorer->stage()->trackShown() && explorer->stage()->diagram()->tracks().back().path.size() > 1);   // a process draws its path
        CHECK(explorer->playing());
        CHECK(StagePanel::describe(explorer->run()->lastFrame()) == "crystalline");
        picture(window, "explore_melting.png");
        // the hand takes over
        explorer->steer(0.98, 0.6);
        CHECK(!explorer->playing());
        CHECK(!explorer->stage()->trackShown() && explorer->stage()->diagram()->tracks().back().path.size() == 1);   // and the hand ends it

        explorer->play("boil");   // not a process: nothing happens
        CHECK(!explorer->playing());

        // a pressure is held instead of a density: the box follows
        explorer->startAt(0.80, 1.0, "A liquid");
        explorer->setSpeed(8000);
        CHECK(spin([&] { return explorer->run()->step() > 400; }, 20000));
        explorer->setPressureHeld(true, 120.0);   // MPa: a good deal more than it has
        CHECK(explorer->pressureHeld() && explorer->run()->holdsPressure());
        CHECK_CLOSE(explorer->run()->wantedPressure(), 120.0 / 41.9, 1e-9);
        CHECK(spin([&] { return explorer->run()->lastFrame().sample.density > 0.84; }, 60000));
        explorer->steer(0.3, 1.1);   // a click now sets the temperature only
        CHECK(explorer->run()->holdsPressure() && explorer->run()->wantedTemperature() == 1.1);
        explorer->setPressureHeld(false, 120.0);
        CHECK(!explorer->run()->holdsPressure() && explorer->run()->wantedDensity() > 0.8);   // it stays where the box had come to

        // Monte Carlo alongside: a second run at the same state, its g(r) and energy on the stage
        CHECK(explorer->shadow() == nullptr && !explorer->stage()->hasCompanion());
        explorer->setAlongside(true);
        CHECK(explorer->shadow() && explorer->shadow()->config().method == "MC" && explorer->shadow()->particles() == explorer->run()->particles());
        CHECK(spin([&] { return explorer->stage()->hasCompanion() && explorer->shadow()->step() > 50; }, 20000));
        explorer->steer(0.75, 1.3);
        CHECK(spin([&] { return std::fabs(explorer->shadow()->lastFrame().sample.density - 0.75) < 1e-6; }, 60000));   // it goes where the other goes
        CHECK(explorer->shadow()->wantedTemperature() == 1.3);
        picture(window, "explore_alongside.png");
        explorer->setAlongside(false);
        CHECK(explorer->shadow() == nullptr && !explorer->stage()->hasCompanion());

        // more atoms; and a start from the atoms that a run has left
        explorer->setAtoms(500);
        CHECK(explorer->atoms() == 500);
        CHECK(spin([&] { return explorer->run()->step() > 200; }, 30000));
        QTemporaryDir states;
        const QString atoms = states.filePath("final.xyz");
        writeConfiguration(atoms.toStdString(), explorer->run()->snapshot());
        const double left = explorer->run()->lastFrame().sample.density;
        explorer->setAtoms(256);
        CHECK(explorer->atoms() == 256);
        CHECK(explorer->startFrom(atoms));
        CHECK(explorer->atoms() == 500 && std::fabs(explorer->run()->config().density - left) < 1e-6);
        CHECK(explorer->run()->lastFrame().sample.order < 0.5);   // a fluid from the first moment, not the lattice
        CHECK(!explorer->startFrom(states.filePath("nothing.xyz")) && explorer->atoms() == 500);
        explorer->setAtoms(256);

        // a process at constant pressure sets the box free by itself
        explorer->play("isobar");
        CHECK(explorer->playing() && explorer->pressureHeld() && explorer->run()->holdsPressure());
        explorer->play("melt");
        CHECK(explorer->playing() && !explorer->pressureHeld() && !explorer->run()->holdsPressure());
        explorer->steer(0.98, 0.6);
        CHECK(spin([&] { return explorer->film().size() >= 6; }, 20000));

        // the film is saved, opened again and played
        QTemporaryDir scratch;
        const QString file = scratch.filePath("film_test.frames");
        explorer->saveFilm(file);
        const size_t saved = readFrames(file.toStdString()).size();
        CHECK(saved >= 5 && saved <= explorer->film().size());
        CHECK(!explorer->openFilm(scratch.filePath("nothing.frames")));   // no such file: the simulation stays on the stage
        CHECK(explorer->run()->state() == Run::State::RUNNING);
        CHECK(explorer->openFilm(file));
        CHECK(explorer->film().size() == saved && explorer->filmPosition() == 0);
        CHECK(spin([&] { return explorer->run()->state() == Run::State::PAUSED; }, 5000));   // the simulation waits meanwhile
        explorer->steer(0.5, 1.0);   // and is not steered
        CHECK(explorer->film().size() == saved);
        explorer->setReplaying(true);
        CHECK(explorer->replaying());
        CHECK(spin([&] { return explorer->filmPosition() >= 3; }, 5000));
        picture(window, "explore_film.png");
        explorer->setReplaying(false);
        CHECK(!explorer->replaying());
        explorer->backToNow();
        CHECK(explorer->film().empty());
        CHECK(spin([&] { return explorer->run()->state() == Run::State::RUNNING && explorer->film().size() >= 6; }, 20000));   // a film of its own again

#ifdef ARGON_OFFSCREEN
        // ... and as an animated GIF, which the animate program draws while the window goes on
        const QString gif = scratch.filePath("film_test.gif");
        QFile::remove(file);
        explorer->saveFilm(gif);
        CHECK(QFile::exists(file));   // the frames are put beside it
        CHECK(explorer->filmBeingMade());
        CHECK(spin([&] { return !explorer->filmBeingMade(); }, 120000));
        QImageReader reader(gif);
        CHECK(reader.format() == "gif" && reader.imageCount() >= 3 && reader.size() == QSize(768, 456));
#endif
    }

    section("the bench introduces itself");
    {
        MainWindow window;
        window.drawOffScreen();
        window.resize(1440, 900);
        window.show();
        {
            // the buttons of the bar are all set in one type
            const QList<QToolButton*> buttons = window.findChild<QToolBar*>()->findChildren<QToolButton*>();
            bool alike = buttons.size() >= 6;
            for (QToolButton* each : buttons) alike = alike && each->font() == buttons.first()->font();
            CHECK(alike);
        }
        Intro* intro = window.benchIntro();
        CHECK(intro && intro->steps() == 5 && !intro->active());
        window.pages()->setCurrentIndex(1);            // introductions are off: nothing by itself
        spin([] { return false; }, 600);
        CHECK(!intro->active());
        window.pages()->setCurrentIndex(0);
        window.setIntroductions(true);
        window.pages()->setCurrentIndex(1);            // the first time the bench is opened
        CHECK(spin([&] { return intro->active(); }, 5000));
        bool inside = true;
        for (int k = 0; k < intro->steps(); ++k) {
            if (k > 0) intro->next();
            const QRect card = intro->cardArea();
            inside = inside && window.rect().contains(card) && card.width() > 100;
            if (k == 2) {
                spin([] { return false; }, 600);
                picture(window, "gui_intro.png");
            }
        }
        CHECK(inside && intro->step() == 4);
        intro->next();                                 // DONE
        CHECK(!intro->active());
        window.pages()->setCurrentIndex(0);
        window.pages()->setCurrentIndex(1);            // not a second time
        spin([] { return false; }, 600);
        CHECK(!intro->active());
        intro->start();                                // F1 does this
        CHECK(intro->active());
        window.pages()->setCurrentIndex(0);            // leaving the bench ends it
        CHECK(!intro->active());
    }

    section("stop a run, then remove it");
    {
        // on every tab: runs started, stopped while they go, and taken off the list one by one
        for (int tab = 0; tab < 5; ++tab) {
            MainWindow window;
            window.drawOffScreen();
            window.resize(1440, 900);
            window.show();
            window.pages()->setCurrentIndex(1);
            window.tabs()->setCurrentIndex(tab);
            RunConfig heated = quick("heated", "MD", 0.584, 0.98);
            heated.endTemperature = 1.5;
            heated.frames = 40;
            heated.production = 400000;
            window.addRun(quick("first", "MD", 0.751, 0.82));
            window.addRun(quick("second", "MC", 0.751, 0.82));
            window.addRun(heated);
            window.startAll();
            CHECK(spin([&] { return window.manager().run(2).step() > 1500; }, 30000));
            window.stopAll();
            CHECK(spin([&] { return window.manager().run(0).ended() && window.manager().run(2).ended(); }, 10000));
            spin([] { return false; }, 400);   // the timer of the window ticks a few times
            for (int left = 3; left > 0; --left) {
                window.selectRun(left == 3 ? 1 : left - 1);   // the middle one first, then the last each time
                window.removeSelected();
                spin([] { return false; }, 250);
                CHECK(int(window.manager().size()) == left - 1);
            }
            window.removeSelected();   // nothing left: nothing happens
            CHECK(window.selectedRun() == -1);
        }
    }

    section("runs in the window");
    {
        MainWindow window;
        window.drawOffScreen();
        window.resize(1440, 900);
        window.show();
        window.pages()->setCurrentIndex(1);
        CHECK(window.selectedRun() == -1);
        CHECK(window.tabs()->count() == 5);
        window.startAll();   // with nothing on the list it says what to do
        CHECK(window.statusBar()->currentMessage().contains("nothing to start"));

        CHECK(window.addRun(quick("liquid-md", "MD", 0.751, 0.82)));
        CHECK(window.addRun(quick("liquid-mc", "MC", 0.751, 0.82)));
        CHECK(window.addRun(quick("solid-md", "MD", 0.584, 0.98)));
        CHECK(window.addRun(quick("solid-mc", "MC", 0.584, 0.98)));
        CHECK(window.addRun(quick("gas-mc", "MC", 0.835, 0.0029)));
        CHECK(window.manager().size() == 5 && window.selectedRun() == 0);

        // a run that makes no sense is refused and the reason is shown
        RunConfig bad = quick("bad", "MD", 0.751, 0.82);
        bad.method = "XYZ";
        CHECK(!window.addRun(bad));
        CHECK(window.statusBar()->currentMessage().contains("unknown method"));
        CHECK(window.manager().size() == 5);
        CHECK(!window.loadConfigFile("/no/such/file.cfg"));
        CHECK(window.statusBar()->currentMessage().contains("cannot open"));
        window.statusBar()->clearMessage();
        window.tabs()->setFocus();

        // start; the timer of the window feeds the queue
        window.manager().setMaxThreads(3);
        window.startAll();
        CHECK(window.manager().active() == 3 && window.manager().queued(3) && window.manager().queued(4));
        CHECK(spin([&] { return window.manager().run(0).step() > 2000; }, 20000));
        window.pauseOrResume();
        CHECK(spin([&] { return window.manager().run(0).state() == Run::State::PAUSED; }, 5000));
        window.refresh();
        picture(window, "gui_running.png");
        window.pauseOrResume();
        CHECK(spin([&] { return !window.manager().busy(); }, 120000));
        for (size_t i = 0; i < window.manager().size(); ++i) CHECK(window.manager().run(i).state() == Run::State::FINISHED);

        // every tab, with every run selected once
        window.refresh();
        for (int tab = 0; tab < window.tabs()->count(); ++tab) {
            window.tabs()->setCurrentIndex(tab);
            for (int row = 0; row < 5; ++row) {
                window.selectRun(row);
                QCoreApplication::processEvents();
            }
            window.selectRun(tab == 2 ? 1 : 0);   // autocorrelation: a Monte Carlo run
            window.refresh();
            QCoreApplication::processEvents();
            picture(window, qPrintable(QString("gui_tab%1.png").arg(tab)));
        }

        // the table of runs and the table of results are filled in
        QTableWidget* table = window.findChild<QTableWidget*>("runs");   // by name: Qat's label editors have tables of their own
        CHECK(table && table->rowCount() == 5);
        if (table) {
            CHECK(table->item(0, 0)->text() == "liquid-md" && table->item(0, 5)->text() == "finished");
            CHECK(table->item(0, 8)->text().contains("±"));      // <T*> with its error
            CHECK(table->item(1, 8)->text() == "0.7510");        // Monte Carlo: the set temperature
            CHECK(!table->item(4, 10)->text().isEmpty());
        }
        Summary md = summarize(window.manager().run(0)), mc = summarize(window.manager().run(1));
        std::printf("  liquid, 108 atoms: U/N = %.4f (MD, T = %.4f), %.4f (MC)\n", md.energy.value, md.temperature.value, mc.energy.value);
        CHECK_CLOSE(md.energy.value, mc.energy.value, 0.1);

        // save the results, remove a run, stop the rest
        if (!pictures.isEmpty()) {
            QString folder = QDir(pictures).filePath("gui_results");
            window.saveResultsTo(folder);
            CHECK(QFile::exists(folder + "/summary.txt") && QFile::exists(folder + "/liquid-mc/rdf.dat"));
            QDir(folder).removeRecursively();
        }
        // a process on the bench: its frames are kept and can be played back
        RunConfig heating = quick("heating", "MD", 0.584, 0.98);
        heating.warmup = 1000;
        heating.production = 12000;
        heating.endTemperature = 2.0;
        heating.frames = 60;
        CHECK(window.addRun(heating));
        window.startAll();
        CHECK(spin([&] { return window.manager().run(5).ended(); }, 60000));
        CHECK(window.manager().run(5).frameCount() == 61);
        window.selectRun(5);
        window.tabs()->setCurrentIndex(3);
        window.refresh();
        QCoreApplication::processEvents();
        picture(window, "gui_process.png");
        window.selectRun(1);
        window.refresh();   // a run without frames is shown as it is

        window.selectRun(5);
        window.removeSelected();
        window.selectRun(2);
        window.removeSelected();
        CHECK(window.manager().size() == 4 && table && table->rowCount() == 4);
        CHECK(window.manager().run(2).config().name == "solid-mc");
        window.addRun(quick("another", "MD", 0.751, 0.82));
        window.startAll();
        CHECK(spin([&] { return window.manager().run(4).step() > 100; }, 20000));
        window.stopAll();
        CHECK(spin([&] { return !window.manager().busy(); }, 5000));
        CHECK(window.manager().run(4).state() == Run::State::STOPPED);
        window.refresh();
    }   // closing the window with everything in it must not hang or crash

    return report("test_gui");
}

// The analyst's program: turns the files written by argonbatch into the
// figures and the tables of the report.  The figures are Qat plots.
//
//   makeplots results/production results/timestep report [results/processes]
//
// reads   <production>/<run>/series.dat, rdf.dat, autocorrelation.dat and
//         <production>/summary.csv for the six runs gas-md ... solid-mc,
//         <timestep>/summary.csv for the runs at different time steps,
//         <processes>/<run>/series.dat for melt, freeze, condense, evaporate
//         and compress
// writes  <report>/figures/*.png and <report>/table_*.tex
//
// No window is opened and no screen is needed.
#include "QatGenericFunctions/Exp.h"
#include "QatGenericFunctions/FixedConstant.h"
#include "QatGenericFunctions/InterpolatingFunction.h"
#include "QatGenericFunctions/Variable.h"
#include "QatPlotWidgets/PlotView.h"
#include "QatPlotting/PlotFunction1D.h"
#include "QatPlotting/PlotKey.h"
#include "QatPlotting/PlotProfile.h"
#include "QatPlotting/PlotStream.h"
#include "QatPlotting/RealArg.h"
#include "Data.h"
#include "PhaseDiagram.h"
#include "PhaseDiagramWidget.h"
#include "Theme.h"
#include "Units.h"
#include <QApplication>
#include <QGuiApplication>
#include <QStyle>
#include <QStyleHints>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using Columns = std::vector<std::vector<double>>;

// A text file of numbers in columns, by the number of the column
static Columns readColumns(const std::string& path) {
    return readTable(path).columns();
}

// One run of summary.csv
struct Result {
    std::string name, method;
    double n, setT, rho, T, dT, U, dU, P, dP, Pmodel, dPmodel, Cv, dCv, Phi, dPhi, Urdf, Prdf, tau, accepted, stepSize, drift,
        scatter, samples, seconds, slope, dSlope;
};

static std::map<std::string, Result> readSummary(const std::string& path) {
    std::map<std::string, Result> results;
    for (const Record& run : readSummaryTable(path)) {
        Result r;
        r.name = run.name;
        r.method = run.method;
        r.n = run["atoms"];
        r.setT = run["T_set"];
        r.rho = run["rho"];
        r.T = run["T"];
        r.dT = run["T_err"];
        r.U = run["U"];
        r.dU = run["U_err"];
        r.P = run["P"];
        r.dP = run["P_err"];
        r.Pmodel = run["P_model"];
        r.dPmodel = run["P_model_err"];
        r.Cv = run["Cv"];
        r.dCv = run["Cv_err"];
        r.Phi = run["Phi"];
        r.dPhi = run["Phi_err"];
        r.Urdf = run["U_rdf"];
        r.Prdf = run["P_rdf"];
        r.tau = run["tau"];
        r.accepted = run["acceptance"];
        r.stepSize = run["step_size"];
        r.drift = run["E_drift"];
        r.scatter = run["E_scatter"];
        r.samples = run["samples"];
        r.seconds = run["seconds"];
        r.slope = run["dPdT"];
        r.dSlope = run["dPdT_err"];
        results[r.name] = r;
    }
    return results;
}

// The picture of a view into a file.  PlotView::save() would go by way of the
// clipboard and leave the picture there.
static void save(QWidget& view, const std::string& path) {
    if (!view.grab().save(QString::fromStdString(path))) throw std::runtime_error("cannot write " + path);
}

static void labels(PlotView& view, const std::string& title, const std::string& x, const std::string& y) {
    PlotStream titleStream(view.titleTextEdit());
    titleStream << PlotStream::Clear() << PlotStream::Center() << PlotStream::Family("Arial") << PlotStream::Size(16) << title
                << PlotStream::EndP();
    PlotStream xLabelStream(view.xLabelTextEdit());
    xLabelStream << PlotStream::Clear() << PlotStream::Center() << PlotStream::Family("Arial") << PlotStream::Size(14) << x
                 << PlotStream::EndP();
    PlotStream yLabelStream(view.yLabelTextEdit());
    yLabelStream << PlotStream::Clear() << PlotStream::Center() << PlotStream::Family("Arial") << PlotStream::Size(14) << y
                 << PlotStream::EndP();
}

static void dots(PlotProfile& profile, const char* colour, int size = 3, bool filled = true) {
    PlotProfile::Properties prop;
    prop.symbolSize = size;
    if (filled) {
        prop.pen.setStyle(Qt::NoPen);
        prop.brush.setStyle(Qt::SolidPattern);
        prop.brush.setColor(colour);
    } else {
        prop.pen.setColor(colour);
        prop.pen.setWidth(1);
    }
    profile.setProperties(prop);
}

static void line(PlotFunction1D& curve, const char* colour, Qt::PenStyle dash = Qt::SolidLine, int width = 2) {
    PlotFunction1D::Properties prop;
    prop.pen.setColor(colour);
    prop.pen.setWidth(width);
    prop.pen.setStyle(dash);
    curve.setProperties(prop);
}

// A curve through data points: straight pieces from point to point
struct DataLine {
    Genfun::InterpolatingFunction function{Genfun::LINEAR};
    std::unique_ptr<PlotFunction1D> plot;
    void finish(double from, double to, const char* colour, Qt::PenStyle dash = Qt::SolidLine, int width = 2) {
        plot = std::make_unique<PlotFunction1D>(function, RealArg::Gt(from) && RealArg::Lt(to));
        line(*plot, colour, dash, width);
    }
};

// g(r) of a run in wider bins: `merge` of the 0.002 bins together
static void readRdf(const std::string& path, int merge, std::vector<double>& r, std::vector<double>& g) {
    Columns c = readColumns(path);
    r.clear();
    g.clear();
    for (size_t i = 0; i + merge <= c[0].size(); i += merge) {
        double sumR = 0, sumG = 0, weight = 0;
        for (int k = 0; k < merge; ++k) {
            double w = c[0][i + k] * c[0][i + k];   // the shell volume grows as r^2
            sumR += c[0][i + k] / merge;
            sumG += w * c[1][i + k];
            weight += w;
        }
        r.push_back(sumR);
        g.push_back(sumG / weight);
    }
}

// "value +- error" for LaTeX, with enough decimals to show the error
static std::string pm(double value, double error, int decimals) {
    char text[100];
    if (!(error > 0)) {
        std::snprintf(text, sizeof text, "$%.*f$", decimals, value);
        return text;
    }
    decimals = std::clamp(std::max(decimals, int(std::ceil(-std::log10(error)))), 0, 6);
    if (error < 0.5 * std::pow(10.0, -decimals)) std::snprintf(text, sizeof text, "$%.*f$", decimals, value);
    else std::snprintf(text, sizeof text, "$%.*f \\pm %.*f$", decimals, value, decimals, error);
    return text;
}

// 1.7e-04 as 1.7 x 10^-4 for LaTeX
static std::string sci(double value, bool sign = false) {
    if (value == 0) return "$0$";
    int exponent = int(std::floor(std::log10(std::fabs(value))));
    char text[100];
    std::snprintf(text, sizeof text, sign ? "$%+.1f\\times10^{%d}$" : "$%.1f\\times10^{%d}$", value / std::pow(10.0, exponent), exponent);
    return text;
}

// The production part of a series, cut into blocks; x and y are the means of
// two columns over each block.  This calms a curve that is drawn against a
// quantity which itself changes during the run.
static void blocks(const Columns& c, int xColumn, int yColumn, int count, std::vector<double>& x, std::vector<double>& y) {
    std::vector<size_t> rows;
    for (size_t i = 0; i < c[0].size(); ++i)
        if (c[2][i] > 0) rows.push_back(i);
    x.clear();
    y.clear();
    const size_t length = std::max<size_t>(1, rows.size() / count);
    for (size_t from = 0; from + length <= rows.size(); from += length) {
        double sx = 0, sy = 0;
        for (size_t k = from; k < from + length; ++k) {
            sx += c[xColumn][rows[k]];
            sy += c[yColumn][rows[k]];
        }
        x.push_back(sx / length);
        y.push_back(sy / length);
    }
}

static const char* STATES[3] = {"gas", "liquid", "solid"};
static const char* COLOURS[3] = {"darkorange", "blue", "darkgreen"};

int main(int argc, char** argv) {
    // pictures only: no screen is needed, and twice the pixels make them sharp in print
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", "2");
    QApplication app(argc, argv);
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    app.setStyle("Fusion");
    app.setPalette(app.style()->standardPalette());
    if (argc != 4 && argc != 5) {
        std::printf("usage: makeplots results/production results/timestep report [results/processes]\n");
        return 1;
    }
    const std::string production = argv[1], timestep = argv[2], report = argv[3], figures = report + "/figures/";

    try {
        std::map<std::string, Result> results = readSummary(production + "/summary.csv");
        auto series = [&](const std::string& run) { return readColumns(production + "/" + run + "/series.dat"); };
        // columns of series.dat
        enum { STEP, TIME, PRODUCTION, T, KINETIC, PHI, TOTAL, U, P_MODEL, P, ACCEPTED, STEP_SIZE };

        // --- 1. MD, liquid: the temperature while warming up and after
        {
            Columns c = series("liquid-md");
            const Result& r = results.at("liquid-md");
            PlotView view(PRectF(0.0, 240.0, 0.60, 0.90));
            PlotProfile warm, measured;
            dots(warm, "gray");
            dots(measured, "blue");
            for (size_t i = 0; i < c[TIME].size() && c[TIME][i] <= 240.0; i += 4)
                (c[PRODUCTION][i] > 0 ? measured : warm).addPoint(c[TIME][i], c[T][i]);
            PlotFunction1D wanted = Genfun::FixedConstant(r.setT);
            line(wanted, "red", Qt::DashLine);
            view.add(&warm);
            view.add(&measured);
            view.add(&wanted);
            PlotKey key(120.0, 0.89);
            key.add(&warm, "warm-up, velocities rescaled");
            key.add(&measured, "production, constant energy");
            key.add(&wanted, "wanted T* = 0.751");
            view.add(&key);
            labels(view, "Molecular dynamics of the liquid: temperature", "t (t0 = 2.15 ps)", "T*");
            save(view, figures + "md_temperature.png");
        }

        // --- 2. MD: the total energy in production, three states
        {
            PlotView view(PRectF(0.0, 800.0, -6.0, 6.0));
            PlotProfile profile[3];
            PlotKey key(380.0, 5.7);
            for (int s : {1, 2, 0}) {   // the gas last: its points are the smallest cloud
                Columns c = series(std::string(STATES[s]) + "-md");
                double mean = 0, start = -1;
                size_t count = 0;
                for (size_t i = 0; i < c[TIME].size(); ++i)
                    if (c[PRODUCTION][i] > 0) {
                        mean += c[TOTAL][i];
                        ++count;
                    }
                mean /= count;
                dots(profile[s], COLOURS[s], 2);
                for (size_t i = 0; i < c[TIME].size(); i += 6) {
                    if (c[PRODUCTION][i] <= 0) continue;
                    if (start < 0) start = c[TIME][i];
                    if (c[TIME][i] - start > 800.0) break;
                    profile[s].addPoint(c[TIME][i] - start, 1e4 * (c[TOTAL][i] - mean));
                }
                view.add(&profile[s]);
            }
            for (int s = 0; s < 3; ++s) key.add(&profile[s], STATES[s]);
            view.add(&key);
            labels(view, "Molecular dynamics: total energy per atom", "time in production (t0)", "E/N - mean (0.0001 epsilon)");
            save(view, figures + "md_energy.png");
        }

        // --- 3. MC, liquid: the potential energy sweep by sweep (burn-in)
        {
            Columns c = series("liquid-mc");
            PlotView view(PRectF(0.0, 12000.0, -6.6, -5.0));
            PlotProfile warm, measured;
            dots(warm, "gray", 2);
            dots(measured, "blue", 2);
            for (size_t i = 0; i < c[STEP].size() && c[STEP][i] <= 12000; i += 6)
                (c[PRODUCTION][i] > 0 ? measured : warm).addPoint(c[STEP][i], c[PHI][i]);
            view.add(&warm);
            view.add(&measured);
            PlotKey key(5500.0, -5.05);
            key.add(&warm, "warm-up: step size tuned");
            key.add(&measured, "production");
            view.add(&key);
            labels(view, "Monte Carlo of the liquid: potential energy per atom", "sweeps", "");
            save(view, figures + "mc_series.png");
        }

        // --- 4. MC: autocorrelation of the potential energy
        {
            PlotView view(PRectF(0.0, 300.0, -0.1, 1.0));
            DataLine curve[3];
            PlotKey key(150.0, 0.97);
            for (int s = 0; s < 3; ++s) {
                std::string run = std::string(STATES[s]) + "-mc";
                Columns c = readColumns(production + "/" + run + "/autocorrelation.dat");
                for (size_t i = 0; i < c[0].size() && c[0][i] <= 302; ++i) curve[s].function.addPoint(c[0][i], c[1][i]);
                curve[s].finish(0.0, 300.0, COLOURS[s]);
                view.add(curve[s].plot.get());
                char text[80];
                std::snprintf(text, sizeof text, "%s, tau = %.1f sweeps", STATES[s], results.at(run).tau);
                key.add(curve[s].plot.get(), text);
            }
            view.add(&key);
            labels(view, "Monte Carlo: autocorrelation of the potential energy", "lag (sweeps)", "C");
            save(view, figures + "mc_autocorrelation.png");
        }

        // --- 5. g(r) of the three states: MD as a line, MC as points on top
        {
            PlotView view(PRectF(0.0, 5.0, 0.0, 5.5));
            DataLine md[3];
            PlotProfile mc[3];
            PlotKey key(2.9, 5.4);
            for (int s = 0; s < 3; ++s) {
                std::vector<double> r, g;
                int merge = s == 0 ? 20 : 5;
                readRdf(production + "/" + STATES[s] + "-md/rdf.dat", merge, r, g);
                for (size_t i = 0; i < r.size(); ++i) md[s].function.addPoint(r[i], g[i]);
                md[s].finish(r.front(), r.back(), COLOURS[s]);
                readRdf(production + "/" + STATES[s] + "-mc/rdf.dat", merge, r, g);
                dots(mc[s], "black", 3);
                for (size_t i = 0; i < r.size(); i += (s == 0 ? 1 : 3)) mc[s].addPoint(r[i], g[i]);
                view.add(md[s].plot.get());
                view.add(&mc[s]);
                key.add(md[s].plot.get(), std::string(STATES[s]) + ", MD");
            }
            key.add(&mc[0], "MC, all three");
            view.add(&key);
            labels(view, "Pair correlation function", "r (sigma)", "g(r)");
            save(view, figures + "rdf.png");
        }

        // --- 6. the gas against exp(-u/T), which is g(r) when the density goes to zero
        {
            const double temperature = results.at("gas-mc").setT;
            PlotView view(PRectF(0.8, 3.0, 0.0, 3.6));
            std::vector<double> r, g;
            PlotProfile md, mc;
            dots(md, "darkorange", 5, false);
            dots(mc, "black", 3);
            readRdf(production + "/gas-md/rdf.dat", 10, r, g);
            for (size_t i = 0; i < r.size(); ++i) md.addPoint(r[i], g[i]);
            readRdf(production + "/gas-mc/rdf.dat", 10, r, g);
            for (size_t i = 0; i < r.size(); ++i) mc.addPoint(r[i], g[i]);
            DataLine boltzmann;
            for (double x = 0.8; x <= 3.0001; x += 0.005) {
                double u = 4 * (std::pow(x, -12) - std::pow(x, -6));
                boltzmann.function.addPoint(x, std::exp(-u / temperature));
            }
            boltzmann.finish(0.8, 3.0, "red", Qt::SolidLine, 1);
            view.add(boltzmann.plot.get());
            view.add(&md);
            view.add(&mc);
            PlotKey key(1.7, 3.5);
            key.add(&md, "gas, MD");
            key.add(&mc, "gas, MC");
            key.add(boltzmann.plot.get(), "exp(-u(r) / T)");
            view.add(&key);
            labels(view, "Pair correlation function of the gas", "r (sigma)", "g(r)");
            save(view, figures + "rdf_gas.png");
        }

        // --- 7. the time step: MD brought to the wanted temperature with C_V
        //        and dP/dT of the Monte Carlo run, against the Monte Carlo value
        std::map<std::string, Result> steps = readSummary(timestep + "/summary.csv");
        {
            const Result& mc = steps.at("mc");
            PlotView view(PRectF(0.0, 0.006, mc.U - 0.006, mc.U + 0.006));
            PlotProfile md;
            PlotProfile::Properties prop;
            prop.pen.setColor("blue");
            prop.pen.setWidth(2);
            prop.brush.setStyle(Qt::SolidPattern);
            prop.brush.setColor("blue");
            prop.symbolSize = 8;
            prop.errorBarSize = 8;
            md.setProperties(prop);
            for (const auto& entry : steps) {
                const Result& r = entry.second;
                if (r.method != "MD") continue;
                double corrected = r.U + mc.Cv * (r.setT - r.T), error = mc.Cv * r.dT;
                md.addPoint(QPointF(r.stepSize, corrected), error, error);
            }
            PlotFunction1D centre = Genfun::FixedConstant(mc.U), upper = Genfun::FixedConstant(mc.U + mc.dU),
                           lower = Genfun::FixedConstant(mc.U - mc.dU);
            line(centre, "red");
            line(upper, "red", Qt::DashLine, 1);
            line(lower, "red", Qt::DashLine, 1);
            view.add(&centre);
            view.add(&upper);
            view.add(&lower);
            view.add(&md);
            PlotKey key(0.0026, mc.U + 0.0057);
            key.add(&md, "molecular dynamics");
            key.add(&centre, "Monte Carlo, with its error");
            view.add(&key);
            labels(view, "Liquid: U/N at T* = 0.751 against the time step", "time step (t0)", "");
            save(view, figures + "timestep.png");
        }

        // --- tables for the report
        {
            // every run: what was measured.  The MD energy has no error of its
            // own (it is conserved); its uncertainty sits in the temperature.
            std::ofstream out(report + "/table_results.tex");
            out << "% written by makeplots from " << production << "/summary.csv\n";
            char text[400];
            for (const char* state : STATES) {
                const bool gas = std::string(state) == "gas";
                for (const char* method : {"md", "mc"}) {
                    const Result& r = results.at(std::string(state) + "-" + method);
                    const bool md = std::string(method) == "md";
                    char temperature[40];
                    if (r.dT > 0) std::snprintf(temperature, sizeof temperature, "%.4f(%.0f)", r.T, 1e4 * r.dT);
                    else std::snprintf(temperature, sizeof temperature, "%.4f", r.T);
                    std::snprintf(text, sizeof text, "%s & %s & %s & %s & %s & %s & $%.*f$ & $%.*f$ \\\\\n", md ? state : "", md ? "MD" : "MC",
                                  temperature, pm(r.U, md ? 0.0 : r.dU, 4).c_str(), pm(r.P, r.dP, gas ? 5 : 4).c_str(),
                                  pm(r.Cv, r.dCv, 2).c_str(), 4, r.Urdf, gas ? 5 : 4, r.Prdf);
                    out << text;
                }
                if (std::string(state) != "solid") out << "\\hline\n";
            }
        }
        {
            // MD brought to the wanted temperature with C_V and dP/dT of the
            // Monte Carlo run, next to Monte Carlo
            std::ofstream out(report + "/table_compare.tex");
            out << "% written by makeplots from " << production << "/summary.csv\n";
            char text[500];
            for (const char* state : STATES) {
                const bool gas = std::string(state) == "gas";
                const Result &md = results.at(std::string(state) + "-md"), &mc = results.at(std::string(state) + "-mc");
                double shift = md.setT - md.T;
                double U = md.U + mc.Cv * shift, dU = mc.Cv * md.dT;
                double P = md.P + mc.slope * shift, dP = std::sqrt(md.dP * md.dP + std::pow(mc.slope * md.dT, 2));
                std::snprintf(text, sizeof text, "%s & %s & %s & $%+.4f$ & %s & %s & $%+.*f$ \\\\\n", state, pm(U, dU, 4).c_str(),
                              pm(mc.U, mc.dU, 4).c_str(), U - mc.U, pm(P, dP, gas ? 5 : 4).c_str(), pm(mc.P, mc.dP, gas ? 5 : 4).c_str(),
                              gas ? 6 : 4, P - mc.P);
                out << text;
            }
        }
        {
            // the Monte Carlo results in the units of the laboratory
            std::ofstream out(report + "/table_argon.tex");
            out << "% written by makeplots from " << production << "/summary.csv (Monte Carlo runs)\n";
            char text[400];
            for (const char* state : STATES) {
                const Result& mc = results.at(std::string(state) + "-mc");
                std::snprintf(text, sizeof text, "%s & %.1f & %s & %s & %s \\\\\n", state, Units::kelvin(mc.T),
                              pm(Units::kJPerMol(mc.U), Units::kJPerMol(mc.dU), 3).c_str(),
                              pm(Units::bar(mc.P), Units::bar(mc.dP), 1).c_str(),
                              pm(mc.Cv * Units::HEAT_CAPACITY_J_PER_MOL_K, mc.dCv * Units::HEAT_CAPACITY_J_PER_MOL_K, 1).c_str());
                out << text;
            }
        }
        {
            std::ofstream out(report + "/table_timestep.tex");
            out << "% written by makeplots from " << timestep << "/summary.csv\n";
            const Result& mc = steps.at("mc");
            char text[400];
            std::vector<Result> md;
            for (const auto& entry : steps)
                if (entry.second.method == "MD") md.push_back(entry.second);
            std::sort(md.begin(), md.end(), [](const Result& a, const Result& b) { return a.stepSize > b.stepSize; });
            for (const Result& r : md) {
                double shift = r.setT - r.T;
                std::snprintf(text, sizeof text, "%.3f & %.4f(%.0f) & %s & %s & %s & %s \\\\\n", r.stepSize, r.T, 1e4 * r.dT,
                              sci(r.scatter).c_str(), sci(r.drift, true).c_str(), pm(r.U + mc.Cv * shift, mc.Cv * r.dT, 4).c_str(),
                              pm(r.P + mc.slope * shift, std::sqrt(r.dP * r.dP + std::pow(mc.slope * r.dT, 2)), 4).c_str());
                out << text;
            }
            std::snprintf(text, sizeof text, "\\hline\nMonte Carlo & %.4f & & & %s & %s \\\\\n", mc.setT, pm(mc.U, mc.dU, 4).c_str(),
                          pm(mc.P, mc.dP, 4).c_str());
            out << text;
        }
        // --- the processes: systems taken across the phase boundaries
        if (argc == 5) {
            const std::string processes = argv[4];
            auto path = [&](const std::string& run) { return readColumns(processes + "/" + run + "/series.dat"); };
            enum { T = 3, PHI = 5, PRESSURE = 9, DENSITY = 12, ORDER = 14 };
            std::vector<double> x, y;
            auto points = [&](PlotProfile& profile, const Columns& c, int xColumn, int yColumn, const char* colour) {
                blocks(c, xColumn, yColumn, 150, x, y);
                dots(profile, colour, 4);
                for (size_t i = 0; i < x.size(); ++i) profile.addPoint(x[i], y[i]);
            };

            // melting and freezing: the energy, and the order of the crystal
            {
                Columns melt = path("melt"), freeze = path("freeze");
                PlotView view(PRectF(0.5, 2.1, -7.0, -4.2));
                PlotProfile heating, cooling;
                points(heating, melt, T, PHI, "red");
                points(cooling, freeze, T, PHI, "blue");
                view.add(&cooling);
                view.add(&heating);
                PlotKey key(0.6, -4.3);
                key.add(&heating, "heating the crystal");
                key.add(&cooling, "cooling the melt");
                view.add(&key);
                labels(view, "Solid and liquid at rho* = 0.98: energy per atom", "T*", "");
                save(view, figures + "process_melting.png");
            }
            {
                Columns melt = path("melt"), freeze = path("freeze");
                PlotView view(PRectF(0.5, 2.1, 0.0, 1.0));
                PlotProfile heating, cooling;
                points(heating, melt, T, ORDER, "red");
                points(cooling, freeze, T, ORDER, "blue");
                view.add(&cooling);
                view.add(&heating);
                PlotKey key(1.2, 0.97);
                key.add(&heating, "heating the crystal");
                key.add(&cooling, "cooling the melt");
                view.add(&key);
                labels(view, "Solid and liquid at rho* = 0.98: bond order", "T*", "");
                save(view, figures + "process_order.png");
            }
            // condensing and evaporating
            {
                Columns condense = path("condense"), evaporate = path("evaporate");
                PlotView view(PRectF(0.6, 1.7, -4.4, -1.6));
                PlotProfile cooling, heating;
                points(cooling, condense, T, PHI, "blue");
                points(heating, evaporate, T, PHI, "red");
                view.add(&cooling);
                view.add(&heating);
                PlotKey key(0.7, -1.7);
                key.add(&cooling, "cooling the fluid");
                key.add(&heating, "heating the drops");
                view.add(&key);
                labels(view, "Liquid and gas at rho* = 0.30: energy per atom", "T*", "");
                save(view, figures + "process_condensing.png");
            }
            // the isotherm, with the densities of the gas and the liquid that coexist
            {
                Columns compress = path("compress");
                const double gas = PhaseDiagram::gasDensity(1.0), liquid = PhaseDiagram::liquidDensity(1.0);
                PlotView view(PRectF(0.0, 0.85, -0.4, 1.2));
                PlotProfile pressure, left, right;
                points(pressure, compress, DENSITY, PRESSURE, "blue");
                dots(left, "gray", 2);
                dots(right, "gray", 2);
                for (double v = -0.4; v <= 1.2; v += 0.02) {
                    left.addPoint(gas, v);
                    right.addPoint(liquid, v);
                }
                PlotFunction1D saturation = Genfun::FixedConstant(0.02495);
                line(saturation, "red", Qt::DashLine, 1);
                view.add(&left);
                view.add(&right);
                view.add(&saturation);
                view.add(&pressure);
                PlotKey key(0.08, 1.15);
                key.add(&pressure, "the run, compressed at T* = 1.0");
                key.add(&saturation, "pressure at which gas and liquid coexist");
                key.add(&left, "densities of that gas and that liquid");
                view.add(&key);
                labels(view, "Gas into liquid at T* = 1.0: pressure", "rho*", "");
                save(view, figures + "process_isotherm.png");
            }
            // the phase diagram with the five paths
            {
                PhaseDiagramWidget diagram;
                diagram.resize(900, 640);
                const char* names[5] = {"melt", "freeze", "condense", "evaporate", "compress"};
                const QColor colours[5] = {Theme::AMBER, Theme::CYAN, Theme::GREEN, Theme::PINK, Theme::PURPLE};
                std::vector<PhaseDiagramWidget::Track> tracks;
                for (int k = 0; k < 5; ++k) {
                    Columns c = path(names[k]);
                    blocks(c, DENSITY, T, 80, x, y);
                    PhaseDiagramWidget::Track track{names[k], colours[k], {}, true};
                    for (size_t i = 0; i < x.size(); ++i) track.path.push_back(QPointF(x[i], y[i]));
                    // the two that go back the same way are drawn a little to the side
                    if (k == 1 || k == 3)
                        for (QPointF& point : track.path) point.rx() += 0.012;
                    tracks.push_back(track);
                }
                diagram.setTracks(tracks);
                save(diagram, figures + "phase_diagram.png");
            }
        }
        std::printf("wrote the figures to %s and the tables to %s\n", figures.c_str(), report.c_str());
    } catch (const std::exception& e) {
        std::printf("makeplots: %s\n", e.what());
        return 1;
    }
    return 0;
}

#include "RunDialog.h"
#include "Units.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <exception>

namespace {

QDoubleSpinBox* real(double lowest, double highest, int decimals, double step) {
    QDoubleSpinBox* box = new QDoubleSpinBox;
    box->setRange(lowest, highest);
    box->setDecimals(decimals);
    box->setSingleStep(step);
    return box;
}

QSpinBox* whole(int lowest, int highest, int step) {
    QSpinBox* box = new QSpinBox;
    box->setRange(lowest, highest);
    box->setSingleStep(step);
    box->setGroupSeparatorShown(true);
    return box;
}

}   // namespace

RunDialog::RunDialog(const std::vector<std::string>& methods, QWidget* parent) : QDialog(parent) {
    setWindowTitle("New run");

    _name = new QLineEdit;
    _state = new QComboBox;
    for (const StatePoint& p : STATE_POINTS)
        _state->addItem(QString("%1  (%2 K, %3 MPa)").arg(p.name).arg(p.kelvin).arg(0.1 * p.bar), QString(p.name));
    _state->addItem("other", QString());
    _method = new QComboBox;
    for (const std::string& m : methods) _method->addItem(QString::fromStdString(m));
    _temperature = real(0.001, 100.0, 4, 0.01);
    _density = real(0.0001, 2.0, 4, 0.01);
    _atoms = new QComboBox;
    for (unsigned int cells = 2; cells <= 8; ++cells) _atoms->addItem(QString::number(4 * cells * cells * cells), cells);
    _cutoff = real(1.0, 10.0, 2, 0.5);
    _start = new QComboBox;
    _start->addItem("fcc lattice", QString("fcc"));
    _start->addItem("random", QString("random"));
    _seed = whole(0, 1000000, 1);
    _warmup = whole(0, 2000000000, 1000);
    _production = whole(1, 2000000000, 10000);
    _sample = whole(1, 1000000, 1);
    _rdf = whole(1, 1000000, 10);
    _timeStep = real(0.0001, 0.05, 4, 0.001);
    _rescale = whole(1, 1000000, 100);
    _displacement = real(0.001, 100.0, 3, 0.01);
    _endTemperature = real(0.0, 100.0, 4, 0.05);
    _endTemperature->setSpecialValueText("stays");
    _endDensity = real(0.0, 2.0, 4, 0.05);
    _endDensity->setSpecialValueText("stays");
    _frames = whole(0, 100000, 50);
    _frames->setSpecialValueText("none");
    _info = new QLabel;
    _problem = new QLabel;
    _problem->setStyleSheet("color: #b00020;");
    _problem->setWordWrap(true);

    QFormLayout* form = new QFormLayout;
    form->addRow("Name", _name);
    form->addRow("State point", _state);
    form->addRow("Method", _method);
    form->addRow("Temperature T*", _temperature);
    form->addRow("Density rho*", _density);
    form->addRow("Atoms", _atoms);
    form->addRow("Cutoff (sigma)", _cutoff);
    form->addRow("Start", _start);
    form->addRow("Seed", _seed);
    form->addRow("Warm-up steps", _warmup);
    form->addRow("Production steps", _production);
    form->addRow("Sample every", _sample);
    form->addRow("Add to g(r) every", _rdf);
    form->addRow("MD: time step (t0)", _timeStep);
    form->addRow("MD: first rescaling after", _rescale);
    form->addRow("MC: displacement (sigma)", _displacement);
    form->addRow("Process: end at T*", _endTemperature);
    form->addRow("Process: end at rho*", _endDensity);
    form->addRow("Process: frames to record", _frames);

    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &RunDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &RunDialog::reject);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(_info);
    layout->addWidget(_problem);
    layout->addWidget(buttons);

    connect(_state, &QComboBox::activated, this, &RunDialog::presetChosen);
    connect(_method, &QComboBox::activated, this, &RunDialog::presetChosen);
    connect(_temperature, &QDoubleSpinBox::valueChanged, this, &RunDialog::describe);
    connect(_density, &QDoubleSpinBox::valueChanged, this, &RunDialog::describe);
    connect(_atoms, &QComboBox::currentIndexChanged, this, &RunDialog::describe);
    connect(_cutoff, &QDoubleSpinBox::valueChanged, this, &RunDialog::describe);
    connect(_method, &QComboBox::currentIndexChanged, this, &RunDialog::describe);

    choose("liquid", methods.empty() ? "MD" : methods.front());
}

void RunDialog::choose(const std::string& state, const std::string& method) {
    int index = _state->findData(QString::fromStdString(state));
    if (index >= 0) _state->setCurrentIndex(index);
    index = _method->findText(QString::fromStdString(method));
    if (index >= 0) _method->setCurrentIndex(index);
    presetChosen();
}

// A state point or a method was picked: load the preset for the pair
void RunDialog::presetChosen() {
    std::string state = _state->currentData().toString().toStdString();
    std::string method = _method->currentText().toStdString();
    if (state.empty()) {   // "other": keep the numbers, only the method changes
        describe();
        return;
    }
    RunConfig c = preset(state, method == "MC" ? "MC" : "MD");
    c.method = method;
    c.name = state + "-" + method;
    std::transform(c.name.begin(), c.name.end(), c.name.begin(), [](unsigned char ch) { return std::tolower(ch); });
    int atoms = _atoms->currentIndex();   // the number of atoms is the user's choice
    setConfig(c);
    if (atoms >= 0 && isVisible()) _atoms->setCurrentIndex(atoms);
}

void RunDialog::setConfig(const RunConfig& c) {
    _hidden = c;
    _name->setText(QString::fromStdString(c.name));
    int index = _method->findText(QString::fromStdString(c.method));
    if (index >= 0) _method->setCurrentIndex(index);
    index = _state->count() - 1;   // "other" unless the numbers are a state point
    for (int i = 0; i < 3; ++i)
        if (std::fabs(c.temperature - STATE_POINTS[i].temperature) < 1e-9 && std::fabs(c.density - STATE_POINTS[i].density) < 1e-9)
            index = i;
    _state->setCurrentIndex(index);
    _temperature->setValue(c.temperature);
    _density->setValue(c.density);
    _atoms->setCurrentIndex(std::clamp(int(c.cells) - 2, 0, _atoms->count() - 1));
    _cutoff->setValue(c.cutoff);
    _start->setCurrentIndex(c.start == "random" ? 1 : 0);
    _seed->setValue(int(c.seed));
    _warmup->setValue(int(c.warmup));
    _production->setValue(int(c.production));
    _sample->setValue(int(c.sampleEvery));
    _rdf->setValue(int(c.rdfEvery));
    _timeStep->setValue(c.timeStep);
    _rescale->setValue(int(c.rescaleEvery));
    _displacement->setValue(c.displacement);
    _endTemperature->setValue(c.endTemperature);
    _endDensity->setValue(c.endDensity);
    _frames->setValue(int(c.frames));
    describe();
}

RunConfig RunDialog::config() const {
    RunConfig c = _hidden;
    c.name = _name->text().trimmed().toStdString();
    c.method = _method->currentText().toStdString();
    c.temperature = _temperature->value();
    c.density = _density->value();
    c.cells = _atoms->currentData().toUInt();
    c.cutoff = _cutoff->value();
    c.start = _start->currentData().toString().toStdString();
    c.seed = static_cast<unsigned int>(_seed->value());
    c.warmup = static_cast<unsigned long>(_warmup->value());
    c.production = static_cast<unsigned long>(_production->value());
    c.sampleEvery = static_cast<unsigned int>(_sample->value());
    c.rdfEvery = static_cast<unsigned int>(_rdf->value());
    c.timeStep = _timeStep->value();
    c.rescaleEvery = static_cast<unsigned int>(_rescale->value());
    c.displacement = _displacement->value();
    c.endTemperature = _endTemperature->value();
    c.endDensity = _endDensity->value();
    c.frames = static_cast<unsigned int>(_frames->value());
    return c;
}

// The line under the form: the same numbers in ordinary units
void RunDialog::describe() {
    RunConfig c = config();
    double length = std::cbrt(c.particles() / c.density);
    double cutoff = std::min(c.cutoff, 0.5 * length);
    QString text = QString("T = %1 K,  box %2 sigma = %3 A,  cutoff %4 sigma")
                       .arg(Units::kelvin(c.temperature), 0, 'f', 1)
                       .arg(length, 0, 'f', 2)
                       .arg(length * Units::SIGMA_ANGSTROM, 0, 'f', 1)
                       .arg(cutoff, 0, 'f', 2);
    if (c.method == "MD") text += QString(",  %1 ps").arg(Units::picoseconds(c.steps() * c.timeStep), 0, 'f', 0);
    _info->setText(text);
    const bool md = c.method != "MC", mc = c.method != "MD";
    _timeStep->setEnabled(md);
    _rescale->setEnabled(md);
    _displacement->setEnabled(mc);
    _problem->clear();
}

void RunDialog::accept() {
    try {
        config().validate();
    } catch (const std::exception& e) {
        _problem->setText(e.what());
        return;
    }
    QDialog::accept();
}

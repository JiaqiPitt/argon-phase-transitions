// The configuration tool: a dialog that fills in a RunConfig.
//
// Choosing a state point or a method loads the preset for that pair, and
// every value can then be changed.  The last three rows turn the run into a
// process: a temperature or a density to end at, and how many frames to
// record on the way.  The dialog only closes with OK if RunConfig::validate()
// accepts the values.
#ifndef RUNDIALOG_H
#define RUNDIALOG_H
#include "RunConfig.h"
#include <QDialog>
#include <string>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class RunDialog : public QDialog {
    Q_OBJECT

public:
    // methods: the names the factory knows ("MD", "MC", ...)
    explicit RunDialog(const std::vector<std::string>& methods, QWidget* parent = nullptr);

    RunConfig config() const;
    void setConfig(const RunConfig& config);

    // Choose a state point ("gas", "liquid", "solid") and a method, as the
    // two boxes at the top do
    void choose(const std::string& state, const std::string& method);

public slots:
    void accept() override;

private slots:
    void presetChosen();
    void describe();

private:
    QLineEdit* _name;
    QComboBox* _state;
    QComboBox* _method;
    QDoubleSpinBox* _temperature;
    QDoubleSpinBox* _density;
    QComboBox* _atoms;
    QDoubleSpinBox* _cutoff;
    QComboBox* _start;
    QSpinBox* _seed;
    QSpinBox* _warmup;
    QSpinBox* _production;
    QSpinBox* _sample;
    QSpinBox* _rdf;
    QDoubleSpinBox* _timeStep;
    QSpinBox* _rescale;
    QDoubleSpinBox* _displacement;
    QDoubleSpinBox* _endTemperature;
    QDoubleSpinBox* _endDensity;
    QSpinBox* _frames;
    QLabel* _info;
    QLabel* _problem;
    RunConfig _hidden;      // the values the dialog does not show
};

#endif

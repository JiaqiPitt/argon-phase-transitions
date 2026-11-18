// A Qat PlotView in a pane of any size.
//
// PlotView keeps a margin of a hundred pixels round the plot and sets its type
// for a window of 700 x 500 or more, so a small one is mostly margin.  The
// pane lets the view lay itself out for a window a good twice its size and
// shows it that much smaller, margins, type and all.  Everything else is the
// PlotView's own: view() hands it out, plotables are added to it as usual.
//
// A paper pane looks the way Qat plots look.  A dark pane is for the stage:
// it numbers its axes itself, through Qat's CustomRangeDivider, so that the
// numbers are light, and puts a PlotBackdrop behind the curves.
#ifndef PLOTPANE_H
#define PLOTPANE_H
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <string>
#include <memory>
#include <utility>
#include <vector>

class CustomRangeDivider;
class Plotable;
class PlotView;
struct PlotBackdrop;

class PlotPane : public QWidget {
    Q_OBJECT

public:
    enum class Look { PAPER, DARK };

    explicit PlotPane(Look look = Look::PAPER, QWidget* parent = nullptr);
    ~PlotPane() override;

    PlotView* view() { return _view; }

    // One pixel of the pane, in the pixels the view draws in.  Widths and
    // sizes given to plotables are multiplied by this, and so is type.
    static constexpr double UNIT = 2.25;
    // A font of so many points as seen in the pane
    static QFont font(double points, bool bold = false);
    // The typeface of all plots from now on (the default is for paper), and a factor on every size
    static void setFamily(const std::string& family, double scale = 1.0);

    void setTitle(const QString& title);
    // A title of words in colours, which is then the key to the curves
    void setTitle(const std::vector<std::pair<QString, QColor>>& words);
    void setLabels(const QString& xLabel, const QString& yLabel);
    // How long the title is, in pixels of the pane
    double titleWidth() const;

    // The axes.  True if they have changed, and then the view is drawn again.
    bool setRange(double xLow, double xHigh, double yLow, double yHigh);
    double xLow() const { return _x0; }
    double xHigh() const { return _x1; }
    double yLow() const { return _y0; }
    double yHigh() const { return _y1; }

    // Takes over a plotable and adds it to the view.  It lives as long as the pane.
    template <class P>
    P* keep(std::unique_ptr<P> plotable) {
        P* it = plotable.get();
        adopt(std::move(plotable));
        return it;
    }
    // Draws the view again, after plotables have been changed
    void redraw();

    // Between places in the pane and values on the axes
    QPointF toValue(const QPointF& place) const;
    QPointF toPlace(double x, double y) const;
    QRectF plotArea() const;

    // With picking on, a click or a drag inside the plot is reported.  Clicks
    // never reach the view: its control panel can ask for a logarithmic axis
    // over negative numbers, and PlotView answers that with an exception.
    // A right click offers to copy or save the picture.
    void setPicking(bool picking);

    QSize sizeHint() const override { return QSize(360, 300); }
    QSize minimumSizeHint() const override { return QSize(220, 170); }

    // Round numbers along an axis, and how to write them
    static std::vector<double> ticks(double low, double high, int about);
    static QString number(double value, double step);

signals:
    void pointed(double x, double y);

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void adopt(std::unique_ptr<Plotable> plotable);
    void numberAxes();
    void fitView();
    void offerMenu(const QPoint& where);

    Look _look;
    PlotView* _view;
    double _scale = 1.0 / UNIT;      // how the view is shown now; less in a very small pane
    double _x0 = 0, _x1 = 1, _y0 = 0, _y1 = 1;
    bool _picking = false;
    std::vector<std::unique_ptr<Plotable>> _plotables;
    std::unique_ptr<CustomRangeDivider> _xDivider, _yDivider;
    PlotBackdrop* _backdrop = nullptr;
    std::vector<std::pair<QString, QColor>> _title;
    int _titlePoints = 0;
    QString _xLabel, _yLabel;
};

#endif

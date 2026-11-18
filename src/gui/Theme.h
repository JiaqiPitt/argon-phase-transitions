// The look of the window: black, thin lines, small capitals for what a thing
// is and large light figures for what it reads, one colour for what matters at
// the moment.  The model is the flight display of a spacecraft: nothing on it
// that is not information.
#ifndef THEME_H
#define THEME_H
#include <QApplication>
#include <QColor>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFile>
#include <QDir>
#include <QCoreApplication>
#include <QFont>
#include <QPalette>
#include <QString>
#include <QStringList>
#include <QStyleFactory>

namespace Theme {

inline const QColor BACKGROUND(0, 0, 0);
inline const QColor PANEL(7, 9, 12);          // the inside of a plot
inline const QColor GRID(24, 28, 35);
inline const QColor FRAME(52, 58, 70);        // rules and outlines
inline const QColor TEXT(236, 239, 244);
inline const QColor FAINT(118, 126, 140);     // what a thing is called

inline const QColor ACCENT(0, 196, 255);      // where the system is, and what belongs to it
inline const QColor AMBER(255, 176, 64);      // a second voice: the other method, a warning
inline const QColor CYAN(0, 196, 255);
inline const QColor GREEN(120, 214, 150);
inline const QColor PINK(255, 110, 120);
inline const QColor PURPLE(190, 160, 255);
inline const QColor WHITE(250, 250, 250);

// the regions of the phase diagram: greys, denser for the denser phase, so that the lines and the path stand out
inline const QColor GAS(15, 16, 19);
inline const QColor LIQUID(30, 33, 39);
inline const QColor SOLID(50, 54, 63);
inline const QColor FLUID(21, 23, 27);
inline const QColor TWO_PHASES(5, 6, 8);

// Three typefaces, each with its job, as on the site this look is taken from:
//   labels in capitals   the fixed-width face of the system (Menlo on a Mac,
//                        DejaVu Sans Mono on most Linux systems)
//   large readings       Geist Pixel, figures built of squares
//   running text         Instrument Sans
// The last two are in the folder fonts/ of the project (Open Font License).
// Where they cannot be found, the fixed-width face does everything.
inline const char* const FAMILY = "Menlo";
inline QStringList families() {
    return {"Menlo", "DejaVu Sans Mono", "Liberation Mono", "Consolas", "monospace"};
}
inline QString& textFamily() {
    static QString family;
    return family;
}
inline QString& displayFamily() {
    static QString family;
    return family;
}

// Reads the two typefaces of the project.  Looked for beside the programs
// (bin/../fonts) and where the project was built from.
inline void loadFonts() {
    static bool done = false;
    if (done) return;
    done = true;
    QStringList places = {QCoreApplication::applicationDirPath() + "/../fonts", QCoreApplication::applicationDirPath() + "/fonts"};
#ifdef ARGON_FONT_DIR
    places << ARGON_FONT_DIR;
#endif
    auto read = [&](const char* file) {
        for (const QString& place : places) {
            const QString path = QDir(place).filePath(file);
            if (!QFile::exists(path)) continue;
            const int id = QFontDatabase::addApplicationFont(path);
            if (id >= 0 && !QFontDatabase::applicationFontFamilies(id).isEmpty()) return QFontDatabase::applicationFontFamilies(id).first();
        }
        return QString();
    };
    displayFamily() = read("GeistPixel-Square.ttf");
    textFamily() = read("InstrumentSans-Regular.ttf");
    read("InstrumentSans-Medium.ttf");
}

// The fixed-width face.  It runs wider than a proportional one of the same
// size, so every size asked for is set a little smaller.
inline QFont mono(double points, bool bold = false) {
    QFont f;
    f.setFamilies(families());
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(0.88 * points);
    f.setBold(bold);
    return f;
}

// Running text, and what stands in the controls
inline QFont font(double points, bool bold = false) {
    if (textFamily().isEmpty()) return mono(points, bold);
    QFont f(textFamily());
    f.setPointSizeF(points);
    if (bold) f.setWeight(QFont::Medium);
    return f;
}

// Capitals with air between them, for labels.  The text itself is put in
// capitals by whoever writes it.
inline QFont caps(double points) {
    QFont f = mono(1.1 * points);   // capitals this small need all the size they can get
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.07 * points);
    return f;
}

// Large figures, for readings
inline QFont figures(double points) {
    if (displayFamily().isEmpty()) return mono(points);
    QFont f(displayFamily());
    f.setPointSizeF(points);
    return f;
}

// The whole application in this look: palette and style sheet.  The programs
// with a window call it once; the ones that make pictures for paper do not.
inline void apply(QApplication& app) {
    loadFonts();
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, BACKGROUND);
    p.setColor(QPalette::WindowText, TEXT);
    p.setColor(QPalette::Base, PANEL);
    p.setColor(QPalette::AlternateBase, QColor(12, 14, 18));
    p.setColor(QPalette::Text, TEXT);
    p.setColor(QPalette::Button, BACKGROUND);
    p.setColor(QPalette::ButtonText, TEXT);
    p.setColor(QPalette::ToolTipBase, QColor(14, 16, 20));
    p.setColor(QPalette::ToolTipText, TEXT);
    p.setColor(QPalette::Highlight, QColor(42, 46, 54));
    p.setColor(QPalette::HighlightedText, WHITE);
    p.setColor(QPalette::PlaceholderText, FAINT);
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(70, 76, 88));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(70, 76, 88));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(70, 76, 88));
    app.setPalette(p);
    app.setFont(font(12));
    // tabs and the heads of tables are labels: the fixed-width face in capitals, as everywhere else.
    // (A font set on these widgets is overruled by the style sheet, so it is said here.)
    const QFont label = caps(9);
    const QString labels = QString("QTabBar::tab, QHeaderView::section { font-family: \"%1\"; font-size: %2pt; letter-spacing: %3px; }")
                               .arg(QFontInfo(label).family()).arg(label.pointSizeF(), 0, 'f', 1).arg(label.letterSpacing(), 0, 'f', 1);
    app.setStyleSheet(labels + R"(
        QWidget { background: #000000; color: #eceff4; }
        QLabel { background: transparent; color: #767e8c; }
        QLabel[role="caption"] { color: #4c5361; }
        QLabel[role="reading"] { color: #eceff4; }

        QPushButton { background: transparent; color: #eceff4; border: 1px solid #343a46; border-radius: 0;
                      padding: 5px 12px; min-height: 16px; }
        QPushButton:hover { border-color: #eceff4; }
        QPushButton:pressed { background: #eceff4; color: #000000; }
        QPushButton:checked { background: #eceff4; color: #000000; border-color: #eceff4; }
        QPushButton:disabled { color: #464c58; border-color: #1c2028; }
        QPushButton[kind="primary"] { background: #eceff4; color: #000000; border-color: #eceff4; }
        QPushButton[kind="primary"]:hover { background: #ffffff; border-color: #ffffff; }
        QPushButton[kind="process"] { border-color: #5a6170; }
        QPushButton[kind="process"]:hover { border-color: #eceff4; }

        QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit { background: transparent; color: #eceff4; border: 1px solid #343a46;
                                                         border-radius: 0; padding: 4px 8px; selection-background-color: #2a2e36; }
        QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover, QLineEdit:hover { border-color: #767e8c; }
        QComboBox::drop-down { border: none; width: 16px; }
        QComboBox QAbstractItemView { background: #07090c; color: #eceff4; border: 1px solid #343a46; selection-background-color: #2a2e36; }
        QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

        QCheckBox { background: transparent; color: #767e8c; spacing: 7px; }
        QCheckBox:checked { color: #eceff4; }
        QCheckBox::indicator { width: 11px; height: 11px; border: 1px solid #767e8c; background: transparent; }
        QCheckBox::indicator:checked { background: #eceff4; border-color: #eceff4; }
        QCheckBox:disabled { color: #464c58; }

        QSlider { background: transparent; }
        QSlider::groove:horizontal { height: 1px; background: #343a46; }
        QSlider::sub-page:horizontal { height: 1px; background: #eceff4; }
        QSlider::handle:horizontal { width: 3px; margin: -7px 0; background: #eceff4; }
        QSlider::handle:horizontal:disabled { background: #464c58; }
        QSlider::sub-page:horizontal:disabled { background: #343a46; }

        QTabWidget::pane { border: none; border-top: 1px solid #1c2028; }
        QTabBar { background: #000000; }
        QTabBar::tab { background: transparent; color: #767e8c; border: none; border-bottom: 1px solid transparent;
                       padding: 8px 18px; margin: 0; }
        QTabBar::tab:hover { color: #eceff4; }
        QTabBar::tab:selected { color: #eceff4; border-bottom: 1px solid #eceff4; }

        QToolBar { background: #000000; border: none; border-bottom: 1px solid #1c2028; spacing: 2px; padding: 3px 8px; }
        QToolBar::separator { background: #1c2028; width: 1px; margin: 5px 8px; }
        QToolButton { background: transparent; color: #eceff4; border: 1px solid transparent; padding: 4px 9px; }
        QToolButton:hover { border-color: #767e8c; }
        QToolButton:pressed { background: #eceff4; color: #000000; }

        QTableWidget, QTableView { background: #000000; alternate-background-color: #07090c; gridline-color: #14171c; border: none;
                                   selection-background-color: #22252b; selection-color: #ffffff; }
        QHeaderView::section { background: #000000; color: #767e8c; border: none; border-bottom: 1px solid #343a46; padding: 5px 6px; }
        QTableCornerButton::section { background: #000000; border: none; }
        QProgressBar { background: #0c0e12; border: none; text-align: center; color: transparent; max-height: 3px; }
        QProgressBar::chunk { background: #eceff4; }

        QStatusBar { background: #000000; color: #767e8c; border-top: 1px solid #1c2028; }
        QStatusBar::item { border: none; }
        QSplitter::handle { background: #14171c; }
        QScrollBar:horizontal { background: #000000; height: 8px; }
        QScrollBar:vertical { background: #000000; width: 8px; }
        QScrollBar::handle { background: #343a46; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QToolTip { background: #0e1014; color: #eceff4; border: 1px solid #343a46; padding: 5px; }
        QMenu { background: #07090c; color: #eceff4; border: 1px solid #343a46; }
        QMenu::item { padding: 6px 18px; }
        QMenu::item:selected { background: #eceff4; color: #000000; }
        QMenu::separator { height: 1px; background: #1c2028; margin: 4px 0; }
        QPushButton::menu-indicator, QToolButton::menu-indicator { image: none; width: 0; }
        QDialog { background: #000000; }
        QGroupBox { border: 1px solid #1c2028; margin-top: 12px; padding-top: 8px; color: #767e8c; }
    )");
}

}   // namespace Theme

#endif

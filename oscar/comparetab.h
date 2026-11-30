/* Compare tab: side-by-side comparison of two periods
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#ifndef COMPARETAB_H
#define COMPARETAB_H

#include <QWidget>
#include <QDate>
#include <QPointer>
#include "periodreport.h"

class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QScrollArea;
class NightChart;

//! Compares two date ranges of any length using per-night, hours-weighted figures.
//! The numbers are calculated on the device from data OSCAR has already imported.
//! Not medical advice.
class CompareTab : public QWidget
{
    Q_OBJECT
public:
    explicit CompareTab(QWidget *parent = nullptr);

    //! Called when the tab becomes visible. Recalculates if the data changed.
    void activate();
    //! Data was imported or the profile changed: recalculate next time the tab is shown.
    void markDirty();
    //! Profile closed: drop the report.
    void clear();
    //! Shows a fixed, fictional example report (used for screenshots and tests).
    void showExample(bool unequal = false);
    //! Export the current report as PDF (used by the main window's Print action).
    void exportPdf();

protected:
    void changeEvent(QEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *e) override;

private slots:
    void applyPreset(int index);
    void datesEdited();
    void runCompare();
    void swapPeriods();
    void exportHtml();
    void exportCsv();

private:
    void buildUi();
    void fitPage();
    void applyStyle();
    void setRange(QDateEdit *from, QDateEdit *to, const QDate &a, const QDate &b);
    void updateRangeHints();
    void renderReport();
    void clearResults();
    QWidget *summaryCard(const PeriodReport::PeriodSummary &s, bool isA);
    QWidget *headlineTile(const PeriodReport::MetricRow &m);
    QWidget *measuresCard();
    QWidget *observationsCard();
    QWidget *chartCard();
    void selectMetric(const QString &id);
    QString exportBaseName() const;
    QString exportPath(const QString &suffix, const QString &filter);
    void finishExport(const QString &path);
    bool isDark() const;

    QComboBox *m_preset = nullptr;
    QDateEdit *m_aFrom = nullptr, *m_aTo = nullptr, *m_bFrom = nullptr, *m_bTo = nullptr;
    QLabel *m_aHint = nullptr, *m_bHint = nullptr, *m_status = nullptr;
    QPushButton *m_compareBtn = nullptr, *m_swapBtn = nullptr;
    QToolButton *m_exportBtn = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_results = nullptr;
    QWidget *m_page = nullptr;
    QVBoxLayout *m_resultsLayout = nullptr;
    QComboBox *m_chartMetric = nullptr;
    QPointer<NightChart> m_chart;
    QList<QWidget *> m_rowWidgets;

    PeriodReport::Report m_report;
    bool m_haveReport = false;
    bool m_dirty = true;
    bool m_settingDates = false;
    bool m_styling = false;
    int m_styledDark = -1; // dark mode the style sheet was built for (-1 = none yet)
    QString m_selectedMetric = QStringLiteral("ahi");
    QVector<PeriodReport::SettingsChange> m_changes;
};

#endif // COMPARETAB_H

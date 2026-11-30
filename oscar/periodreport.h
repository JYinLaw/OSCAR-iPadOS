/* Period summary and comparison engine (used by the Compare tab)
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#ifndef PERIODREPORT_H
#define PERIODREPORT_H

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

class Profile;
class Day;

// On-device period summary and comparison for the Compare tab.
// Uses existing Day / Session summary APIs. Not medical advice.
namespace PeriodReport {

enum class BetterDir { LowerBetter, HigherBetter, Informative };

enum class Tone { Better, Worse, Neutral, Info, Missing };

struct NightMetrics {
    QDate date;
    bool hasCpap = false;
    bool hasOxi = false;
    double hours = 0;
    bool compliant = false;
    bool hasAhi = false, hasOa = false, hasCa = false, hasH = false, hasUa = false;
    bool hasRera = false, hasFl = false, hasCsr = false, hasPb = false;
    bool hasLeak = false, hasLargeLeak = false;
    bool hasPressure = false, hasEpap = false, hasIpap = false;
    bool hasRr = false, hasTv = false, hasMv = false;
    bool hasSpo2 = false, hasPulse = false, hasSpo2Below = false;
    double ahi = 0, oa = 0, ca = 0, h = 0, ua = 0, rera = 0, fl = 0;
    double csrPct = 0, pbPct = 0;
    double leakMed = 0, leak95 = 0, largeLeakPct = 0;
    double pMed = 0, p95 = 0, pMax = 0, epapMed = 0, ipapMed = 0;
    double rr = 0, tv = 0, mv = 0;
    double spo2Mean = 0, spo2Min = 0, spo2Below90Min = 0, pulseMean = 0;
    QString mode;
    QString pressureSettings;
    QString relief;
    QString machine; // brand + model only; never a serial number
};

struct PeriodSummary {
    QString label;
    QDate start;
    QDate end;
    int calendarNights = 0;
    int nightsWithData = 0;
    int compliantNights = 0;
    double coveragePct = 0;
    double totalHours = 0;
    double meanHours = 0;
    double compliancePct = 0;
    bool hasAhi = false, hasOa = false, hasCa = false, hasH = false, hasUa = false;
    bool hasRera = false, hasFl = false, hasCsr = false, hasPb = false;
    bool hasLeak = false, hasLargeLeak = false;
    bool hasPressure = false, hasEpap = false, hasIpap = false;
    bool hasRr = false, hasTv = false, hasMv = false;
    bool hasSpo2 = false, hasPulse = false, hasSpo2Below = false;
    double ahi = 0, oa = 0, ca = 0, h = 0, ua = 0, rera = 0, fl = 0;
    double csrPct = 0, pbPct = 0;
    double leakMed = 0, leak95 = 0, largeLeakPct = 0;
    double pMed = 0, p95 = 0, pMax = 0, epapMed = 0, ipapMed = 0;
    double rr = 0, tv = 0, mv = 0;
    double spo2Mean = 0, spo2Min = 0, spo2Below90Min = 0, pulseMean = 0;
    QVector<NightMetrics> nights; // includes placeholder nights with hasCpap=false for gaps
    QStringList machines;
    QStringList settingsNotes;
    QString typicalSettings;
    QString typicalMode;
};

struct MetricRow {
    QString id;
    QString name;
    QString unit;
    BetterDir dir = BetterDir::Informative;
    bool presentA = false;
    bool presentB = false;
    double a = 0;
    double b = 0;
    double absChange = 0;
    double pctChange = 0;
    Tone tone = Tone::Missing;
    QVector<double> sparkA; // NaN = missing night
    QVector<double> sparkB;
    double medA = 0; // median of nights with data (NaN when none)
    double medB = 0;
};

struct Observation {
    QString severity; // attention, improvement, info, coverage
    QString title;
    QString text;
};

struct SettingsChange {
    QDate date;
    QString before;
    QString after;
};

struct Report {
    bool isComparison = true;
    bool demo = false;
    PeriodSummary a; // baseline / earlier
    PeriodSummary b; // current / later (or the only period when !isComparison)
    QVector<MetricRow> rows;
    QVector<Observation> observations;
    QStringList coverageWarnings;
    QString disclaimer;
};

NightMetrics collectNight(Day *day, const QDate &date, double complianceHours);
PeriodSummary summarise(Profile *profile, const QDate &start, const QDate &end, const QString &label);
QVector<SettingsChange> findSettingsChanges(Profile *profile);
Report compare(const PeriodSummary &baseline, const PeriodSummary &current);
Report singlePeriod(const PeriodSummary &period);
Report makeDemoComparison();
Report makeDemoSingle();
Report makeDemoUnequalComparison();

QString disclaimerText();
QString toneKey(Tone t);
QString toHtml(const Report &r);
QString toMarkdown(const Report &r);
QString toCsv(const Report &r);
double medianOf(const QVector<double> &values);
bool writePdf(const Report &r, const QString &path, QString *error = nullptr);


} // namespace PeriodReport

#endif

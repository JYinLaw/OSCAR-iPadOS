/* Period summary and comparison engine (used by the Compare tab)
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#include "periodreport.h"

#include "SleepLib/profiles.h"
#include "SleepLib/day.h"
#include "SleepLib/machine.h"
#include "SleepLib/machine_common.h"

#include <QtMath>
#include <QFile>
#include <QFileInfo>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QPdfWriter>
#include <QPageSize>
#include <QPageLayout>
#include <QPainter>
#include <QLocale>
#include <QSet>
#include <QBuffer>
#include <QImage>
#include <QPainterPath>

#include <algorithm>

namespace PeriodReport {

static const double kNan = qQNaN();

QString disclaimerText()
{
    return QObject::tr("This report is not medical advice. It summarises device data so you can "
                       "discuss it with your sleep clinician. It does not diagnose a condition or "
                       "recommend treatment or pressure changes.");
}

QString toneKey(Tone t)
{
    switch (t) {
    case Tone::Better: return QStringLiteral("better");
    case Tone::Worse: return QStringLiteral("worse");
    case Tone::Neutral: return QStringLiteral("neutral");
    case Tone::Info: return QStringLiteral("info");
    case Tone::Missing: return QStringLiteral("missing");
    }
    return QStringLiteral("missing");
}

static QString fmtDate(const QDate &d)
{
    return d.toString(QStringLiteral("d MMM yyyy"));
}

static QString fmtRange(const PeriodSummary &s)
{
    if (!s.start.isValid() || !s.end.isValid())
        return QString();
    if (s.start == s.end)
        return fmtDate(s.start);
    return fmtDate(s.start) + QStringLiteral(" – ") + fmtDate(s.end);
}

static bool finite(double v) { return qIsFinite(v); }

NightMetrics collectNight(Day *day, const QDate &date, double complianceHours)
{
    NightMetrics n;
    n.date = date;
    if (!day)
        return n;

    n.hasCpap = day->hasMachine(MT_CPAP) && day->hours(MT_CPAP) > 0.0;
    if (!n.hasCpap)
        return n;

    n.hours = day->hours(MT_CPAP);
    n.compliant = n.hours + 1e-9 >= complianceHours;
    n.hasAhi = true;
    n.ahi = day->calcAHI();
    if (day->channelHasData(CPAP_Obstructive)) { n.hasOa = true; n.oa = day->calcIdx(CPAP_Obstructive); }
    if (day->channelHasData(CPAP_ClearAirway)) { n.hasCa = true; n.ca = day->calcIdx(CPAP_ClearAirway); }
    if (day->channelHasData(CPAP_Hypopnea)) { n.hasH = true; n.h = day->calcIdx(CPAP_Hypopnea); }
    if (day->channelHasData(CPAP_Apnea)) { n.hasUa = true; n.ua = day->calcIdx(CPAP_Apnea); }
    if (day->channelHasData(CPAP_RERA)) { n.hasRera = true; n.rera = day->calcIdx(CPAP_RERA); }
    if (day->channelHasData(CPAP_FlowLimit)) { n.hasFl = true; n.fl = day->calcIdx(CPAP_FlowLimit); }
    if (day->channelHasData(CPAP_CSR)) { n.hasCsr = true; n.csrPct = day->calcPON(CPAP_CSR); }
    if (day->channelHasData(CPAP_PB)) { n.hasPb = true; n.pbPct = day->calcPON(CPAP_PB); }

    if (day->channelHasData(CPAP_Leak)) {
        n.hasLeak = true;
        n.leakMed = day->percentile(CPAP_Leak, 0.50);
        n.leak95 = day->percentile(CPAP_Leak, 0.95);
    }
    if (day->channelHasData(CPAP_LargeLeak)) {
        n.hasLargeLeak = true;
        n.largeLeakPct = day->calcPON(CPAP_LargeLeak);
    }

    if (day->channelHasData(CPAP_Pressure)) {
        n.hasPressure = true;
        n.pMed = day->percentile(CPAP_Pressure, 0.50);
        n.p95 = day->percentile(CPAP_Pressure, 0.95);
        n.pMax = day->percentile(CPAP_Pressure, 1.0);
    }
    if (day->channelHasData(CPAP_EPAP)) {
        n.hasEpap = true;
        n.epapMed = day->percentile(CPAP_EPAP, 0.50);
    }
    if (day->channelHasData(CPAP_IPAP)) {
        n.hasIpap = true;
        n.ipapMed = day->percentile(CPAP_IPAP, 0.50);
    }
    if (day->channelHasData(CPAP_RespRate)) { n.hasRr = true; n.rr = day->wavg(CPAP_RespRate); }
    if (day->channelHasData(CPAP_TidalVolume)) { n.hasTv = true; n.tv = day->wavg(CPAP_TidalVolume); }
    if (day->channelHasData(CPAP_MinuteVent)) { n.hasMv = true; n.mv = day->wavg(CPAP_MinuteVent); }

    const bool oxi = day->hasMachine(MT_OXIMETER) || day->channelHasData(OXI_SPO2) || day->channelHasData(OXI_Pulse);
    if (oxi) {
        n.hasOxi = true;
        if (day->channelHasData(OXI_SPO2)) {
            n.hasSpo2 = true;
            n.spo2Mean = day->wavg(OXI_SPO2);
            n.spo2Min = day->Min(OXI_SPO2);
            // timeBelowThreshold is in milliseconds when event data is available.
            const double ms = day->timeBelowThreshold(OXI_SPO2, 90.0);
            n.hasSpo2Below = ms > 0 || day->eventsLoaded();
            n.spo2Below90Min = ms / 60000.0;
        }
        if (day->channelHasData(OXI_Pulse)) {
            n.hasPulse = true;
            n.pulseMean = day->wavg(OXI_Pulse);
        }
    }

    n.mode = day->getCPAPModeStr();
    n.pressureSettings = day->getPressureSettings();
    n.relief = day->getPressureRelief();
    if (Machine *m = day->machine(MT_CPAP)) {
        n.machine = (m->brand() + QLatin1Char(' ') + m->model()).trimmed();
    }
    return n;
}

struct Acc {
    double wsum = 0;
    double w = 0;
    int n = 0;
    void add(bool present, double v, double hours) {
        if (!present || hours <= 0 || !qIsFinite(v)) return;
        wsum += v * hours;
        w += hours;
        n++;
    }
    bool ok() const { return n > 0 && w > 0; }
    double mean() const { return ok() ? wsum / w : 0; }
};

PeriodSummary summarise(Profile *profile, const QDate &start, const QDate &end, const QString &label)
{
    PeriodSummary s;
    s.label = label;
    s.start = start;
    s.end = end;
    if (!profile || !start.isValid() || !end.isValid() || start > end)
        return s;

    const double compliance = (profile->cpap) ? profile->cpap->complianceHours() : 4.0;
    Acc ahi, oa, ca, h, ua, rera, fl, csr, pb, leakMed, leak95, ll, pMed, p95, pMax, epap, ipap, rr, tv, mv, spo2m, spo2min, spo2b, pulse;
    QSet<QString> machines;
    QSet<QString> settings;

    for (QDate d = start; d <= end; d = d.addDays(1)) {
        s.calendarNights++;
        Day *day = profile->GetDay(d, MT_CPAP);
        NightMetrics n = collectNight(day, d, compliance);
        s.nights.push_back(n);
        if (!n.hasCpap)
            continue;
        s.nightsWithData++;
        s.totalHours += n.hours;
        if (n.compliant)
            s.compliantNights++;
        ahi.add(n.hasAhi, n.ahi, n.hours);
        oa.add(n.hasOa, n.oa, n.hours);
        ca.add(n.hasCa, n.ca, n.hours);
        h.add(n.hasH, n.h, n.hours);
        ua.add(n.hasUa, n.ua, n.hours);
        rera.add(n.hasRera, n.rera, n.hours);
        fl.add(n.hasFl, n.fl, n.hours);
        csr.add(n.hasCsr, n.csrPct, n.hours);
        pb.add(n.hasPb, n.pbPct, n.hours);
        leakMed.add(n.hasLeak, n.leakMed, n.hours);
        leak95.add(n.hasLeak, n.leak95, n.hours);
        ll.add(n.hasLargeLeak, n.largeLeakPct, n.hours);
        pMed.add(n.hasPressure, n.pMed, n.hours);
        p95.add(n.hasPressure, n.p95, n.hours);
        pMax.add(n.hasPressure, n.pMax, n.hours);
        epap.add(n.hasEpap, n.epapMed, n.hours);
        ipap.add(n.hasIpap, n.ipapMed, n.hours);
        rr.add(n.hasRr, n.rr, n.hours);
        tv.add(n.hasTv, n.tv, n.hours);
        mv.add(n.hasMv, n.mv, n.hours);
        spo2m.add(n.hasSpo2, n.spo2Mean, n.hours);
        spo2min.add(n.hasSpo2, n.spo2Min, n.hours);
        spo2b.add(n.hasSpo2Below, n.spo2Below90Min, n.hours);
        pulse.add(n.hasPulse, n.pulseMean, n.hours);
        if (!n.machine.isEmpty())
            machines.insert(n.machine);
        const QString snap = (n.mode + QStringLiteral(" · ") + n.pressureSettings +
                              (n.relief.isEmpty() ? QString() : QStringLiteral(" · ") + n.relief)).trimmed();
        if (!snap.isEmpty() && snap != QLatin1String("·"))
            settings.insert(snap);
        if (s.typicalMode.isEmpty() && !n.mode.isEmpty())
            s.typicalMode = n.mode;
        if (s.typicalSettings.isEmpty() && !n.pressureSettings.isEmpty())
            s.typicalSettings = n.pressureSettings;
    }

    s.coveragePct = s.calendarNights > 0 ? (100.0 * s.nightsWithData / s.calendarNights) : 0;
    s.meanHours = s.nightsWithData > 0 ? s.totalHours / s.nightsWithData : 0;
    s.compliancePct = s.nightsWithData > 0 ? (100.0 * s.compliantNights / s.nightsWithData) : 0;
    auto take = [](Acc &a, bool &flag, double &dst) {
        flag = a.ok();
        if (flag) dst = a.mean();
    };
    take(ahi, s.hasAhi, s.ahi);
    take(oa, s.hasOa, s.oa);
    take(ca, s.hasCa, s.ca);
    take(h, s.hasH, s.h);
    take(ua, s.hasUa, s.ua);
    take(rera, s.hasRera, s.rera);
    take(fl, s.hasFl, s.fl);
    take(csr, s.hasCsr, s.csrPct);
    take(pb, s.hasPb, s.pbPct);
    take(leakMed, s.hasLeak, s.leakMed);
    if (leak95.ok()) { s.hasLeak = true; s.leak95 = leak95.mean(); }
    take(ll, s.hasLargeLeak, s.largeLeakPct);
    take(pMed, s.hasPressure, s.pMed);
    if (p95.ok()) { s.hasPressure = true; s.p95 = p95.mean(); }
    if (pMax.ok()) { s.hasPressure = true; s.pMax = pMax.mean(); }
    take(epap, s.hasEpap, s.epapMed);
    take(ipap, s.hasIpap, s.ipapMed);
    take(rr, s.hasRr, s.rr);
    take(tv, s.hasTv, s.tv);
    take(mv, s.hasMv, s.mv);
    take(spo2m, s.hasSpo2, s.spo2Mean);
    if (spo2min.ok()) { s.hasSpo2 = true; s.spo2Min = spo2min.mean(); }
    take(spo2b, s.hasSpo2Below, s.spo2Below90Min);
    take(pulse, s.hasPulse, s.pulseMean);
    s.machines = machines.values();
    s.settingsNotes = settings.values();
    return s;
}

QVector<SettingsChange> findSettingsChanges(Profile *profile)
{
    QVector<SettingsChange> out;
    if (!profile)
        return out;
    const QDate first = profile->FirstDay(MT_CPAP);
    const QDate last = profile->LastDay(MT_CPAP);
    if (!first.isValid() || !last.isValid())
        return out;
    const double compliance = (profile->cpap) ? profile->cpap->complianceHours() : 4.0;
    QString prev;
    QDate prevDate;
    for (QDate d = first; d <= last; d = d.addDays(1)) {
        Day *day = profile->GetDay(d, MT_CPAP);
        if (!day || !day->hasMachine(MT_CPAP))
            continue;
        NightMetrics n = collectNight(day, d, compliance);
        const QString snap = (n.mode + QStringLiteral(" | ") + n.pressureSettings +
                              QStringLiteral(" | ") + n.relief).trimmed();
        if (snap.isEmpty())
            continue;
        if (!prev.isEmpty() && snap != prev) {
            SettingsChange c;
            c.date = d;
            c.before = prev;
            c.after = snap;
            out.push_back(c);
        }
        prev = snap;
        prevDate = d;
    }
    Q_UNUSED(prevDate);
    return out;
}

static double nightValue(const NightMetrics &n, const QString &id)
{
    if (!n.hasCpap) return kNan;
    struct E { const char *id; bool has; double v; };
    const E table[] = {
        {"usage", n.hours > 0, n.hours},
        {"compliance", true, n.compliant ? 100.0 : 0.0},
        {"ahi", n.hasAhi, n.ahi}, {"oa", n.hasOa, n.oa}, {"h", n.hasH, n.h}, {"ca", n.hasCa, n.ca},
        {"ua", n.hasUa, n.ua}, {"rera", n.hasRera, n.rera}, {"fl", n.hasFl, n.fl},
        {"csr", n.hasCsr, n.csrPct}, {"pb", n.hasPb, n.pbPct},
        {"leakMed", n.hasLeak, n.leakMed}, {"leak95", n.hasLeak, n.leak95},
        {"largeleak", n.hasLargeLeak, n.largeLeakPct},
        {"pMed", n.hasPressure, n.pMed}, {"p95", n.hasPressure, n.p95}, {"pMax", n.hasPressure, n.pMax},
        {"epap", n.hasEpap, n.epapMed}, {"ipap", n.hasIpap, n.ipapMed},
        {"rr", n.hasRr, n.rr}, {"tv", n.hasTv, n.tv}, {"mv", n.hasMv, n.mv},
        {"spo2mean", n.hasSpo2, n.spo2Mean}, {"spo2min", n.hasSpo2, n.spo2Min},
        {"spo2below", n.hasSpo2Below, n.spo2Below90Min}, {"pulse", n.hasPulse, n.pulseMean},
    };
    for (const auto &e : table)
        if (id == QLatin1String(e.id))
            return e.has ? e.v : kNan;
    return kNan;
}

static QVector<double> spark(const PeriodSummary &s, const QString &id)
{
    QVector<double> v;
    v.reserve(s.nights.size());
    for (const auto &n : s.nights)
        v.push_back(nightValue(n, id));
    return v;
}

double medianOf(const QVector<double> &values)
{
    QVector<double> v;
    for (double x : values)
        if (qIsFinite(x)) v.push_back(x);
    if (v.isEmpty()) return kNan;
    std::sort(v.begin(), v.end());
    const int m = v.size() / 2;
    return (v.size() % 2) ? v[m] : (v[m - 1] + v[m]) / 2.0;
}

static Tone classify(bool pa, bool pb, double a, double b, BetterDir dir, double absFloor, double pctFloor)
{
    if (!pa || !pb)
        return Tone::Missing;
    const double abs = b - a;
    const double pct = (qAbs(a) > 1e-6) ? (abs / qAbs(a) * 100.0) : (qAbs(b) > 1e-6 ? 100.0 : 0.0);
    if (qAbs(abs) < absFloor && qAbs(pct) < pctFloor)
        return Tone::Neutral;
    if (dir == BetterDir::Informative)
        return Tone::Info;
    const bool improved = (dir == BetterDir::LowerBetter) ? (abs < 0) : (abs > 0);
    return improved ? Tone::Better : Tone::Worse;
}

static MetricRow row(const QString &id, const QString &name, const QString &unit,
                     BetterDir dir, bool pa, bool pb, double a, double b,
                     double absFloor, double pctFloor,
                     const PeriodSummary &A, const PeriodSummary &B)
{
    MetricRow r;
    r.id = id; r.name = name; r.unit = unit; r.dir = dir;
    r.presentA = pa; r.presentB = pb; r.a = a; r.b = b;
    if (pa && pb) {
        r.absChange = b - a;
        r.pctChange = (qAbs(a) > 1e-6) ? (r.absChange / qAbs(a) * 100.0) : (qAbs(b) > 1e-6 ? 100.0 : 0.0);
    }
    r.tone = classify(pa, pb, a, b, dir, absFloor, pctFloor);
    r.sparkA = spark(A, id);
    r.sparkB = spark(B, id);
    r.medA = medianOf(r.sparkA);
    r.medB = medianOf(r.sparkB);
    return r;
}

static QString coverageLine(const PeriodSummary &s)
{
    QString t = QObject::tr("%1 nights with data in %2 calendar days")
                    .arg(s.nightsWithData)
                    .arg(s.calendarNights);
    if (s.totalHours > 0)
        t += QObject::tr(" · %1 hours").arg(QString::number(s.totalHours, 'f', 1));
    return t;
}

static void addCoverage(Report &r)
{
    auto warn = [&](const PeriodSummary &s) {
        if (s.calendarNights <= 0) {
            r.coverageWarnings << QObject::tr("%1: no dates in this range.").arg(s.label);
            return;
        }
        if (s.nightsWithData == 0)
            r.coverageWarnings << QObject::tr("%1 (%2): no nights with CPAP data.")
                                      .arg(s.label, fmtRange(s));
        else if (s.nightsWithData < 5)
            r.coverageWarnings << QObject::tr("%1: only %2 night(s) with data in %3 calendar days — averages can swing a lot.")
                                      .arg(s.label)
                                      .arg(s.nightsWithData)
                                      .arg(s.calendarNights);
        else if (s.coveragePct < 70.0)
            r.coverageWarnings << QObject::tr("%1: data on %2 of %3 nights (%4%). Missing nights are left out of the averages.")
                                      .arg(s.label)
                                      .arg(s.nightsWithData)
                                      .arg(s.calendarNights)
                                      .arg(QString::number(s.coveragePct, 'f', 0));
    };
    if (r.isComparison) warn(r.a);
    warn(r.b);
    if (r.isComparison) {
        const int ca = r.a.calendarNights, cb = r.b.calendarNights;
        const int na = r.a.nightsWithData, nb = r.b.nightsWithData;
        auto ratio = [](int x, int y) -> double {
            if (x <= 0 || y <= 0) return 0;
            return double(qMax(x, y)) / double(qMin(x, y));
        };
        if (ratio(ca, cb) >= 2.0) {
            r.coverageWarnings << QObject::tr(
                "These periods are very different lengths (%1 calendar days vs %2). "
                "The figures are per-night and hours-weighted averages, not period totals, "
                "so a longer stretch is not automatically higher. Still, treat the comparison with care.")
                .arg(ca).arg(cb);
        } else if (ratio(na, nb) >= 2.0) {
            r.coverageWarnings << QObject::tr(
                "These periods have very different numbers of nights with data (%1 vs %2). "
                "The figures are per-night and hours-weighted averages, not period totals. "
                "Treat the comparison with care.")
                .arg(na).arg(nb);
        }
        if (r.a.start.isValid() && r.a.end.isValid() && r.b.start.isValid() && r.b.end.isValid()) {
            const QDate lo = r.a.start > r.b.start ? r.a.start : r.b.start;
            const QDate hi = r.a.end < r.b.end ? r.a.end : r.b.end;
            if (lo <= hi) {
                r.coverageWarnings << QObject::tr(
                    "The two periods overlap (%1 – %2). Shared nights appear on both sides.")
                    .arg(fmtDate(lo), fmtDate(hi));
            }
        }
    }
}

static void addObservations(Report &r)
{
    if (!r.isComparison) {
        if (r.b.hasAhi && r.b.ahi >= 5.0)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Average AHI is %1 /h").arg(QString::number(r.b.ahi, 'f', 1)),
                                      QObject::tr("Many clinicians look at a long-term average near or below 5 events per hour, but targets vary. Take this to your clinician rather than changing settings yourself.")});
        if (r.b.hasLeak && r.b.leak95 >= 24.0)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Leak 95th percentile is high"),
                                      QObject::tr("A 95th-percentile leak of %1 L/min can mean the mask is not sealing, or mouth leak on a nasal mask. Fit, a different cushion, or a chin strap are things to discuss with your clinician.")
                                          .arg(QString::number(r.b.leak95, 'f', 1))});
        if (r.b.nightsWithData > 0 && r.b.compliancePct < 70.0)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Usage on many nights is under the compliance threshold"),
                                      QObject::tr("On %1% of nights with data, usage was below the %2-hour mark used here. Shorter nights can have many causes — comfort, leak, schedule or illness.")
                                          .arg(QString::number(r.b.compliancePct, 'f', 0))
                                          .arg(QString::number((p_profile && p_profile->cpap) ? p_profile->cpap->complianceHours() : 4.0, 'f', 1))});
        if (r.observations.isEmpty() && r.b.nightsWithData > 0)
            r.observations.push_back({QStringLiteral("info"),
                                      QObject::tr("Summary ready"),
                                      QObject::tr("No automatic flags were raised for this period. That is not the same as a clinical all-clear — use the numbers and your own notes with your clinician.")});
        return;
    }

    auto findRow = [&](const char *id) -> const MetricRow * {
        for (const auto &row : r.rows)
            if (row.id == QLatin1String(id)) return &row;
        return nullptr;
    };

    const QString sideB = r.b.label.isEmpty() ? QObject::tr("the later period") : r.b.label;

    if (const auto *m = findRow("leak95")) {
        if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Leak is higher in %1").arg(sideB),
                                      QObject::tr("95th-percentile leak went from %1 to %2 L/min. Rising leak often points to mask fit, a worn cushion, or mouth leak. It can also disturb events and pressure. Worth mentioning to your clinician.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))});
        else if (m->tone == Tone::Better)
            r.observations.push_back({QStringLiteral("improvement"),
                                      QObject::tr("Leak is lower in %1").arg(sideB),
                                      QObject::tr("95th-percentile leak went from %1 to %2 L/min. A better seal can make events and pressure easier to interpret.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))});
    }
    if (const auto *m = findRow("ca")) {
        if (m->tone == Tone::Worse) {
            QString extra;
            if (const auto *p = findRow("p95"); p && p->presentA && p->presentB && p->absChange > 0.4)
                extra = QObject::tr(" Pressure 95th also rose (%1 to %2 cmH₂O).").arg(QString::number(p->a, 'f', 1), QString::number(p->b, 'f', 1));
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Central events are higher in %1").arg(sideB),
                                      QObject::tr("Clear-airway (central) events went from %1 to %2 /h.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))
                                      + extra + QObject::tr(" A rise in centrals, especially after a pressure change, is something to take to your clinician — do not adjust pressure on this report alone.")});
        }
    }
    if (const auto *m = findRow("ahi")) {
        if (m->tone == Tone::Better)
            r.observations.push_back({QStringLiteral("improvement"),
                                      QObject::tr("AHI is lower in %1").arg(sideB),
                                      QObject::tr("Hours-weighted AHI went from %1 to %2 /h (%3%). This is a comparison of averages, not a diagnosis.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1),
                                               QString::number(m->pctChange, 'f', 0))});
        else if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("AHI is higher in %1").arg(sideB),
                                      QObject::tr("Hours-weighted AHI went from %1 to %2 /h. Look at leak, usage and the split of obstructive vs central events before drawing conclusions, and discuss it with your clinician.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))});
    }
    if (const auto *m = findRow("compliance")) {
        if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Fewer nights reach the usage threshold"),
                                      QObject::tr("Nights at or above the compliance threshold went from %1% to %2%. Comfort, leak, travel or illness can all play a part.")
                                          .arg(QString::number(m->a, 'f', 0), QString::number(m->b, 'f', 0))});
    }
    if (const auto *m = findRow("usage")) {
        if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("Average usage is shorter"),
                                      QObject::tr("Mean usage went from %1 h to %2 h per night with data.")
                                          .arg(QString::number(m->a, 'f', 2), QString::number(m->b, 'f', 2))});
    }
    if (const auto *m = findRow("fl")) {
        if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("info"),
                                      QObject::tr("Flow limitation index is higher"),
                                      QObject::tr("Flow-limitation events went from %1 to %2 /h. This can relate to residual obstruction or a mask/leak issue; your clinician can put it in context.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))});
    }
    if (const auto *m = findRow("spo2below")) {
        if (m->tone == Tone::Worse)
            r.observations.push_back({QStringLiteral("attention"),
                                      QObject::tr("More time with SpO₂ under 90%"),
                                      QObject::tr("Average time under 90% oxygen saturation went from %1 to %2 minutes per night. This only appears when oximetry data is present, and should be reviewed with your clinician.")
                                          .arg(QString::number(m->a, 'f', 1), QString::number(m->b, 'f', 1))});
    }

    // Settings change between the two periods
    QSet<QString> sa(r.a.settingsNotes.begin(), r.a.settingsNotes.end());
    QSet<QString> sb(r.b.settingsNotes.begin(), r.b.settingsNotes.end());
    if (!sa.isEmpty() && !sb.isEmpty() && sa != sb) {
        r.observations.push_back({QStringLiteral("info"),
                                  QObject::tr("Machine settings differ between the two periods"),
                                  QObject::tr("Earlier: %1. Later: %2. A settings change can move AHI, leak and pressure, so compare those numbers with this in mind.")
                                      .arg(r.a.settingsNotes.join(QStringLiteral("; ")),
                                           r.b.settingsNotes.join(QStringLiteral("; ")))});
    }

    if (r.observations.isEmpty())
        r.observations.push_back({QStringLiteral("info"),
                                  QObject::tr("No large automatic flags"),
                                  QObject::tr("Changes sat inside the quiet band (small or noisy differences) or no extra pattern stood out. That is not a clinical all-clear.")});
}

static void fillRows(Report &r)
{
    const PeriodSummary &A = r.a;
    const PeriodSummary &B = r.b;
    const bool cmp = r.isComparison;
    auto add = [&](MetricRow row) {
        if (!cmp) {
            row.presentA = false;
            row.a = 0;
            row.absChange = 0;
            row.pctChange = 0;
            row.tone = row.presentB ? Tone::Info : Tone::Missing;
            row.sparkA.clear();
        }
        if (row.presentA || row.presentB)
            r.rows.push_back(row);
    };

    add(row(QStringLiteral("usage"), QObject::tr("Usage (mean)"), QObject::tr("h"),
            BetterDir::HigherBetter, cmp, true, A.meanHours, B.meanHours, 0.25, 8, A, B));
    add(row(QStringLiteral("compliance"), QObject::tr("Compliance"), QStringLiteral("%"),
            BetterDir::HigherBetter, cmp && A.nightsWithData > 0, B.nightsWithData > 0,
            A.compliancePct, B.compliancePct, 5.0, 8, A, B));
    add(row(QStringLiteral("ahi"), QObject::tr("AHI"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasAhi, B.hasAhi, A.ahi, B.ahi, 0.3, 10, A, B));
    add(row(QStringLiteral("oa"), QObject::tr("Obstructive (OA)"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasOa, B.hasOa, A.oa, B.oa, 0.3, 10, A, B));
    add(row(QStringLiteral("h"), QObject::tr("Hypopnea (H)"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasH, B.hasH, A.h, B.h, 0.3, 10, A, B));
    add(row(QStringLiteral("ca"), QObject::tr("Clear airway (CA)"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasCa, B.hasCa, A.ca, B.ca, 0.3, 10, A, B));
    add(row(QStringLiteral("ua"), QObject::tr("Unclassified apnea"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasUa, B.hasUa, A.ua, B.ua, 0.3, 10, A, B));
    add(row(QStringLiteral("rera"), QObject::tr("RERA"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasRera, B.hasRera, A.rera, B.rera, 0.3, 10, A, B));
    add(row(QStringLiteral("fl"), QObject::tr("Flow limitation"), QObject::tr("/h"),
            BetterDir::LowerBetter, A.hasFl, B.hasFl, A.fl, B.fl, 0.3, 10, A, B));
    add(row(QStringLiteral("csr"), QObject::tr("CSR"), QStringLiteral("%"),
            BetterDir::LowerBetter, A.hasCsr, B.hasCsr, A.csrPct, B.csrPct, 1.0, 10, A, B));
    add(row(QStringLiteral("pb"), QObject::tr("Periodic breathing"), QStringLiteral("%"),
            BetterDir::LowerBetter, A.hasPb, B.hasPb, A.pbPct, B.pbPct, 1.0, 10, A, B));
    add(row(QStringLiteral("leakMed"), QObject::tr("Leak median"), QObject::tr("L/min"),
            BetterDir::LowerBetter, A.hasLeak, B.hasLeak, A.leakMed, B.leakMed, 1.0, 10, A, B));
    add(row(QStringLiteral("leak95"), QObject::tr("Leak 95th"), QObject::tr("L/min"),
            BetterDir::LowerBetter, A.hasLeak, B.hasLeak, A.leak95, B.leak95, 1.0, 10, A, B));
    add(row(QStringLiteral("largeleak"), QObject::tr("Large-leak time"), QStringLiteral("%"),
            BetterDir::LowerBetter, A.hasLargeLeak, B.hasLargeLeak, A.largeLeakPct, B.largeLeakPct, 1.0, 10, A, B));
    add(row(QStringLiteral("pMed"), QObject::tr("Pressure median"), QObject::tr("cmH₂O"),
            BetterDir::Informative, A.hasPressure, B.hasPressure, A.pMed, B.pMed, 0.5, 8, A, B));
    add(row(QStringLiteral("p95"), QObject::tr("Pressure 95th"), QObject::tr("cmH₂O"),
            BetterDir::Informative, A.hasPressure, B.hasPressure, A.p95, B.p95, 0.5, 8, A, B));
    add(row(QStringLiteral("pMax"), QObject::tr("Pressure max"), QObject::tr("cmH₂O"),
            BetterDir::Informative, A.hasPressure, B.hasPressure, A.pMax, B.pMax, 0.5, 8, A, B));
    add(row(QStringLiteral("epap"), QObject::tr("EPAP median"), QObject::tr("cmH₂O"),
            BetterDir::Informative, A.hasEpap, B.hasEpap, A.epapMed, B.epapMed, 0.5, 8, A, B));
    add(row(QStringLiteral("ipap"), QObject::tr("IPAP median"), QObject::tr("cmH₂O"),
            BetterDir::Informative, A.hasIpap, B.hasIpap, A.ipapMed, B.ipapMed, 0.5, 8, A, B));
    add(row(QStringLiteral("rr"), QObject::tr("Respiratory rate"), QObject::tr("/min"),
            BetterDir::Informative, A.hasRr, B.hasRr, A.rr, B.rr, 0.5, 8, A, B));
    add(row(QStringLiteral("tv"), QObject::tr("Tidal volume"), QObject::tr("mL"),
            BetterDir::Informative, A.hasTv, B.hasTv, A.tv, B.tv, 20, 8, A, B));
    add(row(QStringLiteral("mv"), QObject::tr("Minute ventilation"), QObject::tr("L/min"),
            BetterDir::Informative, A.hasMv, B.hasMv, A.mv, B.mv, 0.3, 8, A, B));
    add(row(QStringLiteral("spo2mean"), QObject::tr("SpO₂ mean"), QStringLiteral("%"),
            BetterDir::HigherBetter, A.hasSpo2, B.hasSpo2, A.spo2Mean, B.spo2Mean, 1.0, 5, A, B));
    add(row(QStringLiteral("spo2min"), QObject::tr("SpO₂ min (mean of nights)"), QStringLiteral("%"),
            BetterDir::HigherBetter, A.hasSpo2, B.hasSpo2, A.spo2Min, B.spo2Min, 1.0, 5, A, B));
    add(row(QStringLiteral("spo2below"), QObject::tr("Time SpO₂ < 90% (mean/night)"), QObject::tr("min"),
            BetterDir::LowerBetter, A.hasSpo2Below, B.hasSpo2Below, A.spo2Below90Min, B.spo2Below90Min, 1.0, 15, A, B));
    add(row(QStringLiteral("pulse"), QObject::tr("Pulse mean"), QObject::tr("bpm"),
            BetterDir::Informative, A.hasPulse, B.hasPulse, A.pulseMean, B.pulseMean, 3.0, 8, A, B));
}

Report compare(const PeriodSummary &baseline, const PeriodSummary &current)
{
    Report r;
    r.isComparison = true;
    r.a = baseline;
    r.b = current;
    r.disclaimer = disclaimerText();
    fillRows(r);
    addCoverage(r);
    addObservations(r);
    return r;
}

Report singlePeriod(const PeriodSummary &period)
{
    Report r;
    r.isComparison = false;
    r.b = period;
    r.disclaimer = disclaimerText();
    fillRows(r);
    addCoverage(r);
    addObservations(r);
    return r;
}

// ---- Demo / test data (fictional; labelled as such) ----

static NightMetrics demoNight(const QDate &d, double hours, double ahi, double oa, double h, double ca,
                              double leak95, double p95, bool compliant, const QString &settings)
{
    NightMetrics n;
    n.date = d;
    n.hasCpap = hours > 0;
    if (!n.hasCpap) return n;
    n.hours = hours;
    n.compliant = compliant;
    n.hasAhi = n.hasOa = n.hasH = n.hasCa = n.hasLeak = n.hasPressure = true;
    n.hasRera = true;
    n.hasFl = true;
    n.ahi = ahi; n.oa = oa; n.h = h; n.ca = ca; n.rera = qMax(0.0, ahi * 0.15); n.fl = qMax(0.0, ahi * 0.4);
    n.leakMed = leak95 * 0.55; n.leak95 = leak95;
    n.pMed = p95 - 1.2; n.p95 = p95; n.pMax = p95 + 1.0;
    n.hasRr = true; n.rr = 15.5;
    n.mode = QStringLiteral("APAP");
    n.pressureSettings = settings;
    n.relief = QStringLiteral("EPR 2 (example)");
    n.machine = QStringLiteral("Example AutoSet (test data)");
    return n;
}

static PeriodSummary packDemo(const QString &label, const QVector<NightMetrics> &nights)
{
    PeriodSummary s;
    s.label = label;
    if (nights.isEmpty()) return s;
    s.start = nights.first().date;
    s.end = nights.last().date;
    Acc ahi, oa, h, ca, leak95, leakMed, p95, pMed, pMax, rera, fl, rr, tv, mv, spo2m, pulse;
    for (const auto &n : nights) {
        s.calendarNights++;
        s.nights.push_back(n);
        if (!n.hasCpap) continue;
        s.nightsWithData++;
        s.totalHours += n.hours;
        if (n.compliant) s.compliantNights++;
        ahi.add(n.hasAhi, n.ahi, n.hours);
        oa.add(n.hasOa, n.oa, n.hours);
        h.add(n.hasH, n.h, n.hours);
        ca.add(n.hasCa, n.ca, n.hours);
        rera.add(n.hasRera, n.rera, n.hours);
        fl.add(n.hasFl, n.fl, n.hours);
        leak95.add(n.hasLeak, n.leak95, n.hours);
        leakMed.add(n.hasLeak, n.leakMed, n.hours);
        p95.add(n.hasPressure, n.p95, n.hours);
        pMed.add(n.hasPressure, n.pMed, n.hours);
        pMax.add(n.hasPressure, n.pMax, n.hours);
        rr.add(n.hasRr, n.rr, n.hours);
        tv.add(n.hasTv, n.tv, n.hours);
        mv.add(n.hasMv, n.mv, n.hours);
        spo2m.add(n.hasSpo2, n.spo2Mean, n.hours);
        pulse.add(n.hasPulse, n.pulseMean, n.hours);
        s.typicalMode = n.mode;
        s.typicalSettings = n.pressureSettings;
    }
    s.coveragePct = s.calendarNights ? 100.0 * s.nightsWithData / s.calendarNights : 0;
    s.meanHours = s.nightsWithData ? s.totalHours / s.nightsWithData : 0;
    s.compliancePct = s.nightsWithData ? 100.0 * s.compliantNights / s.nightsWithData : 0;
    auto take = [&](Acc &a, bool &flag, double &dst) { flag = a.ok(); if (flag) dst = a.mean(); };
    take(ahi, s.hasAhi, s.ahi);
    take(oa, s.hasOa, s.oa);
    take(h, s.hasH, s.h);
    take(ca, s.hasCa, s.ca);
    take(rera, s.hasRera, s.rera);
    take(fl, s.hasFl, s.fl);
    take(leak95, s.hasLeak, s.leak95);
    if (leakMed.ok()) { s.hasLeak = true; s.leakMed = leakMed.mean(); }
    take(p95, s.hasPressure, s.p95);
    if (pMed.ok()) { s.hasPressure = true; s.pMed = pMed.mean(); }
    if (pMax.ok()) { s.hasPressure = true; s.pMax = pMax.mean(); }
    take(rr, s.hasRr, s.rr);
    take(tv, s.hasTv, s.tv);
    take(mv, s.hasMv, s.mv);
    take(spo2m, s.hasSpo2, s.spo2Mean);
    take(pulse, s.hasPulse, s.pulseMean);
    s.machines = { QStringLiteral("Example AutoSet (test data)") };
    QSet<QString> st;
    for (const auto &n : nights)
        if (n.hasCpap) st.insert(n.mode + QStringLiteral(" · ") + n.pressureSettings + QStringLiteral(" · ") + n.relief);
    s.settingsNotes = st.values();
    return s;
}

static QVector<NightMetrics> demoNights()
{
    // 28 nights ending 29 Nov 2026, with a settings change after night 14 and two missing nights.
    QVector<NightMetrics> all;
    const QString before = QStringLiteral("Min 6 Max 10 (cmH2O) [example]");
    const QString after = QStringLiteral("Min 7 Max 12 (cmH2O) [example]");
    const QDate end(2026, 11, 29);
    const QDate start = end.addDays(-27);
    int i = 0;
    for (QDate d = start; d <= end; d = d.addDays(1), ++i) {
        if (i == 4 || i == 20) { // missing nights
            NightMetrics gap; gap.date = d; all.push_back(gap); continue;
        }
        const bool later = i >= 14;
        const QString st = later ? after : before;
        // Later period: lower AHI, slightly higher leak, slightly higher pressure, better usage
        const double ahi = later ? (1.6 + ((i * 3) % 7) * 0.15) : (3.4 + ((i * 5) % 8) * 0.22);
        const double oa = ahi * 0.55;
        const double h = ahi * 0.30;
        const double ca = later ? 0.25 + (i % 3) * 0.05 : 0.35 + (i % 3) * 0.08;
        const double leak = later ? (18.0 + (i % 5) * 1.1) : (12.5 + (i % 5) * 0.8);
        const double p95 = later ? (11.0 + (i % 4) * 0.2) : (9.4 + (i % 4) * 0.2);
        const double hours = later ? (7.1 + (i % 4) * 0.25) : (6.2 + (i % 5) * 0.3);
        const bool comp = hours >= 4.0;
        NightMetrics n = demoNight(d, hours, ahi, oa, h, ca, leak, p95, comp, st);
        all.push_back(n);
    }
    return all;
}

Report makeDemoComparison()
{
    const auto all = demoNights();
    QVector<NightMetrics> early, late;
    const QDate split(2026, 11, 16);
    for (const auto &n : all) {
        if (n.date < split) early.push_back(n);
        else late.push_back(n);
    }
    auto A = packDemo(QObject::tr("Earlier 14 days"), early);
    auto B = packDemo(QObject::tr("Later 14 days"), late);
    Report r = compare(A, B);
    r.demo = true;
    return r;
}

Report makeDemoSingle()
{
    auto s = packDemo(QObject::tr("Last 14 days"), [&]() {
        QVector<NightMetrics> late;
        const QDate split(2026, 11, 16);
        for (const auto &n : demoNights())
            if (n.date >= split) late.push_back(n);
        return late;
    }());
    Report r = singlePeriod(s);
    r.demo = true;
    return r;
}

Report makeDemoUnequalComparison()
{
    const auto all = demoNights();
    QVector<NightMetrics> baseline, current;
    // 21 calendar days vs the last 7 — deliberately unequal, and not a required pattern.
    const QDate split(2026, 11, 23);
    for (const auto &n : all) {
        if (n.date < split) baseline.push_back(n);
        else current.push_back(n);
    }
    auto A = packDemo(QObject::tr("Baseline 21 days"), baseline);
    auto B = packDemo(QObject::tr("Comparison 7 days"), current);
    Report r = compare(A, B);
    r.demo = true;
    return r;
}


// ---- Formatting ----

static QString num(double v, int d)
{
    if (!qIsFinite(v)) return QStringLiteral("—");
    return QString::number(v, 'f', d);
}

static int decimalsFor(const QString &id)
{
    if (id == QLatin1String("compliance")) return 0;
    if (id == QLatin1String("tv")) return 0;
    if (id == QLatin1String("usage")) return 2;
    return 1;
}

// Small trend line as an embedded PNG: works in browsers and in QTextDocument (PDF export),
// which does not draw inline SVG. Period A is grey, then a gap, then period B in the tone colour.
static QString sparkImg(const QVector<double> &a, const QVector<double> &b, const QString &stroke)
{
    double mn = 1e18, mx = -1e18;
    int valid = 0;
    for (const auto *v : {&a, &b})
        for (double x : *v)
            if (qIsFinite(x)) { mn = qMin(mn, x); mx = qMax(mx, x); valid++; }
    if (valid < 2) return QString();
    if (mx - mn < 1e-6) { mx += 1; mn -= 1; }
    const int w = 120, h = 28, scale = 3;
    QImage img(w * scale, h * scale, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(scale, scale);
    const int gap = a.isEmpty() ? 0 : 6;
    const int total = a.size() + b.size();
    const double step = total > 1 ? double(w - 4 - gap) / (total - 1) : 0;
    auto draw = [&](const QVector<double> &v, double x0, const QColor &c) {
        QPainterPath path;
        bool pen = false;
        for (int i = 0; i < v.size(); ++i) {
            if (!qIsFinite(v[i])) { pen = false; continue; }
            const QPointF pt(x0 + i * step, (h - 3) - (v[i] - mn) / (mx - mn) * (h - 6));
            if (pen) path.lineTo(pt); else path.moveTo(pt);
            pen = true;
        }
        p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    };
    draw(a, 2, QColor(QStringLiteral("#8E8E93")));
    draw(b, 2 + a.size() * step + gap, QColor(stroke));
    p.end();
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return QStringLiteral("<img width='%1' height='%2' src='data:image/png;base64,%3'>")
        .arg(w).arg(h).arg(QString::fromLatin1(png.toBase64()));
}

static QString toneColor(Tone t)
{
    switch (t) {
    case Tone::Better: return QStringLiteral("#1F8A4C");
    case Tone::Worse: return QStringLiteral("#C4312B");
    case Tone::Neutral: return QStringLiteral("#6C6C70");
    case Tone::Info: return QStringLiteral("#0A6BC2");
    case Tone::Missing: return QStringLiteral("#8E8E93");
    }
    return QStringLiteral("#6C6C70");
}

static QString changeCell(const MetricRow &m)
{
    if (!m.presentA || !m.presentB) return QStringLiteral("—");
    const int d = decimalsFor(m.id);
    if (qAbs(m.absChange) < 0.5 * qPow(10.0, -d)) return QStringLiteral("0");
    const QString sign = m.absChange > 0 ? QStringLiteral("+") : QString();
    return sign + num(m.absChange, d) + QStringLiteral(" (") + sign + num(m.pctChange, 0) + QStringLiteral("%)");
}

QString toHtml(const Report &r)
{
    QString h;
    h += QStringLiteral("<html><head><meta charset='utf-8'><style>"
        "body{font-family:-apple-system,Helvetica,Arial,sans-serif;font-size:11pt;color:#1c1c1e;}"
        "h1{font-size:20pt;margin:0 0 6px;} h2{font-size:14pt;margin:22px 0 8px;}"
        ".banner{background:#FFF4D6;border:1px solid #E5B54A;padding:8px 12px;border-radius:8px;margin:8px 0 14px;}"
        ".disc{background:#F2F2F7;padding:10px 12px;border-radius:8px;font-size:9.5pt;color:#3a3a3c;margin:8px 0 16px;}"
        ".warn{background:#FFEEEE;padding:8px 12px;border-radius:8px;margin:6px 0;}"
        ".obs{padding:8px 12px;border-radius:8px;margin:6px 0;border-left:4px solid #0A6BC2;background:#F4F8FC;}"
        ".obs.attention{border-left-color:#C4312B;background:#FFF5F4;}"
        ".obs.improvement{border-left-color:#1F8A4C;background:#F2FAF5;}"
        ".obs.coverage{border-left-color:#B26B00;background:#FFF8EC;}"
        "table{border-collapse:collapse;width:100%;font-size:10pt;}"
        "th,td{border-bottom:1px solid #E5E5EA;padding:6px 8px;text-align:left;vertical-align:middle;}"
        "th{font-size:8.5pt;text-transform:uppercase;letter-spacing:.04em;color:#6c6c70;}"
        "td.r,th.r{text-align:right;}"
        ".muted{color:#6c6c70;font-size:9.5pt;}"
        ".pill{display:inline-block;padding:2px 8px;border-radius:8px;font-weight:600;font-size:9pt;color:white;}"
        "</style></head><body>");
    h += QStringLiteral("<h1>") + (r.isComparison ? QObject::tr("Period comparison") : QObject::tr("Period report"))
        + QStringLiteral("</h1>");
    if (r.demo)
        h += QStringLiteral("<div class='banner'><b>") + QObject::tr("Example / test data — not a real therapy record.")
            + QStringLiteral("</b> ") + QObject::tr("Figures are invented so you can see how the report looks.")
            + QStringLiteral("</div>");
    h += QStringLiteral("<div class='disc'>") + r.disclaimer.toHtmlEscaped() + QStringLiteral("</div>");

    if (r.isComparison) {
        h += QStringLiteral("<p><b>") + r.a.label.toHtmlEscaped() + QStringLiteral(":</b> ")
            + fmtRange(r.a).toHtmlEscaped() + QStringLiteral(" · ")
            + coverageLine(r.a).toHtmlEscaped()
            + QStringLiteral("<br><b>") + r.b.label.toHtmlEscaped() + QStringLiteral(":</b> ")
            + fmtRange(r.b).toHtmlEscaped() + QStringLiteral(" · ")
            + coverageLine(r.b).toHtmlEscaped()
            + QStringLiteral("</p>");
    } else {
        h += QStringLiteral("<p><b>") + r.b.label.toHtmlEscaped() + QStringLiteral(":</b> ")
            + fmtRange(r.b).toHtmlEscaped() + QStringLiteral(" · ")
            + coverageLine(r.b).toHtmlEscaped()
            + QStringLiteral("</p>");
    }
    if (!r.b.machines.isEmpty())
        h += QStringLiteral("<p class='muted'>") + QObject::tr("Machine (model only, no serial): %1").arg(r.b.machines.join(QStringLiteral(", ")).toHtmlEscaped())
            + QStringLiteral("</p>");
    if (!r.b.typicalSettings.isEmpty())
        h += QStringLiteral("<p class='muted'>") + QObject::tr("Typical settings (later or only period): %1 %2")
                .arg(r.b.typicalMode.toHtmlEscaped(), r.b.typicalSettings.toHtmlEscaped())
            + QStringLiteral("</p>");

    for (const auto &w : r.coverageWarnings)
        h += QStringLiteral("<div class='warn'>") + w.toHtmlEscaped() + QStringLiteral("</div>");

    h += QStringLiteral("<h2>") + QObject::tr("Observations") + QStringLiteral("</h2>");
    h += QStringLiteral("<p class='muted'>") + QObject::tr("These notes are rule-based and calculated on your device. They are not written by an AI, and they are not a clinical opinion.")
        + QStringLiteral("</p>");
    for (const auto &o : r.observations) {
        h += QStringLiteral("<div class='obs %1'><b>").arg(o.severity.toHtmlEscaped())
            + o.title.toHtmlEscaped() + QStringLiteral("</b><br>") + o.text.toHtmlEscaped()
            + QStringLiteral("</div>");
    }

    h += QStringLiteral("<h2>") + QObject::tr("Measures") + QStringLiteral("</h2>");
    if (r.isComparison)
        h += QStringLiteral("<p class='muted'>") + QObject::tr("Event rates and most other measures are hours-weighted averages of nights with data (the median night is shown underneath). Green means the later period looks better for that measure, red worse, grey a small or noisy change, and blue an informative change (not scored as better or worse).")
            + QStringLiteral("</p>");

    h += QStringLiteral("<table><tr><th>") + QObject::tr("Measure") + QStringLiteral("</th>");
    if (r.isComparison)
        h += QStringLiteral("<th class='r'>") + r.a.label.toHtmlEscaped() + QStringLiteral("</th>");
    h += QStringLiteral("<th class='r'>") + r.b.label.toHtmlEscaped() + QStringLiteral("</th>");
    if (r.isComparison)
        h += QStringLiteral("<th class='r'>") + QObject::tr("Change") + QStringLiteral("</th><th>") + QObject::tr("Trend") + QStringLiteral("</th>");
    h += QStringLiteral("</tr>");
    for (const auto &m : r.rows) {
        const int d = decimalsFor(m.id);
        h += QStringLiteral("<tr><td>") + m.name.toHtmlEscaped();
        if (!m.unit.isEmpty())
            h += QStringLiteral(" <span class='muted'>") + m.unit.toHtmlEscaped() + QStringLiteral("</span>");
        h += QStringLiteral("</td>");
        auto cell = [&](bool present, double mean, double med) {
            QString c = QStringLiteral("<td class='r'>") + (present ? num(mean, d) : QStringLiteral("—"));
            if (present && qIsFinite(med))
                c += QStringLiteral("<br><span class='muted'>") + QObject::tr("med %1").arg(num(med, d)) + QStringLiteral("</span>");
            return c + QStringLiteral("</td>");
        };
        if (r.isComparison)
            h += cell(m.presentA, m.a, m.medA);
        h += cell(m.presentB, m.b, m.medB);
        if (r.isComparison) {
            h += QStringLiteral("<td class='r' style='color:%1;font-weight:600'>").arg(toneColor(m.tone))
                + changeCell(m) + QStringLiteral("</td><td>");
            h += sparkImg(m.sparkA, m.sparkB, toneColor(m.tone));
            h += QStringLiteral("</td>");
        }
        h += QStringLiteral("</tr>");
    }
    h += QStringLiteral("</table>");

    h += QStringLiteral("<h2>") + QObject::tr("Nights in the later or only period") + QStringLiteral("</h2>");
    h += QStringLiteral("<table><tr><th>") + QObject::tr("Date") + QStringLiteral("</th><th class='r'>")
        + QObject::tr("Usage h") + QStringLiteral("</th><th class='r'>AHI</th><th class='r'>")
        + QObject::tr("Leak 95") + QStringLiteral("</th><th class='r'>")
        + QObject::tr("P 95") + QStringLiteral("</th><th>") + QObject::tr("Settings") + QStringLiteral("</th></tr>");
    int listed = 0;
    for (const auto &n : r.b.nights) {
        if (listed >= 90) {
            h += QStringLiteral("<tr><td colspan='6' class='muted'>")
                + QObject::tr("Table trimmed after 90 rows.") + QStringLiteral("</td></tr>");
            break;
        }
        listed++;
        if (!n.hasCpap) {
            h += QStringLiteral("<tr><td>") + fmtDate(n.date) + QStringLiteral("</td><td colspan='5' class='muted'>")
                + QObject::tr("No CPAP data")
                + QStringLiteral("</td></tr>");
            continue;
        }
        h += QStringLiteral("<tr><td>") + fmtDate(n.date) + QStringLiteral("</td><td class='r'>")
            + num(n.hours, 2) + QStringLiteral("</td><td class='r'>") + num(n.ahi, 1)
            + QStringLiteral("</td><td class='r'>") + (n.hasLeak ? num(n.leak95, 1) : QStringLiteral("—"))
            + QStringLiteral("</td><td class='r'>") + (n.hasPressure ? num(n.p95, 1) : QStringLiteral("—"))
            + QStringLiteral("</td><td class='muted'>") + n.pressureSettings.toHtmlEscaped()
            + QStringLiteral("</td></tr>");
    }
    h += QStringLiteral("</table>");

    h += QStringLiteral("<h2>") + QObject::tr("How to read the measures") + QStringLiteral("</h2><p class='muted'>");
    h += QObject::tr("Periods can be different lengths and do not need to sit next to each other. The figures compared are per-night and hours-weighted averages, not period totals, so a longer stretch is not automatically higher. AHI is events per hour of usage, hours-weighted across the period. OA, H, CA, unclassified apneas, RERA and flow limitation are the same kind of index for each event type. CSR and periodic breathing, and large-leak time, are estimated as a percentage of the night. Leak and pressure figures are hours-weighted percentiles. Compliance is the share of nights with data that reach the profile’s usage threshold (usually 4 hours). SpO₂ time under 90% needs oximetry waveforms and may be missing when only summaries are loaded.");
    h += QStringLiteral("</p><p class='muted'>") + r.disclaimer.toHtmlEscaped() + QStringLiteral("</p>");
    h += QStringLiteral("</body></html>");
    return h;
}

QString toMarkdown(const Report &r)
{
    QString s;
    s += r.isComparison ? QStringLiteral("# Period comparison\n\n") : QStringLiteral("# Period report\n\n");
    if (r.demo)
        s += QStringLiteral("**Example / test data — not a real therapy record.**\n\n");
    s += r.disclaimer + QStringLiteral("\n\n");
    if (r.isComparison) {
        s += QStringLiteral("**") + r.a.label + QStringLiteral(":** ") + fmtRange(r.a)
            + QStringLiteral(" — ") + coverageLine(r.a) + QLatin1Char('\n');
    }
    s += QStringLiteral("**") + r.b.label + QStringLiteral(":** ") + fmtRange(r.b)
        + QStringLiteral(" — ") + coverageLine(r.b) + QStringLiteral("\n\n");
    for (const auto &w : r.coverageWarnings)
        s += QStringLiteral("- Warning: ") + w + QLatin1Char('\n');
    s += QStringLiteral("\n## Observations\n\n");
    for (const auto &o : r.observations)
        s += QStringLiteral("### ") + o.title + QStringLiteral("\n\n") + o.text + QStringLiteral("\n\n");
    s += QStringLiteral("## Measures\n\n");
    if (r.isComparison)
        s += QStringLiteral("| Measure | Baseline | Comparison | Change |\n| --- | ---: | ---: | ---: |\n");
    else
        s += QStringLiteral("| Measure | Value |\n| --- | ---: |\n");
    for (const auto &m : r.rows) {
        const int d = decimalsFor(m.id);
        const QString unit = m.unit.isEmpty() ? QString() : (QStringLiteral(" ") + m.unit);
        if (r.isComparison)
            s += QStringLiteral("| ") + m.name + unit + QStringLiteral(" | ")
                + (m.presentA ? num(m.a, d) : QStringLiteral("—")) + QStringLiteral(" | ")
                + (m.presentB ? num(m.b, d) : QStringLiteral("—")) + QStringLiteral(" | ")
                + changeCell(m) + QStringLiteral(" |\n");
        else
            s += QStringLiteral("| ") + m.name + unit + QStringLiteral(" | ")
                + (m.presentB ? num(m.b, d) : QStringLiteral("—")) + QStringLiteral(" |\n");
    }
    return s;
}

QString toCsv(const Report &r)
{
    QString s = QStringLiteral("section,item,unit,period_a,period_b,abs_change,pct_change,tone,median_a,median_b\n");
    auto esc = [](QString x) {
        if (x.contains(QLatin1Char(',')) || x.contains(QLatin1Char('"')))
            return QStringLiteral("\"") + x.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QStringLiteral("\"");
        return x;
    };
    for (const auto &m : r.rows) {
        s += QStringLiteral("metric,") + esc(m.name) + QLatin1Char(',') + esc(m.unit) + QLatin1Char(',')
            + (m.presentA ? num(m.a, 4) : QString()) + QLatin1Char(',')
            + (m.presentB ? num(m.b, 4) : QString()) + QLatin1Char(',')
            + ((m.presentA && m.presentB) ? num(m.absChange, 4) : QString()) + QLatin1Char(',')
            + ((m.presentA && m.presentB) ? num(m.pctChange, 2) : QString()) + QLatin1Char(',')
            + toneKey(m.tone) + QLatin1Char(',')
            + (qIsFinite(m.medA) ? num(m.medA, 4) : QString()) + QLatin1Char(',')
            + (qIsFinite(m.medB) ? num(m.medB, 4) : QString()) + QLatin1Char('\n');
    }
    s += QStringLiteral("\nnight,date,hours,ahi,oa,h,ca,leak95,p95,compliant,settings\n");
    for (const auto &n : r.b.nights) {
        s += QStringLiteral("night_b,") + n.date.toString(Qt::ISODate) + QLatin1Char(',');
        if (!n.hasCpap) { s += QStringLiteral(",,,,,,,,\n"); continue; }
        s += num(n.hours, 3) + QLatin1Char(',') + num(n.ahi, 3) + QLatin1Char(',') + num(n.oa, 3) + QLatin1Char(',')
            + num(n.h, 3) + QLatin1Char(',') + num(n.ca, 3) + QLatin1Char(',') + num(n.leak95, 3) + QLatin1Char(',')
            + num(n.p95, 3) + QLatin1Char(',') + (n.compliant ? QStringLiteral("1") : QStringLiteral("0")) + QLatin1Char(',')
            + esc(n.pressureSettings) + QLatin1Char('\n');
    }
    if (r.isComparison) {
        for (const auto &n : r.a.nights) {
            s += QStringLiteral("night_a,") + n.date.toString(Qt::ISODate) + QLatin1Char(',');
            if (!n.hasCpap) { s += QStringLiteral(",,,,,,,,\n"); continue; }
            s += num(n.hours, 3) + QLatin1Char(',') + num(n.ahi, 3) + QLatin1Char(',') + num(n.oa, 3) + QLatin1Char(',')
                + num(n.h, 3) + QLatin1Char(',') + num(n.ca, 3) + QLatin1Char(',') + num(n.leak95, 3) + QLatin1Char(',')
                + num(n.p95, 3) + QLatin1Char(',') + (n.compliant ? QStringLiteral("1") : QStringLiteral("0")) + QLatin1Char(',')
                + esc(n.pressureSettings) + QLatin1Char('\n');
        }
    }
    return s;
}

bool writePdf(const Report &r, const QString &path, QString *error)
{
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(14, 14, 14, 16), QPageLayout::Millimeter);
    writer.setTitle(r.isComparison ? QObject::tr("OSCAR period comparison") : QObject::tr("OSCAR period report"));
    writer.setCreator(QStringLiteral("OSCAR"));
    // QPdfWriter's default resolution is 1200 dpi. QTextDocument sizes CSS 'pt'
    // against a 96-dpi CSS pixel, so a 1200-dpi paint-rect in pixels shrinks the
    // text to a near-unreadable strip. Lay the document out in typographic points.
    const QSizeF page = writer.pageLayout().paintRect(QPageLayout::Point).size();
    QTextDocument doc;
    doc.setDocumentMargin(0);
    doc.setPageSize(page);
    doc.setHtml(toHtml(r));
    doc.print(&writer);
    if (!QFileInfo::exists(path) || QFileInfo(path).size() < 100) {
        if (error) *error = QObject::tr("The PDF was not written.");
        return false;
    }
    return true;
}

} // namespace PeriodReport

/* Compare tab: side-by-side comparison of two periods
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#include "comparetab.h"

#include "SleepLib/profiles.h"
#include "translation.h"
#ifdef OSCAR_MOBILE
#include "mobile/oscarmobile.h"
#endif

#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QStandardPaths>
#include <QStyle>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QtMath>
#include <functional>

using namespace PeriodReport;

namespace {

enum Preset { P_7, P_14, P_30, P_90, P_MONTH, P_YEAR, P_SETTINGS, P_CUSTOM };

struct Theme {
    bool dark = false;
    QColor bg, card, border, text, muted, colA, colB, better, worse, neutral, info, warnBg, warnBorder, rowAlt, rowSel;
};

Theme themeFor(bool dark)
{
    Theme t;
    t.dark = dark;
    if (dark) {
        t.bg = QColor("#1C1C1E"); t.card = QColor("#2C2C2E"); t.border = QColor("#3A3A3C");
        t.text = QColor("#F2F2F7"); t.muted = QColor("#AEAEB2");
        t.colA = QColor("#98989F"); t.colB = QColor("#0A84FF");
        t.better = QColor("#30D158"); t.worse = QColor("#FF6961"); t.neutral = QColor("#8E8E93"); t.info = QColor("#64D2FF");
        t.warnBg = QColor("#3A2E14"); t.warnBorder = QColor("#B8862B");
        t.rowAlt = QColor("#323234"); t.rowSel = QColor("#0A3D73");
    } else {
        t.bg = QColor("#F2F2F7"); t.card = QColor("#FFFFFF"); t.border = QColor("#E5E5EA");
        t.text = QColor("#1C1C1E"); t.muted = QColor("#6C6C70");
        t.colA = QColor("#8E8E93"); t.colB = QColor("#007AFF");
        t.better = QColor("#1F8A4C"); t.worse = QColor("#C4312B"); t.neutral = QColor("#6C6C70"); t.info = QColor("#0A6BC2");
        t.warnBg = QColor("#FFF6E0"); t.warnBorder = QColor("#E5B54A");
        t.rowAlt = QColor("#F8F8FA"); t.rowSel = QColor("#E3EEFF");
    }
    return t;
}

QColor toneColor(const Theme &t, Tone tone)
{
    switch (tone) {
    case Tone::Better: return t.better;
    case Tone::Worse: return t.worse;
    case Tone::Info: return t.info;
    case Tone::Neutral:
    case Tone::Missing: break;
    }
    return t.neutral;
}

QString toneWord(Tone tone)
{
    switch (tone) {
    case Tone::Better: return QObject::tr("Better");
    case Tone::Worse: return QObject::tr("Worse");
    case Tone::Neutral: return QObject::tr("Similar");
    case Tone::Info: return QObject::tr("Changed");
    case Tone::Missing: return QObject::tr("No data");
    }
    return QString();
}

int decimalsFor(const QString &id)
{
    if (id == QLatin1String("compliance") || id == QLatin1String("tv")) return 0;
    if (id == QLatin1String("usage")) return 2;
    return 1;
}

QString fmt(double v, int d)
{
    if (!qIsFinite(v)) return QStringLiteral("—");
    return QLocale().toString(v, 'f', d);
}

QString fmtDate(const QDate &d) { return QLocale().toString(d, QStringLiteral("d MMM yyyy")); }
QString fmtShort(const QDate &d) { return QLocale().toString(d, QStringLiteral("d MMM")); }

QString rangeText(const PeriodSummary &s)
{
    if (!s.start.isValid()) return QString();
    if (s.start == s.end) return fmtDate(s.start);
    if (s.start.year() == s.end.year())
        return fmtShort(s.start) + QStringLiteral(" – ") + fmtDate(s.end);
    return fmtDate(s.start) + QStringLiteral(" – ") + fmtDate(s.end);
}

QString sectionFor(const QString &id)
{
    static const QHash<QString, QString> map = {
        {"usage", QObject::tr("Usage")}, {"compliance", QObject::tr("Usage")},
        {"ahi", QObject::tr("Events per hour")}, {"oa", QObject::tr("Events per hour")},
        {"h", QObject::tr("Events per hour")}, {"ca", QObject::tr("Events per hour")},
        {"ua", QObject::tr("Events per hour")}, {"rera", QObject::tr("Events per hour")},
        {"fl", QObject::tr("Events per hour")},
        {"csr", QObject::tr("Breathing patterns")}, {"pb", QObject::tr("Breathing patterns")},
        {"leakMed", QObject::tr("Leak")}, {"leak95", QObject::tr("Leak")}, {"largeleak", QObject::tr("Leak")},
        {"pMed", QObject::tr("Pressure")}, {"p95", QObject::tr("Pressure")}, {"pMax", QObject::tr("Pressure")},
        {"epap", QObject::tr("Pressure")}, {"ipap", QObject::tr("Pressure")},
        {"rr", QObject::tr("Breathing")}, {"tv", QObject::tr("Breathing")}, {"mv", QObject::tr("Breathing")},
        {"spo2mean", QObject::tr("Oximetry")}, {"spo2min", QObject::tr("Oximetry")},
        {"spo2below", QObject::tr("Oximetry")}, {"pulse", QObject::tr("Oximetry")},
    };
    return map.value(id, QObject::tr("Other"));
}

QString changeText(const MetricRow &m)
{
    if (!m.presentA || !m.presentB) return QStringLiteral("—");
    const int d = decimalsFor(m.id);
    if (qAbs(m.absChange) < 0.5 * qPow(10.0, -d))
        return QStringLiteral("0");
    const QString arrow = m.absChange > 0 ? QStringLiteral("▲ ") : (m.absChange < 0 ? QStringLiteral("▼ ") : QString());
    const QString sign = m.absChange > 0 ? QStringLiteral("+") : QString();
    QString t = arrow + sign + fmt(m.absChange, d);
    if (qAbs(m.a) > 1e-6)
        t += QStringLiteral("  (") + sign + fmt(m.pctChange, 0) + QStringLiteral("%)");
    return t;
}

// A row that runs a callback when tapped.
class TapFrame : public QFrame
{
public:
    explicit TapFrame(QWidget *parent = nullptr) : QFrame(parent) { setCursor(Qt::PointingHandCursor); }
    std::function<void()> onTap;
protected:
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (onTap && rect().contains(e->position().toPoint())) onTap();
        QFrame::mouseReleaseEvent(e);
    }
};

// Tiny trend line: period A then period B, gaps for missing nights.
class Spark : public QWidget
{
public:
    Spark(const QVector<double> &a, const QVector<double> &b, const QColor &ca, const QColor &cb, QWidget *parent = nullptr)
        : QWidget(parent), m_a(a), m_b(b), m_ca(ca), m_cb(cb)
    {
        setFixedSize(132, 30);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        double mn = 1e18, mx = -1e18;
        int valid = 0;
        for (const auto *v : {&m_a, &m_b})
            for (double x : *v)
                if (qIsFinite(x)) { mn = qMin(mn, x); mx = qMax(mx, x); ++valid; }
        if (valid < 2) return;
        if (mx - mn < 1e-6) { mx += 1; mn -= 1; }
        const int gap = m_a.isEmpty() ? 0 : 6;
        const double w = width() - 4 - gap;
        const int total = m_a.size() + m_b.size();
        if (total < 2) return;
        const double step = w / qMax(1, total - 1);
        auto draw = [&](const QVector<double> &v, double x0, const QColor &c) {
            QPainterPath path;
            bool pen = false;
            for (int i = 0; i < v.size(); ++i) {
                if (!qIsFinite(v[i])) { pen = false; continue; }
                const QPointF pt(x0 + i * step, height() - 3 - (v[i] - mn) / (mx - mn) * (height() - 6));
                if (pen) path.lineTo(pt); else path.moveTo(pt);
                pen = true;
            }
            p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(path);
        };
        draw(m_a, 2, m_ca);
        draw(m_b, 2 + m_a.size() * step + gap, m_cb);
    }
private:
    QVector<double> m_a, m_b;
    QColor m_ca, m_cb;
};

} // namespace

// Night-by-night bar chart: period A, a gap, then period B, with mean and median lines.
class NightChart : public QWidget
{
public:
    explicit NightChart(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(240);
        setMouseTracking(true);
    }
    void setData(const PeriodSummary &a, const PeriodSummary &b, const MetricRow &m, const Theme &t, bool comparison)
    {
        m_a = m.sparkA; m_b = m.sparkB;
        m_datesA.clear(); m_datesB.clear();
        for (const auto &n : a.nights) m_datesA << n.date;
        for (const auto &n : b.nights) m_datesB << n.date;
        if (!comparison) { m_a.clear(); m_datesA.clear(); }
        m_labelA = a.label; m_labelB = b.label;
        m_unit = m.unit; m_dec = decimalsFor(m.id);
        m_meanA = m.presentA ? m.a : qQNaN();
        m_meanB = m.presentB ? m.b : qQNaN();
        m_medA = m.medA; m_medB = m.medB;
        m_t = t;
        update();
    }
protected:
    QRectF plotRect() const { return QRectF(48, 34, width() - 60, height() - 34 - 40); }
    int slotCount() const { return m_a.size() + m_b.size() + (m_a.isEmpty() ? 0 : 2); }
    int slotAt(double x) const
    {
        const QRectF r = plotRect();
        const int n = slotCount();
        if (n <= 0 || x < r.left() || x > r.right()) return -1;
        return int((x - r.left()) / (r.width() / n));
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = plotRect();
        const int n = slotCount();
        QFont small = font(); small.setPointSizeF(small.pointSizeF() * 0.85);
        p.setFont(small);
        if (n <= 0) {
            p.setPen(m_t.muted);
            p.drawText(rect(), Qt::AlignCenter, QObject::tr("No nights to show"));
            return;
        }
        double mn = 1e18, mx = -1e18;
        for (const auto *v : {&m_a, &m_b})
            for (double x : *v)
                if (qIsFinite(x)) { mn = qMin(mn, x); mx = qMax(mx, x); }
        if (mx < mn) { mn = 0; mx = 1; }
        double lo = (mn >= 0 && mn < 0.5 * mx) ? 0.0 : mn - (mx - mn) * 0.15;
        double hi = mx + (mx - lo) * 0.12;
        if (hi - lo < 1e-6) { hi = lo + 1; }
        auto yOf = [&](double v) { return r.bottom() - (v - lo) / (hi - lo) * r.height(); };

        // grid
        p.setPen(QPen(m_t.border, 1));
        for (int i = 0; i <= 4; ++i) {
            const double v = lo + (hi - lo) * i / 4.0;
            const double y = yOf(v);
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            p.setPen(m_t.muted);
            p.drawText(QRectF(0, y - 8, r.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter, fmt(v, hi - lo < 5 ? 1 : 0));
            p.setPen(QPen(m_t.border, 1));
        }

        const double sw = r.width() / n;
        auto drawSeg = [&](const QVector<double> &v, const QVector<QDate> &dates, int first, const QColor &c,
                           double mean, double med, const QString &label) {
            if (v.isEmpty()) return;
            for (int i = 0; i < v.size(); ++i) {
                const double x = r.left() + (first + i) * sw;
                const double bw = qMax(1.5, sw * 0.68);
                const double bx = x + (sw - bw) / 2;
                if (!qIsFinite(v[i])) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(m_t.border);
                    p.drawEllipse(QPointF(bx + bw / 2, r.bottom() - 3), 2, 2);
                    continue;
                }
                const double y = yOf(v[i]);
                QPainterPath bar;
                const double rad = qMin(4.0, bw / 2);
                bar.addRoundedRect(QRectF(bx, y, bw, r.bottom() - y + rad), rad, rad);
                p.save();
                p.setClipRect(QRectF(bx - 1, r.top() - 2, bw + 2, r.bottom() - r.top() + 2));
                QColor fill = c; fill.setAlphaF(m_hover == first + i ? 1.0 : 0.82);
                p.setPen(Qt::NoPen);
                p.setBrush(fill);
                p.drawPath(bar);
                p.restore();
            }
            const double x0 = r.left() + first * sw, x1 = r.left() + (first + v.size()) * sw;
            if (qIsFinite(mean)) {
                p.setPen(QPen(c.darker(m_t.dark ? 70 : 130), 2));
                p.drawLine(QPointF(x0, yOf(mean)), QPointF(x1, yOf(mean)));
            }
            if (qIsFinite(med)) {
                p.setPen(QPen(c.darker(m_t.dark ? 70 : 130), 1.4, Qt::DashLine));
                p.drawLine(QPointF(x0, yOf(med)), QPointF(x1, yOf(med)));
            }
            p.setPen(m_t.muted);
            QString range;
            if (!dates.isEmpty()) range = fmtShort(dates.first()) + QStringLiteral(" – ") + fmtShort(dates.last());
            p.drawText(QRectF(x0, r.bottom() + 4, x1 - x0, 16), Qt::AlignHCenter | Qt::AlignTop,
                       QFontMetrics(small).elidedText(range, Qt::ElideRight, int(x1 - x0)));
            QFont bold = small; bold.setBold(true);
            p.setFont(bold);
            p.setPen(c);
            p.drawText(QRectF(x0, r.bottom() + 20, x1 - x0, 16), Qt::AlignHCenter | Qt::AlignTop,
                       QFontMetrics(bold).elidedText(label, Qt::ElideRight, int(x1 - x0)));
            p.setFont(small);
        };
        drawSeg(m_a, m_datesA, 0, m_t.colA, m_meanA, m_medA, m_labelA);
        drawSeg(m_b, m_datesB, m_a.isEmpty() ? 0 : m_a.size() + 2, m_t.colB, m_meanB, m_medB, m_labelB);

        // legend
        p.setPen(m_t.muted);
        p.drawText(QRectF(r.left(), 4, r.width(), 22), Qt::AlignRight | Qt::AlignVCenter,
                   QObject::tr("Solid line = mean   Dashed line = median   Dots = no data"));
        if (m_hover >= 0) {
            QString tip = hoverText(m_hover);
            if (!tip.isEmpty()) {
                QFont bold = small; bold.setBold(true);
                p.setFont(bold);
                p.setPen(m_t.text);
                p.drawText(QRectF(r.left(), 4, r.width(), 22), Qt::AlignLeft | Qt::AlignVCenter, tip);
            }
        }
    }
    QString hoverText(int slot) const
    {
        const QVector<double> *v = nullptr; const QVector<QDate> *d = nullptr; int i = slot;
        if (slot < m_a.size()) { v = &m_a; d = &m_datesA; }
        else {
            i = slot - (m_a.isEmpty() ? 0 : m_a.size() + 2);
            if (i < 0 || i >= m_b.size()) return QString();
            v = &m_b; d = &m_datesB;
        }
        if (i < 0 || i >= v->size() || i >= d->size()) return QString();
        const double x = v->at(i);
        return fmtDate(d->at(i)) + QStringLiteral(":  ")
               + (qIsFinite(x) ? fmt(x, m_dec) + QLatin1Char(' ') + m_unit : QObject::tr("no data"));
    }
    void mouseMoveEvent(QMouseEvent *e) override { setHover(slotAt(e->position().x())); }
    void mousePressEvent(QMouseEvent *e) override { setHover(slotAt(e->position().x())); }
    void leaveEvent(QEvent *) override { setHover(-1); }
private:
    void setHover(int s) { if (s != m_hover) { m_hover = s; update(); } }
    QVector<double> m_a, m_b;
    QVector<QDate> m_datesA, m_datesB;
    QString m_labelA, m_labelB, m_unit;
    int m_dec = 1;
    double m_meanA = qQNaN(), m_meanB = qQNaN(), m_medA = qQNaN(), m_medB = qQNaN();
    Theme m_t;
    int m_hover = -1;
};

// ---------------------------------------------------------------------------

CompareTab::CompareTab(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("CompareTab"));
    buildUi();
    applyStyle();
}

bool CompareTab::isDark() const
{
    return palette().color(QPalette::Window).lightness() < 128;
}

static QFrame *makeCard(QWidget *parent)
{
    auto *f = new QFrame(parent);
    f->setObjectName(QStringLiteral("card"));
    return f;
}

static QLabel *makeLabel(const QString &text, const char *role, QWidget *parent = nullptr)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(QString::fromLatin1(role));
    l->setWordWrap(true);
    return l;
}

void CompareTab::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(m_scroll);
    QScroller::grabGesture(m_scroll->viewport(), QScroller::TouchGesture);
#ifdef OSCAR_MOBILE
    QScroller::grabGesture(m_scroll->viewport(), QScroller::LeftMouseButtonGesture);
#endif

    auto *page = new QWidget;
    m_page = page;
    page->setObjectName(QStringLiteral("comparePage"));
    m_scroll->setWidget(page);
    m_scroll->viewport()->installEventFilter(this);
    auto *pageLayout = new QHBoxLayout(page);
    pageLayout->setContentsMargins(20, 18, 20, 24);
    auto *column = new QWidget(page);
    column->setMaximumWidth(1180);
    pageLayout->addStretch(0);
    pageLayout->addWidget(column, 1);
    pageLayout->addStretch(0);
    auto *col = new QVBoxLayout(column);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(14);

    col->addWidget(makeLabel(tr("Compare periods"), "pageTitle"));
    col->addWidget(makeLabel(tr("Pick two date ranges of any length. Figures are per-night and hours-weighted, "
                                "so a longer period is not automatically higher. Calculated on this device. Not medical advice."),
                             "pageSub"));

    // Controls card
    auto *controls = makeCard(column);
    auto *cl = new QVBoxLayout(controls);
    cl->setContentsMargins(18, 16, 18, 16);
    cl->setSpacing(12);

    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(makeLabel(tr("Preset"), "fieldLabel"));
    m_preset = new QComboBox(controls);
    m_preset->addItem(tr("Last 7 nights vs the 7 before"));
    m_preset->addItem(tr("Last 14 nights vs the 14 before"));
    m_preset->addItem(tr("Last 30 nights vs the 30 before"));
    m_preset->addItem(tr("Last 90 nights vs the 90 before"));
    m_preset->addItem(tr("This month vs last month"));
    m_preset->addItem(tr("Last 30 nights vs the same dates a year earlier"));
    m_preset->addItem(tr("Before vs after the latest settings change"));
    m_preset->addItem(tr("Custom ranges"));
    m_preset->setMinimumHeight(40);
    presetRow->addWidget(m_preset, 1);
    cl->addLayout(presetRow);

    auto makePeriodBox = [&](const QString &title, bool isA, QDateEdit *&from, QDateEdit *&to, QLabel *&hint) {
        auto *box = new QFrame(controls);
        box->setObjectName(isA ? QStringLiteral("periodA") : QStringLiteral("periodB"));
        auto *g = new QGridLayout(box);
        g->setContentsMargins(14, 10, 14, 10);
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(6);
        auto *t = makeLabel(title, isA ? "periodTitleA" : "periodTitleB");
        g->addWidget(t, 0, 0, 1, 4);
        from = new QDateEdit(box);
        to = new QDateEdit(box);
        for (auto *e : {from, to}) {
            e->setCalendarPopup(true);
            e->setDisplayFormat(QStringLiteral("d MMM yyyy"));
            e->setMinimumHeight(40);
            e->setMinimumWidth(130);
            connect(e, &QDateEdit::dateChanged, this, &CompareTab::datesEdited);
        }
        g->addWidget(makeLabel(tr("From"), "fieldLabel"), 1, 0);
        g->addWidget(from, 1, 1);
        g->addWidget(makeLabel(tr("To"), "fieldLabel"), 1, 2);
        g->addWidget(to, 1, 3);
        hint = makeLabel(QString(), "hint");
        g->addWidget(hint, 2, 0, 1, 4);
        g->setColumnStretch(1, 1);
        g->setColumnStretch(3, 1);
        return box;
    };
    auto *periods = new QHBoxLayout;
    periods->setSpacing(12);
    periods->addWidget(makePeriodBox(tr("A  ·  Baseline"), true, m_aFrom, m_aTo, m_aHint), 1);
    m_swapBtn = new QPushButton(QStringLiteral("⇄"), controls);
    m_swapBtn->setObjectName(QStringLiteral("swapBtn"));
    m_swapBtn->setToolTip(tr("Swap A and B"));
    m_swapBtn->setFixedSize(44, 44);
    periods->addWidget(m_swapBtn, 0, Qt::AlignVCenter);
    periods->addWidget(makePeriodBox(tr("B  ·  Compared with A"), false, m_bFrom, m_bTo, m_bHint), 1);
    cl->addLayout(periods);

    auto *actions = new QHBoxLayout;
    m_status = makeLabel(QString(), "hint");
    actions->addWidget(m_status, 1);
    m_exportBtn = new QToolButton(controls);
    m_exportBtn->setObjectName(QStringLiteral("secondaryBtn"));
    m_exportBtn->setText(tr("Export PDF"));
    m_exportBtn->setPopupMode(QToolButton::MenuButtonPopup);
    m_exportBtn->setMinimumHeight(44);
    auto *menu = new QMenu(m_exportBtn);
    menu->addAction(tr("PDF report"), this, &CompareTab::exportPdf);
    menu->addAction(tr("HTML page"), this, &CompareTab::exportHtml);
    menu->addAction(tr("CSV (spreadsheet)"), this, &CompareTab::exportCsv);
    m_exportBtn->setMenu(menu);
    connect(m_exportBtn, &QToolButton::clicked, this, &CompareTab::exportPdf);
    m_exportBtn->setEnabled(false);
    actions->addWidget(m_exportBtn);
    m_compareBtn = new QPushButton(tr("Compare"), controls);
    m_compareBtn->setObjectName(QStringLiteral("primaryBtn"));
    m_compareBtn->setMinimumHeight(44);
    m_compareBtn->setMinimumWidth(130);
    actions->addWidget(m_compareBtn);
    cl->addLayout(actions);
    col->addWidget(controls);

    m_results = new QWidget(column);
    m_resultsLayout = new QVBoxLayout(m_results);
    m_resultsLayout->setContentsMargins(0, 0, 0, 0);
    m_resultsLayout->setSpacing(14);
    col->addWidget(m_results);
    col->addStretch(1);

    connect(m_preset, qOverload<int>(&QComboBox::activated), this, &CompareTab::applyPreset);
    connect(m_compareBtn, &QPushButton::clicked, this, &CompareTab::runCompare);
    connect(m_swapBtn, &QPushButton::clicked, this, &CompareTab::swapPeriods);

    const QDate today = QDate::currentDate();
    m_settingDates = true;
    setRange(m_bFrom, m_bTo, today.addDays(-6), today);
    setRange(m_aFrom, m_aTo, today.addDays(-13), today.addDays(-7));
    m_settingDates = false;
    updateRangeHints();
}

void CompareTab::applyStyle()
{
    // setStyleSheet() sends PaletteChange/StyleChange events back to us; only rebuild
    // when light/dark mode actually flipped, and never re-enter.
    if (m_styling) return;
    const bool dark = isDark();
    if (m_styledDark == int(dark)) return;
    m_styling = true;
    m_styledDark = int(dark);
    const Theme t = themeFor(dark);
    const qreal base = QApplication::font().pointSizeF() > 0 ? QApplication::font().pointSizeF() : 11;
    auto pt = [&](double f) { return QString::number(base * f, 'f', 1) + QStringLiteral("pt"); };
    QString css;
    QTextStream s(&css);
    s << "#CompareTab, #comparePage { background:" << t.bg.name() << "; }"
      << "#CompareTab QLabel { color:" << t.text.name() << "; background: transparent; }"
      << "QLabel#pageTitle { font-size:" << pt(1.9) << "; font-weight:700; }"
      << "QLabel#pageSub, QLabel#hint, QLabel#muted { color:" << t.muted.name() << "; }"
      << "QLabel#sectionTitle { font-size:" << pt(1.25) << "; font-weight:700; }"
      << "QLabel#groupTitle { color:" << t.muted.name() << "; font-size:" << pt(0.82) << "; font-weight:700; letter-spacing:1px; }"
      << "QLabel#fieldLabel { color:" << t.muted.name() << "; font-weight:600; }"
      << "QLabel#periodTitleA { color:" << t.colA.name() << "; font-weight:700; }"
      << "QLabel#periodTitleB { color:" << t.colB.name() << "; font-weight:700; }"
      << "QLabel#tileName { color:" << t.muted.name() << "; font-size:" << pt(0.85) << "; font-weight:700; }"
      << "QLabel#tileValue { font-size:" << pt(2.0) << "; font-weight:700; }"
      << "QLabel#cardBig { font-size:" << pt(1.5) << "; font-weight:700; }"
      << "QFrame#card { background:" << t.card.name() << "; border:1px solid " << t.border.name() << "; border-radius:14px; }"
      << "QFrame#periodA, QFrame#periodB { background:" << (t.dark ? "#242426" : "#FAFAFC") << "; border:1px solid " << t.border.name() << "; border-radius:12px; }"
      << "QFrame#periodA { border-left:4px solid " << t.colA.name() << "; }"
      << "QFrame#periodB { border-left:4px solid " << t.colB.name() << "; }"
      << "QFrame#warn { background:" << t.warnBg.name() << "; border:1px solid " << t.warnBorder.name() << "; border-radius:10px; }"
      << "QFrame#banner { background:" << (t.dark ? "#3A3014" : "#FFF4D6") << "; border:1px solid #E5B54A; border-radius:10px; }"
      << "QFrame#row { background: transparent; border:none; border-radius:8px; }"
      << "QFrame#rowAlt { background:" << t.rowAlt.name() << "; border:none; border-radius:8px; }"
      << "QFrame#rowSel { background:" << t.rowSel.name() << "; border:none; border-radius:8px; }"
      << "QPushButton#primaryBtn { background:" << t.colB.name() << "; color:white; border:none; border-radius:10px; padding:8px 20px; font-weight:700; }"
      << "QPushButton#primaryBtn:pressed { background:" << t.colB.darker(120).name() << "; }"
      << "QPushButton#swapBtn { background:" << t.card.name() << "; color:" << t.colB.name() << "; border:1px solid " << t.border.name() << "; border-radius:22px; font-size:" << pt(1.3) << "; }"
      << "QToolButton#secondaryBtn { background:" << t.card.name() << "; color:" << t.colB.name() << "; border:1px solid " << t.border.name() << "; border-radius:10px; padding:8px 26px 8px 16px; font-weight:600; }"
      << "QToolButton#secondaryBtn:disabled { color:" << t.muted.name() << "; }"
      << "#CompareTab QComboBox, #CompareTab QDateEdit { background:" << t.card.name() << "; color:" << t.text.name() << "; border:1px solid " << t.border.name() << "; border-radius:8px; padding:4px 10px; }";
    setStyleSheet(css);
    m_styling = false;
}

// Word-wrapped labels make QScrollArea squash the page to the viewport height. Give the
// page the height its layout needs at the current width so it scrolls instead.
void CompareTab::fitPage()
{
    if (!m_page || !m_page->layout()) return;
    m_page->layout()->activate();
    const int w = m_scroll->viewport()->width();
    const int h = m_page->layout()->hasHeightForWidth() ? m_page->layout()->heightForWidth(w)
                                                        : m_page->layout()->sizeHint().height();
    if (h > 0 && m_page->minimumHeight() != h) m_page->setMinimumHeight(h);
}

bool CompareTab::eventFilter(QObject *obj, QEvent *e)
{
    if (m_scroll && obj == m_scroll->viewport() && e->type() == QEvent::Resize)
        QTimer::singleShot(0, this, &CompareTab::fitPage);
    return QWidget::eventFilter(obj, e);
}

void CompareTab::changeEvent(QEvent *e)
{
    if (!m_styling && (e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationFontChange)) {
        const int before = m_styledDark;
        if (e->type() == QEvent::ApplicationFontChange) m_styledDark = -1;
        applyStyle();
        if (m_haveReport && m_styledDark != before) renderReport();
    }
    QWidget::changeEvent(e);
}

void CompareTab::setRange(QDateEdit *from, QDateEdit *to, const QDate &a, const QDate &b)
{
    from->setDate(a);
    to->setDate(b);
}

void CompareTab::updateRangeHints()
{
    auto hint = [](QDateEdit *f, QDateEdit *t) {
        const qint64 n = f->date().daysTo(t->date()) + 1;
        if (n <= 0) return tr("“From” must be on or before “To”.");
        return tr("%n calendar night(s)", "", int(n));
    };
    m_aHint->setText(hint(m_aFrom, m_aTo));
    m_bHint->setText(hint(m_bFrom, m_bTo));
}

void CompareTab::datesEdited()
{
    updateRangeHints();
    if (m_settingDates) return;
    m_preset->setCurrentIndex(P_CUSTOM);
}

void CompareTab::applyPreset(int index)
{
    QDate last = (p_profile ? p_profile->LastDay(MT_CPAP) : QDate());
    if (!last.isValid()) last = QDate::currentDate();
    QDate aFrom, aTo, bFrom, bTo;
    auto lastN = [&](int n) {
        bTo = last; bFrom = last.addDays(-(n - 1));
        aTo = bFrom.addDays(-1); aFrom = aTo.addDays(-(n - 1));
    };
    switch (index) {
    case P_7: lastN(7); break;
    case P_14: lastN(14); break;
    case P_30: lastN(30); break;
    case P_90: lastN(90); break;
    case P_MONTH:
        bFrom = QDate(last.year(), last.month(), 1); bTo = last;
        aFrom = bFrom.addMonths(-1); aTo = bFrom.addDays(-1);
        break;
    case P_YEAR:
        bTo = last; bFrom = last.addDays(-29);
        aFrom = bFrom.addYears(-1); aTo = bTo.addYears(-1);
        break;
    case P_SETTINGS: {
        if (m_changes.isEmpty() && p_profile) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            m_changes = findSettingsChanges(p_profile);
            QApplication::restoreOverrideCursor();
        }
        if (m_changes.isEmpty()) {
            m_status->setText(tr("No settings change was found in your data. Showing the last 30 nights vs the 30 before."));
            lastN(30);
            break;
        }
        const QDate c = m_changes.last().date;
        const QDate first = p_profile ? p_profile->FirstDay(MT_CPAP) : c.addDays(-30);
        aTo = c.addDays(-1);
        aFrom = qMax(first, c.addDays(-30));
        if (m_changes.size() > 1) aFrom = qMax(aFrom, m_changes.at(m_changes.size() - 2).date);
        bFrom = c; bTo = qMin(last, c.addDays(29));
        m_status->setText(tr("Settings changed on %1: %2 → %3")
                              .arg(fmtDate(c), m_changes.last().before, m_changes.last().after));
        break;
    }
    default:
        return; // custom: keep what is there
    }
    m_settingDates = true;
    setRange(m_aFrom, m_aTo, aFrom, aTo);
    setRange(m_bFrom, m_bTo, bFrom, bTo);
    m_settingDates = false;
    updateRangeHints();
    m_preset->setCurrentIndex(index);
    runCompare();
}

void CompareTab::swapPeriods()
{
    const QDate af = m_aFrom->date(), at = m_aTo->date();
    m_settingDates = true;
    setRange(m_aFrom, m_aTo, m_bFrom->date(), m_bTo->date());
    setRange(m_bFrom, m_bTo, af, at);
    m_settingDates = false;
    updateRangeHints();
    m_preset->setCurrentIndex(P_CUSTOM);
    if (m_haveReport && !m_report.demo) runCompare();
}

void CompareTab::activate()
{
    if (!m_dirty) return;
    m_dirty = false;
    m_changes.clear();
    if (!p_profile) return;
    const int idx = m_preset->currentIndex();
    if (idx == P_CUSTOM && m_haveReport) runCompare();
    else applyPreset(idx == P_CUSTOM ? P_7 : idx);
}

void CompareTab::markDirty()
{
    m_dirty = true;
    if (isVisible()) activate();
}

void CompareTab::clear()
{
    m_haveReport = false;
    m_report = Report();
    m_changes.clear();
    m_dirty = true;
    m_exportBtn->setEnabled(false);
    m_status->clear();
    clearResults();
}

void CompareTab::runCompare()
{
    if (!p_profile) {
        m_status->setText(tr("Open a profile with CPAP data first."));
        return;
    }
    if (m_aFrom->date() > m_aTo->date() || m_bFrom->date() > m_bTo->date()) {
        m_status->setText(tr("Each period needs a “From” date on or before its “To” date."));
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto A = summarise(p_profile, m_aFrom->date(), m_aTo->date(), tr("A · Baseline"));
    const auto B = summarise(p_profile, m_bFrom->date(), m_bTo->date(), tr("B · Compared"));
    m_report = compare(A, B);
    QApplication::restoreOverrideCursor();
    m_haveReport = true;
    if (m_preset->currentIndex() != P_SETTINGS) m_status->clear();
    renderReport();
}

void CompareTab::showExample(bool unequal)
{
    const Report demo = unequal ? makeDemoUnequalComparison() : makeDemoComparison();
    PeriodSummary A = demo.a, B = demo.b;
    A.label = tr("A · Baseline");
    B.label = tr("B · Compared");
    m_report = compare(A, B);
    m_report.demo = true;
    m_haveReport = true;
    m_dirty = false;
    m_settingDates = true;
    setRange(m_aFrom, m_aTo, m_report.a.start, m_report.a.end);
    setRange(m_bFrom, m_bTo, m_report.b.start, m_report.b.end);
    m_settingDates = false;
    updateRangeHints();
    m_preset->setCurrentIndex(P_CUSTOM);
    renderReport();
}

void CompareTab::clearResults()
{
    m_rowWidgets.clear();
    m_chart = nullptr;
    m_chartMetric = nullptr;
    while (QLayoutItem *it = m_resultsLayout->takeAt(0)) {
        if (QWidget *w = it->widget()) w->deleteLater();
        else if (QLayout *l = it->layout()) {
            while (QLayoutItem *c = l->takeAt(0)) { if (c->widget()) c->widget()->deleteLater(); delete c; }
        }
        delete it;
    }
    QTimer::singleShot(0, this, &CompareTab::fitPage);
}

QWidget *CompareTab::summaryCard(const PeriodSummary &s, bool isA)
{
    const Theme t = themeFor(isDark());
    auto *card = makeCard(m_results);
    card->setStyleSheet(QStringLiteral("QFrame#card { border-top: 4px solid %1; }").arg((isA ? t.colA : t.colB).name()));
    auto *g = new QGridLayout(card);
    g->setContentsMargins(18, 14, 18, 14);
    g->setVerticalSpacing(4);
    auto *title = makeLabel(s.label, isA ? "periodTitleA" : "periodTitleB");
    g->addWidget(title, 0, 0, 1, 3);
    auto *range = makeLabel(rangeText(s), "cardBig");
    g->addWidget(range, 1, 0, 1, 3);
    auto stat = [&](int col, const QString &value, const QString &label) {
        auto *v = makeLabel(value, "sectionTitle");
        auto *l = makeLabel(label, "muted");
        g->addWidget(v, 2, col);
        g->addWidget(l, 3, col);
    };
    stat(0, QStringLiteral("%1/%2").arg(s.nightsWithData).arg(s.calendarNights), tr("nights with data"));
    stat(1, fmt(s.meanHours, 1) + QStringLiteral(" h"), tr("mean usage"));
    stat(2, s.nightsWithData ? fmt(s.compliancePct, 0) + QStringLiteral("%") : QStringLiteral("—"), tr("nights ≥ %1 h").arg(QLocale().toString((p_profile && p_profile->cpap) ? p_profile->cpap->complianceHours() : 4.0)));
    QString mach = s.machines.join(QStringLiteral(", "));
    if (!s.typicalSettings.isEmpty())
        mach += (mach.isEmpty() ? QString() : QStringLiteral("  ·  ")) + s.typicalMode + QLatin1Char(' ') + s.typicalSettings;
    if (!mach.isEmpty()) {
        auto *m = makeLabel(mach, "muted");
        g->addWidget(m, 4, 0, 1, 3);
    }
    return card;
}

QWidget *CompareTab::headlineTile(const MetricRow &m)
{
    const Theme t = themeFor(isDark());
    auto *card = new TapFrame(m_results);
    card->setObjectName(QStringLiteral("card"));
    const QString id = m.id;
    card->onTap = [this, id] { selectMetric(id); };
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 12, 16, 12);
    v->setSpacing(2);
    v->addWidget(makeLabel(m.name.toUpper(), "tileName"));
    const int d = decimalsFor(m.id);
    auto *val = makeLabel(QStringLiteral("%1 <span style='font-size:60%;font-weight:400;color:%2'>%3</span>")
                              .arg(m.presentB ? fmt(m.b, d) : QStringLiteral("—"), t.muted.name(), m.unit.toHtmlEscaped()),
                          "tileValue");
    val->setTextFormat(Qt::RichText);
    v->addWidget(val);
    v->addWidget(makeLabel(tr("A %1   ·   median %2 → %3")
                               .arg(m.presentA ? fmt(m.a, d) : QStringLiteral("—"),
                                    fmt(m.medA, d), fmt(m.medB, d)),
                           "muted"));
    const QColor c = toneColor(t, m.tone);
    auto *chip = new QLabel(changeText(m) + QStringLiteral("  ·  ") + toneWord(m.tone), card);
    QColor bgc = c; bgc.setAlphaF(t.dark ? 0.25 : 0.12);
    chip->setStyleSheet(QStringLiteral("QLabel { color:%1; background: rgba(%2,%3,%4,%5); border-radius:9px; padding:3px 9px; font-weight:700; }")
                            .arg(c.name()).arg(bgc.red()).arg(bgc.green()).arg(bgc.blue()).arg(bgc.alphaF()));
    auto *chipRow = new QHBoxLayout;
    chipRow->addWidget(chip);
    chipRow->addStretch(1);
    v->addSpacing(4);
    v->addLayout(chipRow);
    return card;
}

QWidget *CompareTab::measuresCard()
{
    const Theme t = themeFor(isDark());
    auto *card = makeCard(m_results);
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(14, 14, 14, 14);
    v->setSpacing(2);
    auto *head = new QHBoxLayout;
    head->addWidget(makeLabel(tr("All measures"), "sectionTitle"), 1);
    head->addWidget(makeLabel(tr("Tap a row to chart it night by night"), "hint"));
    v->addLayout(head);
    v->addSpacing(4);

    const int wNum = 84, wChange = 150, wTone = 70;
    auto addCols = [&](QHBoxLayout *h, const QStringList &cells, const QList<int> &widths, const QStringList &roles) {
        for (int i = 0; i < cells.size(); ++i) {
            auto *l = makeLabel(cells[i], roles.value(i, "muted").toLatin1().constData());
            l->setWordWrap(false);
            if (i == 0) { h->addWidget(l, 1); continue; }
            l->setFixedWidth(widths[i]);
            l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            h->addWidget(l);
        }
    };
    {
        auto *hdr = new QFrame(card);
        hdr->setObjectName(QStringLiteral("row"));
        auto *h = new QHBoxLayout(hdr);
        h->setContentsMargins(10, 4, 10, 4);
        addCols(h, {tr("MEASURE"), tr("A MEAN"), tr("A MEDIAN"), tr("B MEAN"), tr("B MEDIAN"), tr("CHANGE B vs A"), QString()},
                {0, wNum, wNum, wNum, wNum, wChange, wTone},
                {"groupTitle", "groupTitle", "groupTitle", "groupTitle", "groupTitle", "groupTitle", "groupTitle"});
        h->addSpacing(140);
        v->addWidget(hdr);
    }

    QString lastSection;
    int i = 0;
    for (const auto &m : m_report.rows) {
        const QString sec = sectionFor(m.id);
        if (sec != lastSection) {
            auto *g = makeLabel(sec.toUpper(), "groupTitle");
            g->setContentsMargins(10, 10, 0, 2);
            v->addWidget(g);
            lastSection = sec;
            i = 0;
        }
        auto *row = new TapFrame(card);
        const bool alt = (i++ % 2) == 1;
        row->setObjectName(m.id == m_selectedMetric ? QStringLiteral("rowSel") : (alt ? QStringLiteral("rowAlt") : QStringLiteral("row")));
        row->setProperty("metricId", m.id);
        row->setProperty("alt", alt);
        row->setMinimumHeight(42);
        const QString id = m.id;
        row->onTap = [this, id] { selectMetric(id); };
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(10, 4, 10, 4);
        h->setSpacing(8);
        const int d = decimalsFor(m.id);
        auto *name = new QLabel(QStringLiteral("%1 <span style='color:%2'>%3</span>")
                                    .arg(m.name.toHtmlEscaped(), t.muted.name(), m.unit.toHtmlEscaped()), row);
        name->setTextFormat(Qt::RichText);
        h->addWidget(name, 1);
        auto num = [&](const QString &text, int w, const QColor &c, bool bold) {
            auto *l = new QLabel(text, row);
            l->setFixedWidth(w);
            l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            l->setStyleSheet(QStringLiteral("color:%1;%2").arg(c.name(), bold ? QStringLiteral("font-weight:700;") : QString()));
            h->addWidget(l);
        };
        num(m.presentA ? fmt(m.a, d) : QStringLiteral("—"), wNum, t.text, false);
        num(fmt(m.medA, d), wNum, t.muted, false);
        num(m.presentB ? fmt(m.b, d) : QStringLiteral("—"), wNum, t.text, true);
        num(fmt(m.medB, d), wNum, t.muted, false);
        const QColor c = toneColor(t, m.tone);
        num(changeText(m), wChange, c, true);
        num(toneWord(m.tone), wTone, c, false);
        h->addSpacing(8);
        h->addWidget(new Spark(m.sparkA, m.sparkB, t.colA, t.colB, row));
        v->addWidget(row);
        m_rowWidgets << row;
    }
    v->addSpacing(6);
    v->addWidget(makeLabel(tr("Means are hours-weighted across nights with data; medians are the middle night. "
                              "Green = B looks better for that measure, red = worse, grey = a small or noisy change, "
                              "blue = changed but not scored as better or worse. Trend: grey = A, blue = B."),
                           "hint"));
    return card;
}

QWidget *CompareTab::chartCard()
{
    auto *card = makeCard(m_results);
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 14, 16, 14);
    auto *head = new QHBoxLayout;
    head->addWidget(makeLabel(tr("Night by night"), "sectionTitle"), 1);
    m_chartMetric = new QComboBox(card);
    m_chartMetric->setMinimumHeight(40);
    for (const auto &m : m_report.rows) m_chartMetric->addItem(m.name, m.id);
    head->addWidget(m_chartMetric);
    v->addLayout(head);
    m_chart = new NightChart(card);
    v->addWidget(m_chart);
    connect(m_chartMetric, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        selectMetric(m_chartMetric->itemData(i).toString());
    });
    return card;
}

QWidget *CompareTab::observationsCard()
{
    const Theme t = themeFor(isDark());
    auto *card = makeCard(m_results);
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 14, 16, 14);
    v->setSpacing(8);
    v->addWidget(makeLabel(tr("Observations"), "sectionTitle"));
    v->addWidget(makeLabel(tr("Simple rules calculated on this device, not a clinical opinion."), "hint"));
    for (const auto &o : m_report.observations) {
        QColor c = t.info;
        if (o.severity == QLatin1String("attention")) c = t.worse;
        else if (o.severity == QLatin1String("improvement")) c = t.better;
        else if (o.severity == QLatin1String("coverage")) c = t.warnBorder;
        auto *f = new QFrame(card);
        f->setObjectName(QStringLiteral("obs"));
        QColor bgc = c; bgc.setAlphaF(t.dark ? 0.16 : 0.07);
        f->setStyleSheet(QStringLiteral("QFrame#obs { background: rgba(%1,%2,%3,%4); border:none; border-left:4px solid %5; border-radius:8px; }")
                             .arg(bgc.red()).arg(bgc.green()).arg(bgc.blue()).arg(bgc.alphaF()).arg(c.name()));
        auto *fl = new QVBoxLayout(f);
        fl->setContentsMargins(12, 8, 12, 8);
        auto *tt = makeLabel(o.title, "body");
        tt->setStyleSheet(QStringLiteral("font-weight:700;"));
        fl->addWidget(tt);
        fl->addWidget(makeLabel(o.text, "body"));
        v->addWidget(f);
    }
    return card;
}

void CompareTab::renderReport()
{
    clearResults();
    if (!m_haveReport) return;
    m_exportBtn->setEnabled(true);
    const Theme t = themeFor(isDark());

    if (m_report.demo) {
        auto *b = new QFrame(m_results);
        b->setObjectName(QStringLiteral("banner"));
        auto *bl = new QVBoxLayout(b);
        bl->setContentsMargins(14, 10, 14, 10);
        bl->addWidget(makeLabel(tr("<b>Example data.</b> These figures are made up to show the layout. They are not a real therapy record."), "body"));
        m_resultsLayout->addWidget(b);
    }

    auto *sums = new QHBoxLayout;
    sums->setSpacing(14);
    sums->addWidget(summaryCard(m_report.a, true), 1);
    sums->addWidget(summaryCard(m_report.b, false), 1);
    m_resultsLayout->addLayout(sums);

    for (const auto &w : m_report.coverageWarnings) {
        auto *f = new QFrame(m_results);
        f->setObjectName(QStringLiteral("warn"));
        auto *fl = new QHBoxLayout(f);
        fl->setContentsMargins(12, 8, 12, 8);
        fl->addWidget(makeLabel(QStringLiteral("⚠︎  ") + w, "body"));
        m_resultsLayout->addWidget(f);
    }

    // Headline tiles
    QStringList ids = {QStringLiteral("ahi"), QStringLiteral("usage"), QStringLiteral("leak95"), QStringLiteral("p95")};
    const QStringList fallback = {QStringLiteral("compliance"), QStringLiteral("oa"), QStringLiteral("pMed"), QStringLiteral("spo2mean")};
    QList<const MetricRow *> tiles;
    auto find = [&](const QString &id) -> const MetricRow * {
        for (const auto &m : m_report.rows) if (m.id == id) return &m;
        return nullptr;
    };
    for (const auto &id : ids) if (auto *m = find(id)) tiles << m;
    for (const auto &id : fallback) if (tiles.size() < 4) if (auto *m = find(id)) tiles << m;
    if (!tiles.isEmpty()) {
        auto *g = new QGridLayout;
        g->setSpacing(14);
        const int cols = tiles.size() >= 4 ? 4 : tiles.size();
        for (int i = 0; i < tiles.size(); ++i) {
            g->addWidget(headlineTile(*tiles[i]), i / cols, i % cols);
            g->setColumnStretch(i % cols, 1);
        }
        m_resultsLayout->addLayout(g);
    }

    if (m_report.rows.isEmpty()) {
        auto *card = makeCard(m_results);
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(18, 16, 18, 16);
        cl->addWidget(makeLabel(tr("No CPAP data in either period. Pick other dates, or import your data card first."), "body"));
        m_resultsLayout->addWidget(card);
        return;
    }

    bool selectedPresent = false;
    for (const auto &m : m_report.rows) if (m.id == m_selectedMetric) selectedPresent = true;
    if (!selectedPresent) m_selectedMetric = m_report.rows.first().id;

    m_resultsLayout->addWidget(chartCard());
    m_resultsLayout->addWidget(measuresCard());
    m_resultsLayout->addWidget(observationsCard());
    auto *disc = makeLabel(m_report.disclaimer, "hint");
    disc->setContentsMargins(4, 0, 4, 0);
    m_resultsLayout->addWidget(disc);
    Q_UNUSED(t);
    selectMetric(m_selectedMetric);
    QTimer::singleShot(0, this, &CompareTab::fitPage);
}

void CompareTab::selectMetric(const QString &id)
{
    const MetricRow *row = nullptr;
    for (const auto &m : m_report.rows) if (m.id == id) row = &m;
    if (!row) return;
    m_selectedMetric = id;
    if (m_chart) m_chart->setData(m_report.a, m_report.b, *row, themeFor(isDark()), m_report.isComparison);
    if (m_chartMetric) {
        const int i = m_chartMetric->findData(id);
        if (i >= 0) m_chartMetric->setCurrentIndex(i);
    }
    for (QWidget *w : m_rowWidgets) {
        const bool sel = w->property("metricId").toString() == id;
        const QString name = sel ? QStringLiteral("rowSel") : (w->property("alt").toBool() ? QStringLiteral("rowAlt") : QStringLiteral("row"));
        if (w->objectName() != name) {
            w->setObjectName(name);
            w->style()->unpolish(w);
            w->style()->polish(w);
        }
    }
}

// ---- Export ----

QString CompareTab::exportBaseName() const
{
    return QStringLiteral("OSCAR-compare-%1-to-%2_vs_%3-to-%4")
        .arg(m_report.a.start.toString(Qt::ISODate), m_report.a.end.toString(Qt::ISODate),
             m_report.b.start.toString(Qt::ISODate), m_report.b.end.toString(Qt::ISODate));
}

QString CompareTab::exportPath(const QString &suffix, const QString &filter)
{
#ifdef OSCAR_MOBILE
    Q_UNUSED(filter);
    QDir dir(OscarMobile::documentsPath() + QStringLiteral("/Reports"));
    dir.mkpath(QStringLiteral("."));
    return dir.filePath(exportBaseName() + suffix);
#else
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QFileDialog::getSaveFileName(this, tr("Save comparison"), folder + QLatin1Char('/') + exportBaseName() + suffix,
                                        filter, nullptr, nativeDialogOption());
#endif
}

void CompareTab::finishExport(const QString &path)
{
#ifdef OSCAR_MOBILE
    m_status->setText(tr("Saved to On My iPad › OSCAR › Reports."));
    OscarMobile::shareFile(this, path);
#else
    m_status->setText(tr("Saved %1").arg(QDir::toNativeSeparators(path)));
#endif
}

void CompareTab::exportPdf()
{
    if (!m_haveReport) return;
    const QString path = exportPath(QStringLiteral(".pdf"), tr("PDF files (*.pdf)"));
    if (path.isEmpty()) return;
    QString err;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = writePdf(m_report, path, &err);
    QApplication::restoreOverrideCursor();
    if (!ok) { m_status->setText(err); return; }
    finishExport(path);
}

static bool writeText(const QString &path, const QString &text)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

void CompareTab::exportHtml()
{
    if (!m_haveReport) return;
    const QString path = exportPath(QStringLiteral(".html"), tr("HTML files (*.html)"));
    if (path.isEmpty()) return;
    if (!writeText(path, toHtml(m_report))) { m_status->setText(tr("Could not write %1").arg(path)); return; }
    finishExport(path);
}

void CompareTab::exportCsv()
{
    if (!m_haveReport) return;
    const QString path = exportPath(QStringLiteral(".csv"), tr("CSV files (*.csv)"));
    if (path.isEmpty()) return;
    if (!writeText(path, toCsv(m_report))) { m_status->setText(tr("Could not write %1").arg(path)); return; }
    finishExport(path);
}

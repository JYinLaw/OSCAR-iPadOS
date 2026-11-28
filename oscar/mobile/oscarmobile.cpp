/* OSCAR for iPadOS / mobile platform helpers (portable part)
 *
 * Copyright (c) 2026 The OSCAR Team
 *
 * This file is subject to the terms and conditions of the GNU General Public
 * License. See the file COPYING in the main directory of the source code
 * for more details. */

#include "oscarmobile.h"

#include <functional>

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDebug>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QScroller>
#include <QScrollerProperties>
#include <QStandardPaths>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>
#include <QDesktopServices>

namespace OscarMobile {

static const char *DataFolderName = "OSCAR_Data";
static const char *ImportsFolderName = "SD Card Imports";

QString documentsPath()
{
    return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
}

QString dataFolder()
{
    return documentsPath() + "/" + DataFolderName;
}

QString importsFolder()
{
    return documentsPath() + "/" + ImportsFolderName;
}

QString resolveDataFolder(const QString &recorded)
{
    // Settings keep an absolute path, but the sandbox container (and so the path to
    // Documents) changes when the app is reinstalled or re-signed. Keep the part below
    // ".../Documents/" and put it back under the current Documents folder.
    if (!recorded.isEmpty()) {
        const QString marker = "/Documents/";
        const int at = recorded.indexOf(marker);
        if (at >= 0) {
            const QString relative = recorded.mid(at + marker.size());
            const QString candidate = QDir::cleanPath(documentsPath() + "/" + relative);
            if (!relative.isEmpty() && candidate.startsWith(documentsPath() + "/") && QDir(candidate).exists())
                return candidate;
        }
    }
    return dataFolder();
}

static bool entryNamed(const QDir &dir, const QString &name, bool wantDir)
{
    const auto flags = QDir::NoDotAndDotDot | QDir::Hidden | (wantDir ? QDir::Dirs : (QDir::Files | QDir::Dirs));
    for (const QFileInfo &fi : dir.entryInfoList(QStringList{name}, flags)) {
        if (fi.fileName().compare(name, Qt::CaseInsensitive) != 0)
            continue;
        return wantDir ? fi.isDir() : true;
    }
    // QDir's name filter is case-sensitive on some volumes; fall back to a full listing.
    for (const QFileInfo &fi : dir.entryInfoList(flags)) {
        if (fi.fileName().compare(name, Qt::CaseInsensitive) == 0)
            return wantDir ? fi.isDir() : true;
    }
    return false;
}

bool looksLikeCpapCard(const QString &path)
{
    if (path.isEmpty())
        return false;
    const QDir dir(path);
    if (!dir.exists())
        return false;
    // ResMed (AirSense 10/11, etc.): DATALOG/, STR.edf, Identification.json
    // Philips: P-Series/; several others also use a DATALOG folder.
    if (entryNamed(dir, QStringLiteral("DATALOG"), true))
        return true;
    if (entryNamed(dir, QStringLiteral("STR.edf"), false))
        return true;
    if (entryNamed(dir, QStringLiteral("Identification.json"), false))
        return true;
    if (entryNamed(dir, QStringLiteral("Identification.crc"), false))
        return true;
    if (entryNamed(dir, QStringLiteral("P-Series"), true))
        return true;
    return false;
}

QStringList candidateCardFolders()
{
    QStringList result;
    const QString docs = QDir::cleanPath(documentsPath());
    const QString data = QDir::cleanPath(dataFolder());
    const QString imports = QDir::cleanPath(importsFolder());
    const QString dataImports = QDir::cleanPath(data + "/SD Card Imports");

    auto add = [&](const QString &path) {
        const QString clean = QDir::cleanPath(path);
        if (clean.isEmpty() || result.contains(clean))
            return;
        if (clean == data)
            return;                     // never offer OSCAR's own data folder as a card
        if (looksLikeCpapCard(clean))
            result.append(clean);
    };

    std::function<void(const QString &, int)> addChildren;
    addChildren = [&](const QString &parent, int depth) {
        if (depth < 0 || !QDir(parent).exists())
            return;
        const QFileInfoList entries = QDir(parent).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        for (const QFileInfo &fi : entries) {
            const QString path = QDir::cleanPath(fi.absoluteFilePath());
            if (path == data)
                continue;
            add(path);
            if (depth > 0 && !looksLikeCpapCard(path))
                addChildren(path, depth - 1);
        }
    };

    // Prefer folders the user (or the picker) copied in for import, newest first.
    addChildren(imports, 1);
    add(imports);
    addChildren(dataImports, 1);
    add(dataImports);
    // Folders copied to the app's Documents root with the Files app (but not OSCAR_Data).
    {
        const QFileInfoList entries = QDir(docs).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        for (const QFileInfo &fi : entries) {
            const QString path = QDir::cleanPath(fi.absoluteFilePath());
            if (path == data || path == imports)
                continue;
            add(path);
            if (!looksLikeCpapCard(path))
                addChildren(path, 0);
        }
    }
    add(docs);                          // SD card contents copied straight into Documents
    return result;
}

#ifndef Q_OS_IOS
// Desktop simulation builds (CONFIG+=oscar_mobile_sim): no document picker, use Qt's dialogs.
QString pickCardFolder(QWidget *parent, const QString &title)
{
    return QFileDialog::getExistingDirectory(parent, title, documentsPath(),
                                             QFileDialog::ShowDirsOnly | QFileDialog::DontUseNativeDialog);
}

QString pickFile(QWidget *parent, const QString &title, const QString &filter)
{
    return QFileDialog::getOpenFileName(parent, title, documentsPath(), filter, nullptr,
                                        QFileDialog::DontUseNativeDialog);
}

void shareFile(QWidget *parent, const QString &path)
{
    Q_UNUSED(parent)
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
#endif

void restartApp(QWidget *parent)
{
    QMessageBox::information(parent, QObject::tr("Restart OSCAR"),
        QObject::tr("OSCAR needs to restart to finish this change, and iPadOS does not let apps "
                    "restart themselves.") + "\n\n" +
        QObject::tr("OSCAR will now close. Tap the OSCAR icon to open it again."));
    QCoreApplication::exit(0);
}

////////////////////////////////////////////////////////////////////////////////////////////
// Touch support
////////////////////////////////////////////////////////////////////////////////////////////

static bool containsGraphView(QWidget *w)
{
    // gGraphView does its own drag handling (selection, panning, graph reordering);
    // kinetic scrolling on a parent would steal those drags.
    for (QWidget *child : w->findChildren<QWidget *>()) {
        if (child->inherits("gGraphView"))
            return true;
    }
    return false;
}

static void setupKinetic(QAbstractScrollArea *area)
{
    if (!area || area->property("oscarKinetic").toBool())
        return;
    if (area->inherits("gGraphView") || containsGraphView(area))
        return;
    area->setProperty("oscarKinetic", true);

    if (auto *view = qobject_cast<QAbstractItemView *>(area)) {
        view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    }
    QScroller::grabGesture(area->viewport(), QScroller::TouchGesture);
    QScrollerProperties props = QScroller::scroller(area->viewport())->scrollerProperties();
    props.setScrollMetric(QScrollerProperties::OvershootDragResistanceFactor, 0.5);
    props.setScrollMetric(QScrollerProperties::OvershootScrollDistanceFactor, 0.1);
    props.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy,
                          QVariant::fromValue(QScrollerProperties::OvershootAlwaysOff));
    props.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy,
                          QVariant::fromValue(QScrollerProperties::OvershootAlwaysOff));
    QScroller::scroller(area->viewport())->setScrollerProperties(props);
}

void enableKineticScrolling(QWidget *root)
{
    if (!root) return;
    if (auto *area = qobject_cast<QAbstractScrollArea *>(root))
        setupKinetic(area);
    for (QAbstractScrollArea *area : root->findChildren<QAbstractScrollArea *>())
        setupKinetic(area);
}

//! Application wide filter: long press = right click, and kinetic scrolling for every
//! scroll area as it is polished (covers dialogs created later, too).
class TouchFilter : public QObject
{
public:
    explicit TouchFilter(QObject *parent) : QObject(parent)
    {
        m_timer.setSingleShot(true);
        m_timer.setInterval(550);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this]() { fire(); });
    }

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Polish:
            if (auto *area = qobject_cast<QAbstractScrollArea *>(obj)) {
                // Defer: children (e.g. a gGraphView in a scroll area) may not exist yet.
                QPointer<QAbstractScrollArea> guard(area);
                QTimer::singleShot(0, this, [guard]() { if (guard) setupKinetic(guard); });
            }
            break;
        case QEvent::MouseButtonPress: {
            auto *me = static_cast<QMouseEvent *>(event);
            if (!obj->isWidgetType() || me->button() != Qt::LeftButton)
                break;
            // Mouse events propagate to parents and pass through this filter once per
            // widget; only the first (deepest) receiver of a press counts.
            if (me->timestamp() == m_pressTime && m_timer.isActive())
                break;
            m_pressTime = me->timestamp();
            m_target = static_cast<QWidget *>(obj);
            m_globalPos = me->globalPosition().toPoint();
            m_localPos = me->position().toPoint();
            m_fired = false;
            m_menuShown = false;
            m_timer.start();
            break;
        }
        case QEvent::MouseMove:
            if (m_timer.isActive()) {
                auto *me = static_cast<QMouseEvent *>(event);
                if ((me->globalPosition().toPoint() - m_globalPos).manhattanLength() > 14)
                    m_timer.stop();
            }
            break;
        case QEvent::MouseButtonRelease:
            m_timer.stop();
            if (m_fired) {
                m_fired = false;
                if (m_menuShown) {
                    m_menuShown = false;
                    return true;        // the long press opened a menu: it is not also a tap
                }
            }
            break;
        default:
            break;
        }
        return QObject::eventFilter(obj, event);
    }

private:
    void fire()
    {
        m_fired = true;
        if (!m_target)
            return;
        QContextMenuEvent cme(QContextMenuEvent::Mouse, m_localPos, m_globalPos);
        QCoreApplication::sendEvent(m_target, &cme);
        m_menuShown = cme.isAccepted();
    }

    QTimer m_timer;
    QPointer<QWidget> m_target;
    QPoint m_globalPos, m_localPos;
    quint64 m_pressTime = 0;
    bool m_fired = false;
    bool m_menuShown = false;
};

void applyTouchDefaults(QApplication &app)
{
    // Finger-sized scroll bars, menu rows, list rows and check boxes. Kept small enough
    // that OSCAR's dense desktop layouts still fit on an 11" iPad in landscape.
    app.setStyleSheet(app.styleSheet() + QStringLiteral(
        "QScrollBar:vertical { width: 20px; }"
        "QScrollBar:horizontal { height: 20px; }"
        "QScrollBar::handle:vertical { min-height: 44px; }"
        "QScrollBar::handle:horizontal { min-width: 44px; }"
        "QMenu::item { padding: 9px 28px 9px 22px; }"
        "QMenuBar::item { padding: 8px 12px; }"
        "QAbstractItemView::item { min-height: 30px; }"
        "QCheckBox::indicator, QRadioButton::indicator { width: 24px; height: 24px; }"
        "QPushButton, QToolButton, QComboBox { min-height: 30px; }"
        "QTabBar::tab { min-height: 34px; padding: 0px 14px; }"
    ));
    app.setAttribute(Qt::AA_SynthesizeMouseForUnhandledTouchEvents, true);
    app.setDoubleClickInterval(350);
    app.setStartDragDistance(14);       // a finger wobbles more than a mouse
    app.installEventFilter(new TouchFilter(&app));
}

} // namespace OscarMobile

// SPDX-License-Identifier: GPL-2.0-only
// Based on OVERKLOC/window-dock. Modified by Alec-colin and contributors, 2026-12-29.
#include "windows.hpp"
#include "dock-tools.hpp"
#include "release-version.hpp"
#include <QComboBox>
#include <QFileIconProvider>
#include <QFormLayout>
#include <QTabWidget>
#include <QStyle>
#include <QShortcut>
#include <QKeyEvent>
#include <QInputDialog>
#include <QMenu>
#include <QFileDialog>
#include <QSet>
#include <QSpinBox>
#include <QScreen>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("Alec-colin and contributors")
MODULE_EXPORT const char *obs_module_name(void) {
    return "Window Dock Renewed";
}
MODULE_EXPORT const char *obs_module_description(void) {
    return "Embed interactive application windows in OBS docks.";
}

// A named namespace keeps MSVC's type names independent of the checkout path.
namespace window_dock {
using namespace win;
constexpr auto file = "docks.json";
constexpr auto preferences = "manager.json";

class Manager final : public QDialog {
    QList<QPointer<Surface>> docks, rows;
    QList<Target> choices;
    DockTable *saved;
    QTableWidget *picker;
    QLineEdit *pattern;
    QCheckBox *notifyLoss, *launch;
    QSpinBox *customMargin, *trim, *delay;
    QWidget *advanced;
    QPushButton *expand, *highlight, *diagnostics;
    QComboBox *profiles;
    QJsonObject layouts;
    QString launchPath;
    bool copyLocked = false, started = false;
    QPointer<QLabel> toast;
    QSet<Surface *> connected;
    struct Binding {
        QPointer<Surface> dock;
        int action;
        QByteArray key;
    };
    QHash<obs_hotkey_id, Binding> keys;
    QLineEdit *search, *name;
    QComboBox *reconnect;
    QTabWidget *pages;
    QSpinBox *margin;
    QCheckBox *alphabetical;
    int lastTab = 1;
    QPushButton *create, *edit, *showDock, *more, *disconnectBtn, *cancel;
    QPushButton *reconnectAllBtn, *importNew, *importSaved, *exportSaved;
    QLabel *message, *empty;
    QPointer<Surface> editing;
    QString suggestedName;
    QHash<QString, QIcon> icons;
    QTimer clock;
    bool valid = true;
    int ticks = 0;

    Surface *current() const { return rows.value(saved->currentRow()); }
    void savePreferences() {
        if (!ui::save(preferences, {{"tab", lastTab},
                                    {"margin", margin->value()},
                                    {"notify", notifyLoss->isChecked()},
                                    {"alphabetical", alphabetical->isChecked()}}))
            feedback("Could not save the manager settings. Check permissions for manager.json.");
    }
    QDockWidget *frame(Surface *d) { return qobject_cast<QDockWidget *>(d->parentWidget()); }
#include "dock-actions.hpp"
    void applyLock(Surface *d) {
        auto *w = frame(d);
        if (!w)
            return;
        auto *global = ui::mainWindow()->findChild<QAction *>("lockDocks");
        const auto features = QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                              QDockWidget::DockWidgetClosable;
        w->setFeatures(d->spec.locked || (global && global->isChecked()) ? QDockWidget::NoDockWidgetFeatures
                                                                         : features);
        protectFloating(w, d->spec.locked);
        d->unsetCursor();
    }
    void setLocked(Surface *d, bool locked) {
        if (!valid || !d || locked == d->spec.locked)
            return;
        d->spec.locked = locked;
        if (!persist()) {
            d->spec.locked = !locked;
            return;
        }
        applyLock(d);
        refreshSaved();
    }
    // Windows owns the caption and sizing border on a floating Qt dock.
    // Only subclass the plugin's own floating frame. No foreign HWND or
    // application-wide message filter is involved.
    static LRESULT CALLBACK lockedFrame(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
        if (msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONDBLCLK)
            return 0;
        if (msg == WM_SYSCOMMAND) {
            auto action = wp & 0xfff0;
            if (action == SC_MOVE || action == SC_SIZE || action == SC_MAXIMIZE)
                return 0;
        }
        if (msg == WM_NCDESTROY)
            RemoveWindowSubclass(h, lockedFrame, id);
        return DefSubclassProc(h, msg, wp, lp);
    }
    static void protectFloating(QDockWidget *w, bool lock) {
        auto h = reinterpret_cast<HWND>(w->internalWinId());
        if (!h)
            return;
        if (lock && w->isFloating())
            SetWindowSubclass(h, lockedFrame, 1, 0);
        else
            RemoveWindowSubclass(h, lockedFrame, 1);
    }
    // Block direct splitter drags only. Hard size constraints on a child
    // would prevent the entire OBS layout from adapting to monitor changes.
    bool lockedSplitter(QPoint point) {
        auto *main = ui::mainWindow();
        const int gap =
            qMax(4, main->style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, main));
        for (auto d : docks)
            if (d && d->spec.locked) {
                auto *w = frame(d);
                if (!w || w->isFloating() || w->visibleRegion().isEmpty())
                    continue;
                auto r = w->geometry();
                if (!r.contains(point) && r.adjusted(-gap, -gap, gap, gap).contains(point))
                    return true;
            }
        return false;
    }
    // Keep the saved logical size and relative location when a monitor's
    // scaling or work area changes. Never apply a second DPI multiplier to Qt.
    static QRect fitToScreen(QSize size, QPointF fraction, QRect work) {
        size = size.boundedTo(work.size());
        int left = qRound(qBound(0., fraction.x(), 1.) * (work.width() - size.width()));
        int top = qRound(qBound(0., fraction.y(), 1.) * (work.height() - size.height()));
        return {work.topLeft() + QPoint(left, top), size};
    }
    static void restoreFloating(QDockWidget *w, const QJsonObject &layout) {
        w->restoreGeometry(QByteArray::fromBase64(layout["geometry"].toString().toLatin1()));
        const auto screen = layout["screen"].toObject();
        if (screen.isEmpty())
            return;
        QScreen *target = nullptr;
        for (auto *s : QGuiApplication::screens())
            if (s->name() == screen["name"].toString()) {
                target = s;
                break;
            }
        const bool missing = !target;
        if (!target)
            target = ui::mainWindow()->screen();
        if (!target)
            return;
        auto work = target->availableGeometry();
        if (!missing && screen["width"].toInt() == work.width() &&
            screen["height"].toInt() == work.height() && screen["left"].toInt() == work.left() &&
            screen["top"].toInt() == work.top() &&
            qFuzzyCompare(screen["scale"].toDouble(), target->devicePixelRatio()))
            return;
        auto decoration = w->windowHandle() ? w->windowHandle()->frameMargins() : QMargins{};
        if (work.marginsRemoved(decoration).isValid())
            work = work.marginsRemoved(decoration);
        QSize size(layout["width"].toInt(), layout["height"].toInt());
        if (size.isEmpty())
            return;
        w->setGeometry(fitToScreen(size, {screen["x"].toDouble(), screen["y"].toDouble()}, work));
    }
    // OBS restores its own complete layout after loading the plugins. Supply a
    // per-dock fallback first so Qt still owns splitter, tab and visibility state.
    void restoreLayout(Surface *d, bool show = true) {
        auto *w = frame(d);
        auto layout = d->spec.layout;
        if (!w || layout.isEmpty())
            return;
        auto area = Qt::DockWidgetArea(layout["area"].toInt());
        if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea &&
            area != Qt::TopDockWidgetArea && area != Qt::BottomDockWidgetArea)
            return;
        if (ui::mainWindow()->dockWidgetArea(w) != area)
            ui::mainWindow()->addDockWidget(area, w);
        w->setFloating(layout["floating"].toBool());
        if (w->isFloating()) {
            restoreFloating(w, layout);
        } else {
            int width = layout["width"].toInt(), height = layout["height"].toInt();
            if (width > 0 && width < 32768)
                ui::mainWindow()->resizeDocks({w}, {width}, Qt::Horizontal);
            if (height > 0 && height < 32768)
                ui::mainWindow()->resizeDocks({w}, {height}, Qt::Vertical);
        }
        if (show)
            w->show();
        else
            w->hide();
    }
    void rememberLayout() {
        if (!valid || !ui::mainWindow() || ui::mainWindow()->isMinimized())
            return;
        bool changed = false;
        for (auto d : docks)
            if (d) {
                auto *w = frame(d);
                if (!w || !w->isVisible() || w->isMinimized() || w->visibleRegion().isEmpty())
                    continue;
                int area = int(ui::mainWindow()->dockWidgetArea(w));
                if (!area)
                    continue;
                QJsonObject layout{{"area", area},
                                   {"floating", w->isFloating()},
                                   {"width", w->width()},
                                   {"height", w->height()}};
                if (w->isFloating()) {
                    layout.insert("geometry", QString::fromLatin1(w->saveGeometry().toBase64()));
                    if (auto *screen = w->screen()) {
                        const auto work = screen->availableGeometry(), r = w->frameGeometry();
                        layout.insert("screen", QJsonObject{{"name", screen->name()},
                                                            {"scale", screen->devicePixelRatio()},
                                                            {"left", work.left()},
                                                            {"top", work.top()},
                                                            {"width", work.width()},
                                                            {"height", work.height()},
                                                            {"x", double(r.left() - work.left()) /
                                                                      qMax(1, work.width() - r.width())},
                                                            {"y", double(r.top() - work.top()) /
                                                                      qMax(1, work.height() - r.height())}});
                    }
                }
                if (layout != d->spec.layout) {
                    d->spec.layout = layout;
                    changed = true;
                }
            }
        if (changed)
            persist();
    }
    void choose(Surface *d, const QString &reason) {
        prepare(d);
        feedback(reason);
        ui::present(this);
    }
    void disconnectDock(Surface *d, bool popOut = false) {
        if (!d || !valid)
            return;
        if (!d->responsive()) {
            if (!d->disconnectPending)
                feedback("Waiting for the app to respond before detaching it.");
            d->disconnectPending = true;
            d->pendingPopOut = popOut;
            return;
        }
        d->disconnectPending = false;
        // Pop out lasts for this session. Disconnect also suspends matching
        // across restarts, without altering the user's chosen matching mode.
        bool previous = d->spec.paused;
        if (!popOut) {
            d->spec.paused = true;
            if (!persist()) {
                d->spec.paused = previous;
                return;
            }
        }
        d->popped = popOut;
        connected.remove(d);
        if (!d->attach({})) {
            d->popped = false;
            d->spec.paused = previous;
            persist();
        }
        refreshSaved();
    }
    Target previousWindow(Surface *d) const {
        auto last = d->target.hwnd ? d->target : d->last;
        // An explicit reconnect can return to the same live window even if its
        // caption changed. Never capture another dock's child window.
        if (last.alive() && !taken(last.hwnd, d) && !(GetWindowLongPtrW(last.hwnd, GWL_STYLE) & WS_CHILD)) {
            last.title = caption(last.hwnd);
            return last;
        }
        return {};
    }
    void reconnectDock(Surface *d) {
        if (!d || !valid)
            return;
        Target t = previousWindow(d);
        if (!t.hwnd) {
            int count = 0;
            for (const auto &candidate : windows()) {
                if (d->spec.matches(candidate) && !taken(candidate.hwnd, d)) {
                    t = candidate;
                    ++count;
                }
            }
            if (count != 1) {
                choose(d, count ? "Multiple matches. Select the window to dock."
                                : "Window not found. Select another window or open the app and refresh.");
                return;
            }
        }
        display(d);
        if (!d->attach(t)) {
            refreshSaved();
            return;
        }
        if (d->spec.paused) {
            d->spec.paused = false;
            if (!persist()) {
                d->spec.paused = true;
                d->attach({});
                refreshSaved();
                return;
            }
        }
        d->popped = false;
        refreshSaved();
    }
    // Plan against one snapshot before attaching anything. A window claimed
    // by two rules must never be assigned by saved-row order.
    void reconnectAll(bool explicitRequest = true) {
        if (!valid)
            return;
        const auto list = windows();
        struct Attempt {
            Surface *dock;
            Target match;
            int count;
        };
        QList<Attempt> attempts;
        QHash<HWND, int> claims;
        for (auto d : docks)
            if (d) {
                if (explicitRequest) {
                    d->updateView();
                    if (d->interactive())
                        continue;
                } else if (d->target.hwnd || !d->automatic() || !d->isVisible())
                    continue;
                Target match = explicitRequest ? previousWindow(d) : Target{};
                int count = match.hwnd ? 1 : 0;
                if (!count)
                    for (const auto &t : list) {
                        if (d->spec.matches(t) && !taken(t.hwnd, d)) {
                            match = t;
                            ++count;
                        }
                    }
                if (count == 1)
                    ++claims[match.hwnd];
                attempts.append({d, match, count});
            }
        int connected = 0, missing = 0, conflicts = 0, failed = 0;
        QList<Surface *> resumed;
        for (auto &[d, t, count] : attempts) {
            d->ambiguous = count > 1 || (count == 1 && claims.value(t.hwnd) > 1);
            if (!count || d->ambiguous) {
                d->pending = nullptr;
                if (!count)
                    ++missing;
                else
                    ++conflicts;
                d->updateView();
                continue;
            }
            if (!t.alive() || taken(t.hwnd, d)) {
                ++missing;
                continue;
            }
            if (!explicitRequest && !d->ready(t, GetTickCount64())) {
                d->updateView();
                continue;
            }
            if (explicitRequest)
                display(d);
            if (!d->attach(t)) {
                ++failed;
                continue;
            }
            if (d->spec.paused) {
                resumed.append(d);
                d->spec.paused = false;
            }
            d->popped = false;
            ++connected;
        }
        if (!explicitRequest)
            return;
        if (!resumed.isEmpty() && !persist()) {
            for (auto *d : resumed) {
                d->spec.paused = true;
                d->attach({});
            }
        } else {
            QStringList parts{QString("%1 reconnected").arg(connected)};
            if (missing)
                parts << QString("%1 unavailable").arg(missing);
            if (conflicts)
                parts << QString("%1 need a window selection").arg(conflicts);
            if (failed)
                parts << QString("%1 failed").arg(failed);
            feedback(parts.join(" · "));
        }
        refreshSaved();
    }
    bool renameDock(Surface *d, QString text) {
        text = text.trimmed();
        if (!d || !valid || text.isEmpty())
            return false;
        for (auto other : docks)
            if (other && other != d && !text.compare(other->spec.name, Qt::CaseInsensitive))
                return false;
        auto previous = d->spec.name;
        d->spec.name = text;
        if (!persist()) {
            d->spec.name = previous;
            return false;
        }
        if (auto *w = frame(d))
            w->setWindowTitle(text);
        describeKeys(d);
        refreshSaved();
        return true;
    }
    void requestRename(QPointer<Surface> d) {
        if (!d)
            return;
        auto *dialog = new QInputDialog(isVisible() ? static_cast<QWidget *>(this) : ui::mainWindow());
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle("Rename dock");
        dialog->setLabelText("Dock name");
        dialog->setTextValue(d->spec.name);
        connect(dialog, &QInputDialog::textValueSelected, this, [this, d](const QString &text) {
            if (d && !renameDock(d, text))
                QMessageBox::warning(ui::mainWindow(), "Rename dock",
                                     "Could not save the name. Choose a unique, non-empty name.");
        });
        dialog->open();
    }
    void requestRemove(QPointer<Surface> d) {
        if (!d || !valid)
            return;
        auto *confirm = new QMessageBox(QMessageBox::Question, "Remove dock",
                                        QString("Remove “%1” from saved docks?").arg(d->spec.name),
                                        QMessageBox::Yes | QMessageBox::Cancel,
                                        isVisible() ? static_cast<QWidget *>(this) : ui::mainWindow());
        confirm->setTextFormat(Qt::PlainText);
        confirm->setAttribute(Qt::WA_DeleteOnClose);
        confirm->setDefaultButton(QMessageBox::Cancel);
        connect(confirm, &QMessageBox::finished, this, [this, d](int result) {
            if (result == QMessageBox::Yes && d && persist(d))
                erase(d);
        });
        confirm->open();
    }
    QMenu *menuFor(QPointer<Surface> d) {
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        bool live = d->target.hwnd && !d->blocked();
        if (!live)
            menu->addAction(d->popped ? "Dock again" : "Reconnect", this, [this, d] {
                if (d)
                    reconnectDock(d);
            });
        if (live)
            menu->addAction("Pop out", this, [this, d] {
                if (d)
                    disconnectDock(d, true);
            });
        if (live || d->automatic() || d->popped || d->blocked())
            menu->addAction("Disconnect", this, [this, d] {
                if (d)
                    disconnectDock(d);
            });
        menu->addSeparator();
        auto *lock = menu->addAction("Lock dock");
        lock->setCheckable(true);
        lock->setChecked(d->spec.locked);
        connect(lock, &QAction::triggered, this, [this, d](bool value) { setLocked(d, value); });
        menu->addAction("Rename…", this, [this, d] { requestRename(d); });
        menu->addAction("Edit…", this, [this, d] {
            if (d)
                choose(d, {});
        });
        menu->addAction("Duplicate settings…", this, [this, d] {
            if (d)
                duplicate(d);
        });
        menu->addAction("Reset dock position", this, [this, d] {
            if (d)
                resetPosition(d);
        });
        menu->addAction("Check compatibility…", this, [this, d] {
            if (d)
                showDiagnostics(d);
        });
        menu->addSeparator();
        menu->addAction("Remove dock…", this, [this, d] { requestRemove(d); });
        menu->setEnabled(valid);
        return menu;
    }
    void enableDockMenu(QWidget *widget, Surface *d) {
        if (!widget)
            return;
        widget->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(widget, &QWidget::customContextMenuRequested, this,
                [this, widget, d = QPointer<Surface>(d)](QPoint p) {
                    if (d)
                        menuFor(d)->popup(widget->mapToGlobal(p));
                });
    }
    void display(Surface *d, bool fresh = false) {
        if (auto *w = frame(d)) {
            if (fresh) {
                w->setFloating(false);
                ui::mainWindow()->resizeDocks({w}, {400}, Qt::Horizontal);
            }
            w->show();
            w->raise();
        }
    }
    QIcon appIcon(const QString &exe) {
        if (icons.contains(exe))
            return icons.value(exe);
        QIcon icon;
        // Use local application files, never a synchronous message to another window.
        if (exe.size() > 3 && exe.at(1) == ':' &&
            GetDriveTypeW(reinterpret_cast<LPCWSTR>(exe.left(3).utf16())) == DRIVE_FIXED)
            icon = QFileIconProvider().icon(QFileInfo(exe));
        if (icon.isNull())
            icon = style()->standardIcon(QStyle::SP_DesktopIcon);
        if (icons.size() > 192)
            icons.clear();
        icons.insert(exe, icon);
        return icon;
    }
    template <class Table = QTableWidget> Table *list(const QStringList &columns) {
        auto *t = ui::table<Table>(columns);
        t->setIconSize(QSize(20, 20));
        t->verticalHeader()->setDefaultSectionSize(qMax(32, fontMetrics().height() + 12));
        t->setFrameShape(QFrame::NoFrame);
        t->setTextElideMode(Qt::ElideRight);
        t->horizontalHeader()->setSectionsClickable(false);
        t->setStyleSheet("QTableWidget::item { padding-left: 5px; }");
        t->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
        t->setColumnWidth(1, 145);
        return t;
    }
    void feedback(const QString &text = {}) {
        if (!valid)
            return;
        message->setText(text);
        message->setVisible(!text.isEmpty());
    }
    bool exactMatch() const { return reconnect->currentIndex() == 1; }
    void updateTitle(int row) {
        auto &t = choices[row];
        if (!t.alive())
            return;
        const auto latest = caption(t.hwnd);
        if (t.title == latest)
            return;
        t.title = latest;
        if (auto *item = picker->item(row, 0)) {
            const auto label = latest.isEmpty() ? QString("(untitled)") : latest;
            item->setText("  " + label + "  ");
            item->setToolTip(label.toHtmlEscaped());
        }
    }
    void suggestName(int row) {
        const bool exact = exactMatch();
        if (exact && row >= 0)
            updateTitle(row);
        const QString app = row >= 0 ? QFileInfo(choices[row].exe).completeBaseName() : QString();
        const QString title = exact && row >= 0 ? choices[row].title : QString();
        const auto automatic = title.trimmed().isEmpty() ? app : title;
        name->setPlaceholderText(automatic.isEmpty() ? (exact ? "Use window title" : "Use application name")
                                                     : automatic);
        if (!name->text().isEmpty() && name->text() != suggestedName)
            return;
        const auto next = exact && !title.trimmed().isEmpty() ? title : QString();
        if (next == suggestedName && next == name->text())
            return;
        suggestedName = next;
        name->setText(next);
        name->setCursorPosition(0);
    }
    void actions() {
        auto d = current();
        int i = picker->currentRow();
        bool selected = i >= 0 && i < choices.size() && !picker->isRowHidden(i) && picker->item(i, 0) &&
                        picker->item(i, 0)->isSelected();
        bool available = selected && !taken(choices[i].hwnd, editing.data());
        bool liveChoice = available && choices[i].hwnd;
        highlight->setEnabled(liveChoice);
        diagnostics->setEnabled(liveChoice);
        auto chosen = available ? choices[i].exe : QString();
        if (available && !launchPath.isEmpty() && chosen.compare(launchPath, Qt::CaseInsensitive))
            launch->setChecked(false);
        if (available)
            launchPath = chosen;
        launch->setEnabled(available && reconnect->currentIndex() != 0 && !chosen.isEmpty());
        launch->setToolTip(chosen.toHtmlEscaped());
        create->setEnabled(valid && available && pages->currentIndex() == 0);
        create->setToolTip(selected && !available ? "This window already has a dock." : "");
        if (pages->currentIndex() == 0 && (liveChoice || !editing))
            suggestName(available ? i : -1);
        edit->setEnabled(valid && d);
        showDock->setEnabled(d != nullptr);
        more->setEnabled(valid && d);
        importNew->setVisible(!editing);
        importNew->setEnabled(valid);
        importSaved->setEnabled(valid);
        exportSaved->setEnabled(valid && !docks.empty());
        reconnectAllBtn->setEnabled(valid && std::any_of(docks.cbegin(), docks.cend(),
                                                         [](auto d) { return d && !d->interactive(); }));
        disconnectBtn->setEnabled(valid && d);
        const bool live = d && d->target.hwnd && !d->blocked();
        disconnectBtn->setText(live ? "Disconnect" : d && d->popped ? "Dock again" : "Reconnect");
        disconnectBtn->setToolTip(live ? "Return the window to the desktop and pause reconnect"
                                       : "Reconnect the saved window or choose a replacement");
    }
    bool taken(HWND h, Surface *except = nullptr) const {
        for (auto d : docks)
            if (d && d != except && d->target.hwnd == h && d->target.alive())
                return true;
        return false;
    }
    void refreshSaved() {
        if (saved->dragging())
            return;
        QSignalBlocker block(saved);
        saved->setDragEnabled(valid && !alphabetical->isChecked());
        saved->setAcceptDrops(valid && !alphabetical->isChecked());
        auto *selected = current();
        int previous = saved->currentRow();
        rows = docks;
        if (alphabetical->isChecked()) {
            std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
                if (!a || !b)
                    return bool(a) && !b;
                return a->spec.name.toCaseFolded().localeAwareCompare(b->spec.name.toCaseFolded()) < 0;
            });
        }
        saved->setRowCount(int(rows.size()));
        pages->setTabText(1, QString("Saved docks (%1)").arg(docks.size()));
        pages->setTabEnabled(1, !docks.isEmpty());
        for (int i = 0; i < rows.size(); ++i) {
            auto d = rows[i];
            if (!d)
                continue;
            auto &s = d->spec;
            ui::cell(saved, i, 0, s.name);
            saved->item(i, 0)->setIcon(appIcon(s.exe));
            ui::cell(saved, i, 1, QFileInfo(s.exe).fileName());
            ui::cell(saved, i, 2, s.modeName());
            if (s.reconnect && !s.flexible)
                saved->item(i, 2)->setToolTip(s.title.toHtmlEscaped());
            ui::cell(saved, i, 3, d->status() + (s.locked ? " · Locked" : ""));
            if (d->blocked())
                saved->item(i, 3)->setToolTip(d->problem().toHtmlEscaped());
        }
        if (!rows.empty()) {
            int row = selected ? int(rows.indexOf(selected)) : -1;
            if (row < 0)
                row = qBound(0, previous, int(rows.size()) - 1);
            if (row != saved->currentRow() || !saved->item(row, 0)->isSelected())
                saved->selectRow(row);
        }
        actions();
    }
    void filter() {
        auto term = search->text().trimmed();
        int first = -1;
        bool any = false;
        for (int i = 0; i < choices.size(); i++) {
            auto &t = choices[i];
            bool match = (t.title + " " + QFileInfo(t.exe).fileName()).contains(term, Qt::CaseInsensitive);
            picker->setRowHidden(i, !match);
            if (match && first < 0 && !taken(t.hwnd, editing.data()))
                first = i;
            any |= match;
        }
        if (picker->currentRow() >= 0 && picker->isRowHidden(picker->currentRow()))
            picker->setCurrentItem(nullptr);
        if (picker->currentRow() < 0 && !term.isEmpty() && first >= 0)
            picker->selectRow(first);
        empty->setText(term.isEmpty() ? "No open windows found" : "No matching windows");
        empty->setVisible(!any);
        picker->setVisible(any);
        actions();
    }
    void fillPicker(QList<Target> list, HWND selected = nullptr) {
        QSignalBlocker block(picker);
        choices = std::move(list);
        picker->setRowCount(0);
        picker->setRowCount(int(choices.size()));
        for (int i = 0; i < choices.size(); i++) {
            const auto &t = choices[i];
            bool used = taken(t.hwnd, editing.data());
            ui::cell(picker, i, 0,
                     editing && !t.hwnd  ? "Keep saved window (settings only)"
                     : t.title.isEmpty() ? "(untitled)"
                                         : t.title);
            picker->item(i, 0)->setIcon(appIcon(t.exe));
            auto app = QFileInfo(t.exe).fileName();
            ui::cell(picker, i, 1, used ? "Already docked" : (app.isEmpty() ? "—" : app));
            if (used) {
                for (int j = 0; j < 2; ++j)
                    picker->item(i, j)->setFlags(Qt::NoItemFlags);
            } else if (selected && selected == t.hwnd)
                picker->selectRow(i);
        }
        filter();
    }
    void refresh() {
        auto previous = choices.value(picker->currentRow());
        auto list = windows();
        // EnumWindows omits child windows. Include the current app while editing
        // so renaming a dock does not disconnect or reparent its contents.
        if (editing && editing->interactive()) {
            auto embedded = editing->target;
            embedded.title = caption(embedded.hwnd);
            list.prepend(embedded);
        }
        std::stable_sort(list.begin(), list.end(), [](const Target &a, const Target &b) {
            if (a.title.isEmpty() != b.title.isEmpty())
                return !a.title.isEmpty();
            return a.title.localeAwareCompare(b.title) < 0;
        });
        if (editing && !editing->interactive()) {
            const auto &s = editing->spec;
            list.prepend(Target{nullptr, 0, s.matchRule ? QString() : s.title, s.exe, s.type});
        }
        fillPicker(std::move(list), previous.alive() ? previous.hwnd : nullptr);
        if (editing && !editing->interactive() && picker->currentRow() < 0 && !picker->isRowHidden(0))
            picker->selectRow(0);
    }
    void prepare(Surface *d = nullptr) {
        editing = d;
        pages->setTabText(0, d ? "Edit dock" : "New dock");
        cancel->setText(d ? "Cancel" : "Close");
        create->setText(d ? "Save changes" : "Add dock");
        suggestedName.clear();
        name->setText(d ? d->spec.name : "");
        if (d && (d->spec.name == QFileInfo(d->spec.exe).completeBaseName() || d->spec.name == d->spec.title))
            suggestedName = d->spec.name;
        copyLocked = false;
        loadOptions(d ? d->spec : Spec{});
        search->clear();
        feedback();
        picker->setCurrentItem(nullptr);
        {
            QSignalBlocker tabs(pages);
            pages->setCurrentIndex(0);
        }
        refresh();
        if (d) {
            for (int i = 0; d->interactive() && i < choices.size(); ++i)
                if (choices[i].hwnd == d->target.hwnd) {
                    picker->selectRow(i);
                    picker->scrollToItem(picker->item(i, 0));
                    break;
                }
            if (picker->currentRow() < 0)
                feedback("Choose a window to reconnect this dock.");
        }
        search->setFocus();
    }
    QJsonObject snapshot(Surface *skip = nullptr) const {
        QJsonArray list;
        for (auto d : docks)
            if (d && d != skip)
                list.append(d->spec.json());
        return {{"version", 1}, {"docks", list}};
    }
    bool persist(Surface *skip = nullptr) {
        if (valid && ui::save(file, snapshot(skip)))
            return true;
        feedback("Unable to save docks. Check permissions and docks.json.");
        return false;
    }
    static constexpr int maxBytes = 4 * 1024 * 1024, maxEntries = 256;
    bool exportDocks(const QString &path) {
        if (!valid || docks.empty())
            return false;
        rememberLayout();
        QSaveFile dest(path);
        auto bytes = QJsonDocument(snapshot()).toJson();
        if (docks.size() > maxEntries || bytes.size() > maxBytes) {
            feedback("Too many docks or too much data for one export.");
            return false;
        }
        if (!dest.open(QIODevice::WriteOnly) || dest.write(bytes) != bytes.size() || !dest.commit()) {
            feedback("Could not write the export. Choose a writable folder.");
            return false;
        }
        feedback(QString("Exported %1 dock(s). The file includes application paths and saved titles.")
                     .arg(docks.size()));
        return true;
    }
    static bool validEntry(const QJsonObject &o) {
        for (auto key : {"id", "name", "class", "exe", "title"})
            if (!o[key].isString() || o[key].toString().contains(QChar::Null))
                return false;
        if (!o["reconnect"].isBool() || !o["flexible"].isBool())
            return false;
        for (auto key : {"locked", "paused", "launch"})
            if (o.contains(key) && !o[key].isBool())
                return false;
        auto s = Spec::parse(o);
        for (auto key : {"rule", "margin", "trim", "delay"})
            if (o.contains(key) && o[key].toInt(-1) < 0)
                return false;
        if (!s.validRule() || s.margin == 1 || s.margin > 12 || s.delay > 120 || s.trim > 120)
            return false;
        if (!s.id.startsWith("wdn-") || s.id.size() <= 4 || s.id.size() > 128 || s.name.trimmed().isEmpty() ||
            s.type.isEmpty() || s.type.size() > 255 || (s.reconnect && s.exe.isEmpty()) ||
            (s.flexible && !s.reconnect))
            return false;
        for (auto c : s.id)
            if (c != '-' && !c.isLetterOrNumber())
                return false;
        if (o.contains("layout") && !o["layout"].isObject())
            return false;
        auto l = s.layout;
        if (l.isEmpty())
            return true;
        int area = l["area"].toInt();
        if ((area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea &&
             area != Qt::TopDockWidgetArea && area != Qt::BottomDockWidgetArea) ||
            !l["floating"].isBool())
            return false;
        for (auto key : {"width", "height"})
            if (l[key].toInt() <= 0 || l[key].toInt() >= 32768)
                return false;
        if (l["floating"].toBool()) {
            auto b64 = l["geometry"].toString().toLatin1();
            if (b64.size() > 1024 || !QByteArray::fromBase64(b64, QByteArray::AbortOnBase64DecodingErrors)
                                          .startsWith("\x01\xd9\xd0\xcb"))
                return false;
        }
        return true;
    }
    bool importDocks(const QString &path) {
        if (!valid || editing)
            return false;
        QFile src(path);
        if (!src.open(QIODevice::ReadOnly)) {
            feedback("Could not open the selected file.");
            return false;
        }
        auto bytes = src.read(maxBytes + 1);
        if (bytes.size() > maxBytes || src.error() != QFile::NoError) {
            feedback("Cannot read this file. The import limit is 4 MB.");
            return false;
        }
        auto root = QJsonDocument::fromJson(bytes).object();
        auto entries = root["docks"].toArray();
        if (root["version"].toInt() != 1 || entries.isEmpty() || entries.size() > maxEntries) {
            feedback(QString("Choose a %1 backup with 1–256 docks.").arg(obs_module_name()));
            return false;
        }
        QSet<QString> ids, names;
        for (auto d : docks)
            if (d) {
                ids.insert(d->spec.id);
                names.insert(d->spec.name.trimmed().toCaseFolded());
            }
        QList<Spec> additions;
        for (auto item : entries) {
            auto entry = item.toObject();
            if (!validEntry(entry)) {
                feedback("Invalid dock in backup. Nothing was imported.");
                return false;
            }
            auto s = Spec::parse(entry);
            s.launch = false; // Launch permission is local and never inherited from a backup.
            auto key = s.name.trimmed().toCaseFolded();
            if (ids.contains(s.id) || names.contains(key))
                continue;
            ids.insert(s.id);
            names.insert(key);
            additions.append(s);
        }
        // Register the whole batch before changing the layout or allowing
        // automatic matching. Remove only the new registrations on failure.
        QList<Surface *> added;
        for (const auto &s : additions) {
            auto *d = add(s, false);
            if (!d)
                break;
            added.append(d);
        }
        if (added.size() != additions.size() || (!added.empty() && !persist())) {
            for (auto *d : added)
                erase(d);
            feedback("Could not add or save the docks. Nothing was imported.");
            return false;
        }
        for (auto *d : added) {
            if (d->spec.layout.isEmpty())
                display(d, true);
            else
                restoreLayout(d);
        }
        if (!added.empty()) {
            pages->setCurrentIndex(1);
            refreshSaved();
            saved->selectRow(int(rows.indexOf(added.first())));
        }
        feedback(QString("Imported %1 · Skipped %2 duplicate(s)")
                     .arg(added.size())
                     .arg(entries.size() - added.size()));
        return true;
    }
    void chooseFile(bool exporting) {
        auto *dialog =
            new QFileDialog(this, exporting ? "Export all docks" : "Import new docks (skip duplicates)");
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setNameFilter(QString("%1 (*.json)").arg(obs_module_name()));
        dialog->setAcceptMode(exporting ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
        dialog->setFileMode(exporting ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
        dialog->setDefaultSuffix("json");
        if (exporting)
            dialog->selectFile("window-dock-renewed.json");
        connect(dialog, &QFileDialog::fileSelected, this, [this, exporting](const QString &path) {
            if (exporting)
                exportDocks(path);
            else
                importDocks(path);
        });
        dialog->open();
    }
    Surface *add(Spec s, bool restore = true) {
        auto *d = new Surface(s);
        d->setMargin(s.margin ? s.margin : margin->value());
        if (!obs_frontend_add_dock_by_id(s.id.toUtf8(), s.name.toUtf8(), d)) {
            delete d;
            return nullptr;
        }
        docks.append(d);
        if (started)
            registerKeys(d);
        enableDockMenu(d, d);
        enableDockMenu(frame(d), d);
        connect(d->retry, &QPushButton::clicked, this, [this, d] { reconnectDock(d); });
        if (restore)
            restoreLayout(d);
        if (auto *w = frame(d)) {
            // OBS resets every dock's features when its global lock is toggled.
            w->installEventFilter(this);
            connect(w, &QDockWidget::topLevelChanged, d, [w, d] { protectFloating(w, d->spec.locked); });
            connect(w, &QDockWidget::featuresChanged, d, [w, d](QDockWidget::DockWidgetFeatures features) {
                if (d->spec.locked && features)
                    w->setFeatures(QDockWidget::NoDockWidgetFeatures);
            });
            if (s.locked)
                applyLock(d);
        }
        return d;
    }
    void erase(Surface *d) {
        auto id = d->spec.id;
        if (!d->attach({})) {
            persist();
            return;
        }
        removeKeys(d);
        connected.remove(d);
        docks.removeAll(d);
        obs_frontend_remove_dock(id.toUtf8());
        if (docks.isEmpty() && pages->currentIndex() == 1)
            pages->setCurrentIndex(0);
        refreshSaved();
    }
    void assign() {
        if (!valid || !create->isEnabled())
            return;
        const int row = picker->currentRow();
        if (row < 0 || row >= choices.size())
            return;
        if (exactMatch() && choices[row].hwnd)
            suggestName(row);
        auto t = choices[row];
        Surface *d = editing.data();
        bool existing = d != nullptr;
        const bool settingsOnly = d && !t.hwnd;
        if (!settingsOnly && !t.alive()) {
            feedback("Window no longer available. Refresh the list.");
            return;
        }
        if (settingsOnly && exactMatch() && d->spec.mode() != 1 && t.title.isEmpty()) {
            feedback("Select a running window to capture its exact title.");
            return;
        }
        if (taken(t.hwnd, d)) {
            feedback("This window is already in Saved docks.");
            return;
        }
        if (reconnect->currentIndex() != 0 && t.exe.isEmpty()) {
            feedback("Cannot identify the app. Set Reconnect to Manually.");
            return;
        }
        Spec s;
        s.id = d ? d->spec.id : "wdn-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        s.name = name->text().trimmed();
        if (settingsOnly && s.name.isEmpty())
            s.name = d->spec.name;
        else if (!settingsOnly && exactMatch() && (s.name.isEmpty() || name->text() == suggestedName))
            s.name = t.title;
        if (s.name.trimmed().isEmpty())
            s.name = QFileInfo(t.exe).completeBaseName();
        if (s.name.isEmpty())
            s.name = t.title.left(72);
        for (auto other : docks)
            if (other && other != d && !s.name.compare(other->spec.name, Qt::CaseInsensitive)) {
                feedback("Choose a unique dock name.");
                return;
            }
        s.exe = t.exe;
        s.type = t.type;
        s.reconnect = (reconnect->currentIndex() != 0);
        s.flexible = reconnect->currentIndex() == 2;
        if (!s.flexible)
            s.title = t.title;
        if (reconnect->currentIndex() >= 3) {
            if (!settingsOnly)
                t.title = caption(t.hwnd);
            s.matchRule = reconnect->currentIndex();
            s.title = pattern->text();
            if (!s.validRule()) {
                feedback("Enter a valid non-empty title pattern (up to 512 characters).");
                return;
            }
            if (!settingsOnly && !s.matches(t)) {
                feedback("This pattern does not match the selected title.");
                return;
            }
        }
        s.locked = copyLocked;
        s.trim = trim->value();
        s.margin = customMargin->value() == 1 ? 0 : customMargin->value();
        s.delay = delay->value();
        s.launch = s.reconnect && launch->isChecked();
        if (s.launch && (!launchable(t.exe) || t.exe.compare(launchPath, Qt::CaseInsensitive))) {
            feedback("Startup requires a local application executable. Clear Launch to continue.");
            return;
        }
        if (d) {
            s.layout = d->spec.layout;
            s.locked = d->spec.locked;
        }
        if (settingsOnly)
            s.paused = d->spec.paused;
        if (d) {
            auto before = d->spec;
            d->spec = s;
            if (!persist()) {
                d->spec = before;
                return;
            }
            if (auto *w = frame(d))
                w->setWindowTitle(s.name);
            describeKeys(d);
            d->setMargin(s.margin ? s.margin : margin->value());
            d->scheduleRefit();
        } else {
            d = add(s);
            if (!d) {
                feedback("OBS could not create this dock.");
                return;
            }
            if (!persist()) {
                erase(d);
                return;
            }
        }
        if (!settingsOnly) {
            d->popped = false;
            display(d, !existing);
            d->attach(t);
        } else
            d->pending = nullptr;
        pages->setCurrentIndex(1);
        saved->selectRow(int(rows.indexOf(d)));
    }
    void buildSettings() {
        auto *page = new QWidget;
        pages->addTab(page, "Settings");
        auto *box = new QVBoxLayout(page);
        box->setContentsMargins(8, 16, 8, 0);
        box->setSpacing(10);
        auto heading = [box](const QString &title) {
            auto *label = new QLabel(title);
            auto font = label->font();
            font.setBold(true);
            label->setFont(font);
            box->addWidget(label);
        };
        const auto settings = ui::read(preferences);
        lastTab = qBound(0, settings["tab"].toInt(1), 3);
        auto *form = new QFormLayout;
        margin = new QSpinBox;
        margin->setRange(2, 12);
        margin->setSuffix(" px");
        margin->setValue(settings["margin"].toInt(6));
        margin->setKeyboardTracking(false);
        margin->setToolTip("Width of the draggable edge inside each dock. Default is 6 px.");
        auto *edge = new QHBoxLayout;
        margin->setMaximumWidth(qMax(margin->sizeHint().width(), 100));
        edge->addWidget(margin);
        edge->addSpacing(6);
        edge->addWidget(new QLabel("2–12 px unless overridden per dock"));
        edge->addStretch();
        auto *edgeLabel = new QLabel("&Resize margin");
        edgeLabel->setBuddy(margin);
        form->addRow(edgeLabel, edge);
        alphabetical = new QCheckBox("Sort saved docks alphabetically");
        alphabetical->setChecked(settings["alphabetical"].toBool());
        form->addRow(QString(), alphabetical);
        notifyLoss = new QCheckBox("Notify me when an app disconnects unexpectedly");
        notifyLoss->setChecked(settings["notify"].toBool());
        form->addRow(QString(), notifyLoss);
        connect(notifyLoss, &QCheckBox::toggled, this, [this] { savePreferences(); });
        box->addLayout(form);
        box->addSpacing(6);
        heading("Saved dock shortcuts");
        auto *keys = new QFormLayout;
        keys->addRow("F2", new QLabel("Rename the selected dock"));
        keys->addRow("Delete", new QLabel("Remove the selected dock after confirmation"));
        keys->addRow("Enter", new QLabel("Show the selected dock"));
        keys->addRow("OBS hotkeys",
                     new QLabel(QString("Assign in OBS Settings → Hotkeys → %1").arg(obs_module_name())));
        box->addLayout(keys);
        box->addSpacing(6);
        heading(QString("About %1").arg(obs_module_name()));
        box->addWidget(
            ui::hint(QString("Version %1  ·  OBS Studio 32 / 33 for Windows  ·  GPL-2.0-only").arg(version)));
        auto *links = new QLabel(page);
        links->ensurePolished();
        const auto color =
            links->palette().color(QPalette::WindowText).lightness() > 128 ? "#92c7ff" : "#175fa5";
        links->setText(
            QString("<a style='color:%1' href='https://github.com/Alec-colin/Window-Dock-Renewed'>"
                    "Project on GitHub</a>"
                    " &nbsp; · &nbsp; <a style='color:%1' "
                    "href='https://github.com/Alec-colin/Window-Dock-Renewed/issues/new/choose'>"
                    "Report an issue</a>"
                    " &nbsp; · &nbsp; <a style='color:%1' "
                    "href='https://github.com/OVERKLOC/window-dock'>Original Window Dock by OVERKLOC</a>")
                .arg(color));
        links->setTextInteractionFlags(Qt::TextBrowserInteraction);
        links->setOpenExternalLinks(true);
        links->setWordWrap(true);
        box->addWidget(links);
        box->addStretch();
        auto *end = new QHBoxLayout;
        box->addLayout(end);
        end->addStretch();
        connect(ui::button(end, "Close"), &QPushButton::clicked, this, &QDialog::close);
        connect(margin, &QSpinBox::valueChanged, this, [this](int value) {
            for (auto d : docks)
                if (d && !d->spec.margin)
                    d->setMargin(value);
            savePreferences();
        });
        connect(alphabetical, &QCheckBox::toggled, this, [this] {
            refreshSaved();
            savePreferences();
        });
    }
    void tick() {
        if (isVisible() && pages->currentIndex() == 0 && exactMatch() && create->isEnabled()) {
            const int row = picker->currentRow();
            if (row >= 0 && row < choices.size() && choices[row].alive() &&
                choices[row].title != caption(choices[row].hwnd))
                suggestName(row);
        }
        bool need = false;
        QStringList lost;
        for (auto d : docks)
            if (d) {
                if (d->disconnectPending) {
                    disconnectDock(d, d->pendingPopOut);
                    continue;
                }
                d->updateView();
                if (d->interactive())
                    connected.insert(d);
                else if (connected.remove(d) && notifyLoss->isChecked())
                    lost.append(d->spec.name);
                need |= !d->target.hwnd && d->automatic() && d->isVisible();
            }
        if (!lost.isEmpty())
            announce("Disconnected · " + lost.join(", "));
        if (++ticks % 5 != 1)
            return;
        if (ticks % 15 == 1)
            rememberLayout();
        if (need)
            reconnectAll(false);
        if (isVisible() && pages->currentIndex() == 1)
            refreshSaved();
    }

  public:
    Manager() : QDialog(ui::mainWindow()) {
        setWindowTitle(obs_module_name());
        setWindowFlag(Qt::WindowContextHelpButtonHint, false);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 10, 12, 10);
        pages = new QTabWidget;
        layout->addWidget(pages, 1);
        auto *addPage = new QWidget;
        auto *savedPage = new QWidget;
        pages->addTab(addPage, "New dock");
        pages->addTab(savedPage, "Saved docks");
        buildSettings();
        buildProfiles();
        auto *v = new QVBoxLayout(addPage);
        auto *manage = new QVBoxLayout(savedPage);
        for (auto *column : {v, manage}) {
            column->setContentsMargins(0, 10, 0, 0);
            column->setSpacing(8);
        }
        auto *find = new QHBoxLayout;
        v->addLayout(find);
        search = new QLineEdit;
        search->setPlaceholderText("Search windows or applications");
        search->setAccessibleName("Search windows");
        search->setClearButtonEnabled(true);
        find->addWidget(search, 1);
        highlight = ui::button(find, "Highlight");
        diagnostics = ui::button(find, "Check");
        highlight->setToolTip("Outline the selected window for a moment");
        diagnostics->setToolTip("Check compatibility with OBS");
        connect(highlight, &QPushButton::clicked, this, [this] {
            if (!Outline::flash(this, choices.value(picker->currentRow())))
                feedback("Restore the window and try again.");
        });
        connect(diagnostics, &QPushButton::clicked, this, [this] { showDiagnostics(nullptr); });
        auto *reload = ui::button(find, "");
        reload->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
        reload->setProperty("class", "icon-refresh");
        reload->setAccessibleName("Refresh windows");
        reload->setFixedWidth(qMax(36, search->sizeHint().height() + 4));
        reload->setToolTip("Refresh windows (F5)");
        reload->setShortcut(QKeySequence::Refresh);
        picker = list({"  Window", "  Application"});
        picker->setAccessibleName("Open windows");
        v->addWidget(picker, 1);
        empty = ui::hint("");
        empty->setAlignment(Qt::AlignCenter);
        v->addWidget(empty, 1);
        auto *form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->setHorizontalSpacing(12);
        form->setVerticalSpacing(4);
        name = new QLineEdit;
        name->setClearButtonEnabled(true);
        reconnect = new QComboBox;
        reconnect->addItems({"Manually", "Match application and title", "Match application only",
                             "Title contains", "Title wildcard", "Title regular expression"});
        reconnect->setToolTip("Automatic reconnect uses the saved app path and window class. Match the title "
                              "for a specific window, or choose application only for changing titles.");
        form->addRow("Dock &name", name);
        form->addRow("&Reconnect", reconnect);
        pattern = new QLineEdit;
        pattern->setMaxLength(512);
        form->addRow("Title &pattern", pattern);
        form->setRowVisible(pattern, false);
        connect(reconnect, &QComboBox::currentIndexChanged, this, [this, form](int mode) {
            form->setRowVisible(pattern, mode >= 3);
            pattern->setPlaceholderText(mode == 3   ? "Example: Chat"
                                        : mode == 4 ? "Example: Chat*"
                                                    : "Example: ^Chat( .*)?$");
        });
        v->addLayout(form);
        buildOptions(v);
        auto *buttons = new QHBoxLayout;
        v->addLayout(buttons);
        importNew = ui::button(buttons, "Import docks…");
        buttons->addStretch();
        cancel = ui::button(buttons, "Close");
        create = ui::button(buttons, "Add dock");
        create->setProperty("class", "button-primary");
        create->setDefault(true);

        auto *batch = new QHBoxLayout;
        manage->addLayout(batch);
        reconnectAllBtn = ui::button(batch, "Reconnect all");
        reconnectAllBtn->setToolTip(
            "Try every unconnected dock, including disconnected and popped-out windows.");
        connect(reconnectAllBtn, &QPushButton::clicked, this, [this] { reconnectAll(); });
        batch->addStretch();
        importSaved = ui::button(batch, "Import…");
        exportSaved = ui::button(batch, "Export…");
        for (auto *button : {importSaved, importNew}) {
            button->setToolTip("Add docks from a JSON backup. Existing names and IDs are skipped.");
            connect(button, &QPushButton::clicked, this, [this] { chooseFile(false); });
        }
        exportSaved->setToolTip(
            "Save all docks, including application paths and window titles, to a JSON file.");
        connect(exportSaved, &QPushButton::clicked, this, [this] { chooseFile(true); });
        saved = list<DockTable>({"  Dock", "  Application", "  Reconnect  ", "  Status  "});
        saved->reorder = [this](int from, int to) { moveDock(from, to); };
        saved->setToolTip("Drag a row to reorder. Turn off alphabetical sorting for manual order.");
        saved->setAccessibleName("Saved docks");
        manage->addWidget(saved, 1);
        auto *tools = new QHBoxLayout;
        manage->addLayout(tools);
        disconnectBtn = ui::button(tools, "Reconnect");
        more = ui::button(tools, "More…");
        saved->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(saved, &QWidget::customContextMenuRequested, this, [this](QPoint pos) {
            int row = saved->rowAt(pos.y());
            if (row < 0)
                return;
            saved->selectRow(row);
            if (auto *d = current())
                menuFor(d)->popup(saved->viewport()->mapToGlobal(pos));
        });
        connect(more, &QPushButton::clicked, this, [this] {
            if (auto *d = current())
                menuFor(d)->popup(more->mapToGlobal(QPoint(0, more->height())));
        });
        tools->addStretch();
        edit = ui::button(tools, "Edit…");
        showDock = ui::button(tools, "Show");
        showDock->setProperty("class", "button-primary");
        auto *closeButton = ui::button(tools, "Close");
        message = ui::hint("");
        message->hide();
        layout->addWidget(message);
        auto *findShortcut = new QShortcut(QKeySequence::Find, addPage);
        findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(findShortcut, &QShortcut::activated, this, [this] {
            search->setFocus();
            search->selectAll();
        });
        for (QWidget *widget : QList<QWidget *>{picker, search, saved})
            widget->installEventFilter(this);

        connect(pages, &QTabWidget::currentChanged, this, [this](int page) {
            feedback();
            if (page == 0)
                prepare();
            else {
                editing.clear();
                pages->setTabText(0, "New dock");
                if (page == 1) {
                    refreshSaved();
                    saved->setFocus();
                } else {
                    actions();
                    if (page == 2)
                        margin->setFocus();
                    else
                        profiles->setFocus();
                }
            }
            if (lastTab != page) {
                lastTab = page;
                savePreferences();
            }
        });
        connect(cancel, &QPushButton::clicked, this, &Manager::reject);
        connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
        connect(reload, &QPushButton::clicked, this, [this] {
            feedback();
            refresh();
        });
        connect(search, &QLineEdit::textChanged, this, [this] {
            feedback();
            filter();
        });
        connect(name, &QLineEdit::textEdited, this, [this] {
            suggestedName.clear();
            feedback();
        });
        connect(reconnect, &QComboBox::currentIndexChanged, this, [this] {
            feedback();
            actions();
        });
        connect(saved, &QTableWidget::currentCellChanged, this, [this] { actions(); });
        connect(picker, &QTableWidget::itemSelectionChanged, this, [this] {
            feedback();
            actions();
        });
        connect(showDock, &QPushButton::clicked, this, [this] {
            if (auto d = current()) {
                display(d);
                close();
            }
        });
        connect(saved, &QTableWidget::cellDoubleClicked, this, [this] { showDock->click(); });
        connect(edit, &QPushButton::clicked, this, [this] {
            if (auto d = current())
                prepare(d);
        });
        connect(create, &QPushButton::clicked, this, [this] { assign(); });
        connect(picker, &QTableWidget::cellDoubleClicked, this, [this] { create->click(); });
        connect(disconnectBtn, &QPushButton::clicked, this, [this] {
            if (auto *d = current()) {
                if (d->target.hwnd && !d->blocked())
                    disconnectDock(d);
                else
                    reconnectDock(d);
            }
        });
        resize(720, 540);
        auto config = ui::read(file, &valid);
        if (!config.isEmpty() && (!config["docks"].isArray() || config["version"].toInt() != 1))
            valid = false;
        for (auto entry : config["docks"].toArray()) {
            auto s = Spec::parse(entry.toObject());
            if (!valid || !s.id.startsWith("wdn-") || s.name.isEmpty() || !add(s)) {
                valid = false;
                break;
            }
        }
        if (!valid) {
            message->setText("Could not load docks.json. Editing disabled to preserve the file.");
            message->show();
        }
        connect(&clock, &QTimer::timeout, this, [this] { tick(); });
    }
    void reloadBindings() {
        for (auto id : keys.keys())
            loadBinding(id, keys.value(id).key);
    }
    void start() {
        started = true;
        const int recovered = Surface::recoverOrphans();
        if (recovered)
            blog(LOG_INFO, "[%s] Recovered %d surviving windows", obs_module_name(), recovered);
        for (auto d : docks)
            if (d)
                registerKeys(d);
        if (valid)
            QTimer::singleShot(0, this, [this] { launchMissing(); });
        ui::mainWindow()->installEventFilter(this);
        clock.start(180);
    }
    bool eventFilter(QObject *object, QEvent *event) override {
        if (event->type() == QEvent::DevicePixelRatioChange ||
            event->type() == QEvent::ScreenChangeInternal) {
            for (auto d : docks)
                if (d && (object == frame(d) || object == ui::mainWindow()))
                    d->scheduleRefit();
        }
        if (event->type() == QEvent::WinIdChange || event->type() == QEvent::Show) {
            if (auto *w = qobject_cast<QDockWidget *>(object)) {
                for (auto d : docks)
                    if (d && frame(d) == w)
                        protectFloating(w, d->spec.locked);
            }
        }
        if (object == ui::mainWindow() &&
            (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && lockedSplitter(mouse->pos()))
                return true;
        }
        if (event->type() == QEvent::KeyPress && (object == saved || object == picker || object == search)) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (object == saved && pages->currentIndex() == 1 && key->modifiers() == Qt::NoModifier &&
                (key->key() == Qt::Key_F2 || key->key() == Qt::Key_Delete)) {
                auto *d = current();
                if (valid && d && !key->isAutoRepeat() && saved->item(saved->currentRow(), 0)->isSelected()) {
                    if (key->key() == Qt::Key_F2)
                        requestRename(d);
                    else
                        requestRemove(d);
                }
                return true;
            }
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                if (object == saved)
                    showDock->click();
                else
                    create->click();
                return true;
            }
            if (object == search && key->key() == Qt::Key_Down && !picker->isHidden()) {
                picker->setFocus();
                if (picker->currentRow() < 0) {
                    for (int i = 0; i < picker->rowCount(); ++i) {
                        if (!picker->isRowHidden(i) && (picker->item(i, 0)->flags() & Qt::ItemIsEnabled)) {
                            picker->selectRow(i);
                            break;
                        }
                    }
                }
                return true;
            }
        }
        return QDialog::eventFilter(object, event);
    }
    void openManager() {
        if (!isVisible()) {
            refreshSaved();
            if (lastTab == 0 || (lastTab == 1 && docks.empty()))
                prepare();
            else
                pages->setCurrentIndex(lastTab);
        }
        ui::present(this);
    }
    void reject() override {
        if (editing)
            pages->setCurrentIndex(1);
        else
            QDialog::reject();
    }
    void shutdown() {
        started = false;
        if (toast)
            delete toast.data();
        removeKeys(nullptr);
        ui::mainWindow()->removeEventFilter(this);
        clock.stop();
        rememberLayout();
        for (auto d : docks)
            if (d) {
                if (auto *w = frame(d)) {
                    w->removeEventFilter(this);
                    protectFloating(w, false);
                }
                d->attach({});
            }
    }
#ifdef PLUGIN_TEST
    void test();
#endif
};
QPointer<Manager> manager;
void handleEvent(obs_frontend_event event, void *) {
    if (!manager)
        return;
    if (event == OBS_FRONTEND_EVENT_PROFILE_CHANGED)
        manager->reloadBindings();
    if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
        manager->start();
#ifdef PLUGIN_TEST
        QTimer::singleShot(900, manager, [] { manager->test(); });
#endif
    }
    if (event == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN || event == OBS_FRONTEND_EVENT_EXIT) {
        manager->shutdown();
        delete manager.data();
    }
}
#ifdef PLUGIN_TEST
#include "dock-test.hpp"
#endif
} // namespace window_dock

bool obs_module_load(void) {
    using namespace window_dock;
#ifdef PLUGIN_TEST
    if (!qEnvironmentVariableIsSet("WDN_FIXTURE_PID"))
        return false;
#endif
    manager = new Manager;
    obs_frontend_add_tools_menu_item(
        obs_module_name(),
        [](void *) {
            if (manager)
                manager->openManager();
        },
        nullptr);
    obs_frontend_add_event_callback(handleEvent, nullptr);
    return true;
}

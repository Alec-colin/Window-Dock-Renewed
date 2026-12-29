// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "common.hpp"
#include <windows.h>
#include <dwmapi.h>
#include <QDockWidget>
#include <QUuid>
#include <QScopedValueRollback>
#include <QPlatformSurfaceEvent>
#include <QMouseEvent>
#include <QWindow>
#include <QRegularExpression>
#include <tlhelp32.h>
#include <thread>

namespace win {
// Use the actual HWND caption, including for a window already hosted by OBS.
// Do not trim or shorten it for exact matching.
inline QString caption(HWND h) {
    std::wstring buf(256, L'\0');
    for (;;) {
        int n = GetWindowTextW(h, buf.data(), int(buf.size()));
        if (n < int(buf.size()) - 1 || buf.size() >= 65536)
            return QString::fromWCharArray(buf.data(), n);
        buf.resize(buf.size() * 2);
    }
}
struct Target {
    HWND hwnd{};
    DWORD pid{};
    QString title, exe, type;
    bool sameWindow() const {
        DWORD actual = 0;
        wchar_t cls[256]{};
        return hwnd && GetWindowThreadProcessId(hwnd, &actual) && actual == pid &&
               GetClassNameW(hwnd, cls, 256) && type == QString::fromWCharArray(cls);
    }
    bool alive() const {
        return sameWindow() && (IsWindowVisible(hwnd) || (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD));
    }
};
inline QList<Target> windows() {
    QList<Target> result;
    EnumWindows(
        [](HWND h, LPARAM ctx) -> BOOL {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (!pid || pid == GetCurrentProcessId() || !IsWindowVisible(h) || h == GetShellWindow())
                return TRUE;
            DWORD cloaked = 0;
            DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
            if (cloaked)
                return TRUE;
            wchar_t cls[256]{};
            auto title = caption(h);
            GetClassNameW(h, cls, 256);
            QString type = QString::fromWCharArray(cls);
            if (type == "Shell_TrayWnd" || type == "Shell_SecondaryTrayWnd" || type == "Progman" ||
                type == "WorkerW" || type == "#32768" || type == "tooltips_class32")
                return TRUE;
            QString exe;
            if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                wchar_t path[32768];
                DWORD size = 32768;
                if (QueryFullProcessImageNameW(process, 0, path, &size))
                    exe = QString::fromWCharArray(path, size);
                CloseHandle(process);
            }
            if (title.isEmpty() && exe.isEmpty())
                return TRUE;
            reinterpret_cast<QList<Target> *>(ctx)->append(Target{h, pid, title, exe, type});
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&result));
    return result;
}
struct Spec {
    QString id, name, exe, type, title;
    bool flexible = false, reconnect = false;
    bool paused = false;
    QJsonObject layout;
    bool locked = false;
    int matchRule = 0, margin = 0, trim = 0, delay = 0;
    bool launch = false;
    int mode() const { return matchRule ? matchRule : !reconnect ? 0 : flexible ? 2 : 1; }
    QString modeName() const {
        static const QStringList labels{"Manual", "Exact title", "By app", "Contains", "Wildcard", "Regex"};
        return labels.value(mode(), "Invalid");
    }
    QRegularExpression expression() const {
        auto source = matchRule == 4 ? QRegularExpression::wildcardToRegularExpression(
                                           title, QRegularExpression::NonPathWildcardConversion)
                                     : title;
        return QRegularExpression("(*LIMIT_MATCH=25000)(*LIMIT_DEPTH=256)" + source,
                                  matchRule == 4 ? QRegularExpression::CaseInsensitiveOption
                                                 : QRegularExpression::NoPatternOption);
    }
    bool validRule() const {
        if (!matchRule)
            return true;
        return reconnect && !flexible && matchRule >= 3 && matchRule <= 5 && !title.trimmed().isEmpty() &&
               title.size() <= 512 && (matchRule == 3 || expression().isValid());
    }
    QJsonObject json() const {
        return {{"id", id},
                {"name", name},
                {"exe", exe},
                {"class", type},
                {"title", title},
                {"flexible", flexible},
                {"reconnect", reconnect},
                {"paused", paused},
                {"layout", layout},
                {"locked", locked},
                {"rule", matchRule},
                {"margin", margin},
                {"trim", trim},
                {"delay", delay},
                {"launch", launch}};
    }
    static Spec parse(const QJsonObject &o) {
        return {o["id"].toString(),      o["name"].toString(),  o["exe"].toString(),
                o["class"].toString(),   o["title"].toString(), o["flexible"].toBool(),
                o["reconnect"].toBool(), o["paused"].toBool(),  o["layout"].toObject(),
                o["locked"].toBool(),    o["rule"].toInt(),     o["margin"].toInt(),
                o["trim"].toInt(),       o["delay"].toInt(),    o["launch"].toBool()};
    }
    static QString stableClass(const QString &value) {
        // WPF appends a fresh GUID to HwndWrapper class names on every run.
        const int sep = value.lastIndexOf(';');
        if (value.startsWith("HwndWrapper[") && value.endsWith(']') && sep > 0 &&
            !QUuid(value.mid(sep + 1, value.size() - sep - 2)).isNull())
            return value.left(sep);
        return value;
    }
    bool matches(const Target &t) const {
        if (exe.isEmpty() || exe.compare(t.exe, Qt::CaseInsensitive) ||
            stableClass(type) != stableClass(t.type))
            return false;
        if (!matchRule)
            return flexible || (!reconnect && title.isEmpty()) || t.title == title;
        if (!validRule())
            return false;
        if (matchRule == 3)
            return t.title.contains(title, Qt::CaseInsensitive);
        return expression().match(t.title).hasMatch();
    }
};
// Keep the foreign window owned by its application. Its native Windows parent
// is this Qt widget only for the lifetime of the connection.
class Surface final : public QWidget {
    struct Placement {
        HWND host{}, owner{};
        LONG_PTR style{}, extended{};
        RECT bounds{};
        WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
    } saved;
    QLabel *notice;
    QWidget *viewport;
    int rim = 6;
    bool refitPending = false;
    Qt::Edges drag;
    QPoint startPoint;
    QRect startRect;
    bool changing = false, failed = false;
    ULONGLONG nextProbe = 0;
    bool deferredResize = false;
    QSize lastSize, constrainedSize;
    int lastCrop = 0;
    QString failure;

    Qt::Edges edges(QPoint point) const {
        if (spec.locked)
            return {};
        Qt::Edges e;
        if (point.x() < rim)
            e |= Qt::LeftEdge;
        else if (point.x() >= width() - rim)
            e |= Qt::RightEdge;
        if (point.y() < rim)
            e |= Qt::TopEdge;
        else if (point.y() >= height() - rim)
            e |= Qt::BottomEdge;
        return e;
    }
    void cursorFor(Qt::Edges e) {
        bool x = e.testFlag(Qt::LeftEdge) || e.testFlag(Qt::RightEdge);
        bool y = e.testFlag(Qt::TopEdge) || e.testFlag(Qt::BottomEdge);
        if (!x && !y) {
            unsetCursor();
            return;
        }
        if (x && y)
            setCursor(e.testFlag(Qt::LeftEdge) == e.testFlag(Qt::TopEdge) ? Qt::SizeFDiagCursor
                                                                          : Qt::SizeBDiagCursor);
        else
            setCursor(x ? Qt::SizeHorCursor : Qt::SizeVerCursor);
    }
    void mousePressEvent(QMouseEvent *e) override {
        auto *dock = qobject_cast<QDockWidget *>(parentWidget());
        if (e->button() == Qt::LeftButton && dock && edges(e->pos())) {
            drag = edges(e->pos());
            startPoint = e->globalPosition().toPoint();
            startRect = dock->geometry();
            cursorFor(drag);
            e->accept();
            return;
        }
        QWidget::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        auto *dock = qobject_cast<QDockWidget *>(parentWidget());
        if (spec.locked || !dock || !drag || !(e->buttons() & Qt::LeftButton)) {
            drag = {};
            cursorFor(edges(e->pos()));
            return;
        }
        auto delta = e->globalPosition().toPoint() - startPoint;
        QRect rect = startRect;
        const auto min = dock->minimumSizeHint().expandedTo(QSize(2 * rim + 1, 2 * rim + 1));
        if (drag & Qt::LeftEdge)
            rect.setLeft(qMin(rect.right() - min.width() + 1, rect.left() + delta.x()));
        if (drag & Qt::RightEdge)
            rect.setRight(qMax(rect.left() + min.width() - 1, rect.right() + delta.x()));
        if (drag & Qt::TopEdge)
            rect.setTop(qMin(rect.bottom() - min.height() + 1, rect.top() + delta.y()));
        if (drag & Qt::BottomEdge)
            rect.setBottom(qMax(rect.top() + min.height() - 1, rect.bottom() + delta.y()));
        if (dock->isFloating())
            dock->setGeometry(rect);
        else {
            if (drag & (Qt::LeftEdge | Qt::RightEdge))
                ui::mainWindow()->resizeDocks({dock}, {rect.width()}, Qt::Horizontal);
            if (drag & (Qt::TopEdge | Qt::BottomEdge))
                ui::mainWindow()->resizeDocks({dock}, {rect.height()}, Qt::Vertical);
        }
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (drag && e->button() == Qt::LeftButton) {
            drag = {};
            cursorFor(edges(e->pos()));
            e->accept();
        } else
            QWidget::mouseReleaseEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        drag = {};
        if (e->button() == Qt::LeftButton && !interactive()) {
            retry->click();
            e->accept();
        } else
            QWidget::mouseDoubleClickEvent(e);
    }

    static bool writeFlag(HWND h, int index, LONG_PTR value) {
        SetLastError(ERROR_SUCCESS);
        return SetWindowLongPtrW(h, index, value) != 0 || GetLastError() == ERROR_SUCCESS;
    }
    void help(const QString &text) {
        viewport->setVisible(text.isEmpty());
        notice->setText(text);
        notice->setVisible(!text.isEmpty());
        retry->setText(failed ? "Retry" : popped ? "Dock again" : "Reconnect");
        retry->setVisible(!text.isEmpty());
    }
    bool error(const QString &text) {
        failed = true;
        failure = text;
        help("Connection failed\n" + failure);
        return false;
    }
    // Window properties belong to the exact HWND and disappear when Windows
    // destroys it. They carry no executable commands or paths. A surviving
    // orphan can be restored even if OBS did not run the normal release path.
    static constexpr auto marker = L"WindowDockNext.Observer";
    static void forget(HWND h) {
        for (auto key : {marker, L"WDN.style", L"WDN.extended", L"WDN.left", L"WDN.top", L"WDN.width",
                         L"WDN.height", L"WDN.owner", L"WDN.pid"})
            RemovePropW(h, key);
    }
    static bool remember(HWND h, const Placement &p) {
        auto put = [h](LPCWSTR key, LONG_PTR value) {
            return SetPropW(h, key, reinterpret_cast<HANDLE>(value));
        };
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        const auto r = p.bounds;
        if (put(L"WDN.pid", pid) && put(L"WDN.style", p.style) && put(L"WDN.extended", p.extended) &&
            put(L"WDN.owner", reinterpret_cast<LONG_PTR>(p.owner)) && put(L"WDN.left", r.left) &&
            put(L"WDN.top", r.top) && put(L"WDN.width", r.right - r.left) &&
            put(L"WDN.height", r.bottom - r.top) && put(marker, GetCurrentProcessId()))
            return true;
        forget(h);
        return false;
    }
    static bool recoverWindow(HWND h) {
        auto get = [h](LPCWSTR key) { return reinterpret_cast<LONG_PTR>(GetPropW(h, key)); };
        const DWORD observer = DWORD(get(marker));
        if (!observer || observer == GetCurrentProcessId())
            return false;
        HANDLE previous = OpenProcess(SYNCHRONIZE, FALSE, observer);
        if (previous) {
            auto result = WaitForSingleObject(previous, 0);
            CloseHandle(previous);
            if (result != WAIT_OBJECT_0)
                return false;
        } else if (GetLastError() != ERROR_INVALID_PARAMETER)
            return false;
        DWORD pid = 0, ownerPid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (!pid || pid != DWORD(get(L"WDN.pid")) || GetAncestor(h, GA_PARENT) != GetDesktopWindow())
            return false;
        const auto style = get(L"WDN.style");
        int width = int(get(L"WDN.width")), height = int(get(L"WDN.height"));
        if ((style & WS_CHILD) || width <= 0 || height <= 0)
            return false;
        if (!writeFlag(h, GWL_STYLE, style) || !writeFlag(h, GWL_EXSTYLE, get(L"WDN.extended")))
            return false;
        auto owner = reinterpret_cast<HWND>(get(L"WDN.owner"));
        if (owner && GetWindowThreadProcessId(owner, &ownerPid) && ownerPid == pid)
            writeFlag(h, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
        if (!SetWindowPos(h, nullptr, int(get(L"WDN.left")), int(get(L"WDN.top")), width, height,
                          SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW))
            return false;
        forget(h);
        return true;
    }
    bool release(bool destroying = false) {
        if (!saved.host)
            return true;
        // Native host destruction cannot wait for a retry. Always attempt
        // detachment before Qt destroys the parent during shutdown.
        if (!destroying && !responsive())
            return false;
        HWND h = target.hwnd;
        if (target.sameWindow()) {
            // Detach before Qt destroys the native host. Never send WM_CLOSE.
            if (GetParent(h) == saved.host) {
                SetParent(h, nullptr);
                if (GetParent(h) == saved.host)
                    return error("Windows could not release the window. Try again.");
            }
            if (!GetAncestor(h, GA_PARENT) || GetAncestor(h, GA_PARENT) == GetDesktopWindow()) {
                writeFlag(h, GWL_STYLE, saved.style);
                writeFlag(h, GWL_EXSTYLE, saved.extended);
                if (saved.owner && IsWindow(saved.owner))
                    writeFlag(h, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(saved.owner));
                const auto &r = saved.bounds;
                auto order = (saved.extended & WS_EX_TOPMOST) ? HWND_TOPMOST : HWND_NOTOPMOST;
                SetWindowPos(h, order, r.left, r.top, r.right - r.left, r.bottom - r.top,
                             SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
                if (saved.style & (WS_MAXIMIZE | WS_MINIMIZE))
                    SetWindowPlacement(h, &saved.placement);
            }
            forget(h);
        }
        saved = {};
        nextProbe = 0;
        deferredResize = false;
        lastSize = {};
        constrainedSize = {};
        return true;
    }
    void fit(bool checked = false) {
        if (!interactive())
            return;
        RECT r{};
        if (!GetClientRect(saved.host, &r) || r.right <= 0 || r.bottom <= 0)
            return;
        const int crop = qRound(spec.trim * viewport->devicePixelRatioF());
        r.top = -crop;
        QSize size(r.right, r.bottom + crop);
        // Some apps implement their own sizing grips even without WS_THICKFRAME.
        // Repair independent resizes, but avoid fighting a fixed app minimum.
        if (size == lastSize && crop == lastCrop) {
            RECT actual{};
            if (!GetWindowRect(target.hwnd, &actual))
                return;
            MapWindowPoints(nullptr, saved.host, reinterpret_cast<POINT *>(&actual), 2);
            if (EqualRect(&actual, &r)) {
                constrainedSize = {};
                return;
            }
            QSize observed(actual.right - actual.left, actual.bottom - actual.top);
            if (constrainedSize == observed)
                return;
            constrainedSize = observed;
        } else
            constrainedSize = {};
        if (!checked && !responsive()) {
            lastSize = {};
            return;
        }
        if (SetWindowPos(target.hwnd, HWND_TOP, 0, -crop, size.width(), size.height(),
                         SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW)) {
            lastSize = size;
            lastCrop = crop;
        } else {
            release();
            error("Windows could not resize this window.");
        }
    }
    void embed() {
        HWND h = target.hwnd;
        HWND host = reinterpret_cast<HWND>(viewport->winId());
        if (!host || !target.alive())
            return;
        DWORD_PTR answer = 0;
        if (!SendMessageTimeoutW(h, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 150, &answer)) {
            error("Cannot reach the window. Check that both apps are responding and have the same "
                  "permissions.");
            return;
        }
        Placement before;
        before.host = host;
        before.owner = GetWindow(h, GW_OWNER);
        before.style = GetWindowLongPtrW(h, GWL_STYLE);
        before.extended = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if ((before.style & WS_CHILD) || !GetWindowRect(h, &before.bounds) ||
            !GetWindowPlacement(h, &before.placement)) {
            error("Select a standalone application window.");
            return;
        }
        // A popup owner (e.g. a chat tool window) is different from a child
        // parent. Preserve it and the exact flags instead of guessing on exit.
        auto child = (before.style & ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX |
                                       WS_MAXIMIZEBOX | WS_MINIMIZE | WS_MAXIMIZE)) |
                     WS_CHILD | WS_VISIBLE;
        auto ex = before.extended & ~(WS_EX_APPWINDOW | WS_EX_TOPMOST | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE |
                                      WS_EX_DLGMODALFRAME | WS_EX_STATICEDGE);
        if (GetPropW(h, marker)) {
            error("Another OBS session owns this window or recovery is pending.");
            return;
        }
        if (!remember(h, before) || !writeFlag(h, GWL_STYLE, child)) {
            auto code = GetLastError();
            forget(h);
            error(QString("Windows blocked docking (error %1). Check app permissions.").arg(code));
            return;
        }
        saved = before;
        const bool styled = writeFlag(h, GWL_EXSTYLE, ex);
        if (styled)
            SetParent(h, host);
        const auto code = GetLastError();
        if (!styled || GetParent(h) != host) {
            release();
            error(
                QString("Window attachment failed (Windows error %1). Check permissions and display scaling.")
                    .arg(code));
            return;
        }
        help({});
        fit();
    }

  public:
    static int recoverOrphans() {
        int count = 0;
        EnumWindows(
            [](HWND h, LPARAM ctx) -> BOOL {
                if (recoverWindow(h))
                    ++*reinterpret_cast<int *>(ctx);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&count));
        return count;
    }
    QString problem() const { return failure; }
    HWND pending = nullptr;
    ULONGLONG due = 0, retryAfter = 0;
    bool ready(const Target &t, ULONGLONG now) {
        if (failed && last.hwnd == t.hwnd && last.pid == t.pid && now < retryAfter)
            return false;
        if (!spec.delay)
            return true;
        if (pending != t.hwnd) {
            pending = t.hwnd;
            due = now + 1000ULL * spec.delay;
        }
        return now >= due;
    }
    Spec spec;
    Target target, last;
    QPushButton *retry;
    bool popped = false, ambiguous = false;
    bool disconnectPending = false, pendingPopOut = false;
    // SetParent can join input queues, making timeouts unreliable from
    // the UI thread. Use an independent queue and never leave a worker
    // running after a probe or touch Qt from the worker.
    bool responsive() {
        if (!interactive())
            return true;
        if (GetTickCount64() < nextProbe)
            return false;
        bool ok = false;
        try {
            std::thread probe([h = target.hwnd, &ok] {
                DWORD_PTR answer{};
                ok = SendMessageTimeoutW(h, WM_NULL, 0, 0, SMTO_BLOCK | SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT,
                                         45, &answer) != 0;
            });
            probe.join();
        } catch (const std::system_error &) {
            ok = false;
        }
        nextProbe = ok ? 0 : GetTickCount64() + 350;
        return ok;
    }
    bool automatic() const { return spec.reconnect && !spec.paused && !popped; }
    QString status() const {
        if (disconnectPending)
            return "Disconnecting";
        if (failed)
            return "Failed";
        if (interactive())
            return "Docked";
        if (popped)
            return "Popped out";
        if (target.hwnd)
            return "Connecting";
        if (!automatic())
            return "Disconnected";
        if (pending)
            return "Delayed";
        return ambiguous ? "Multiple matches" : "Waiting";
    }
    QSize minimumSizeHint() const override { return {2 * rim + 1, 2 * rim + 1}; }
    void setMargin(int pixels) {
        const int width = qBound(2, pixels, 12);
        if (width == rim)
            return;
        rim = width;
        drag = {};
        unsetCursor();
        layout()->setContentsMargins(rim, rim, rim, rim);
        updateGeometry();
        resizeViewport();
    }
    explicit Surface(Spec s) : spec(s) {
        setAttribute(Qt::WA_DontCreateNativeAncestors);
        setAttribute(Qt::WA_NativeWindow);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMouseTracking(true);
        viewport = new QWidget(this);
        viewport->setAttribute(Qt::WA_NativeWindow);
        viewport->installEventFilter(this);
        viewport->hide();
        auto *layout = new QVBoxLayout(this);
        layout->setSizeConstraint(QLayout::SetNoConstraint);
        layout->setContentsMargins(rim, rim, rim, rim);
        layout->addStretch();
        notice = ui::hint("");
        notice->setAttribute(Qt::WA_TransparentForMouseEvents);
        notice->setAlignment(Qt::AlignCenter);
        notice->setMargin(8);
        layout->addWidget(notice);
        retry = new QPushButton("Retry");
        layout->addWidget(retry, 0, Qt::AlignHCenter);
        layout->addStretch();
        updateView();
    }
    ~Surface() override {
        changing = true;
        release(true);
        viewport->removeEventFilter(this);
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == viewport &&
            (e->type() == QEvent::DevicePixelRatioChange || e->type() == QEvent::ScreenChangeInternal))
            scheduleRefit();
        if (obj == viewport && e->type() == QEvent::PlatformSurface && saved.host &&
            static_cast<QPlatformSurfaceEvent *>(e)->surfaceEventType() ==
                QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            QScopedValueRollback<bool> lock(changing, true);
            release(true);
        }
        return QWidget::eventFilter(obj, e);
    }
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        resizeViewport();
    }
    // Qt delivers screen/DPI notifications before the native child client
    // rectangle settles. Measure it once more on the following event loop.
    void scheduleRefit() {
        drag = {};
        if (refitPending)
            return;
        refitPending = true;
        QTimer::singleShot(0, this, [this] {
            refitPending = false;
            lastSize = {};
            constrainedSize = {};
            resizeViewport();
        });
    }
    void resizeViewport() {
        if (changing)
            return;
        QScopedValueRollback<bool> lock(changing, true);
        if (!responsive()) {
            deferredResize = true;
            return;
        }
        deferredResize = false;
        viewport->setGeometry(rim, rim, qMax(1, width() - 2 * rim), qMax(1, height() - 2 * rim));
        fit(true);
    }
    bool attach(const Target &t) {
        if (changing)
            return false;
        pending = nullptr;
        if (t.hwnd && t.hwnd == target.hwnd && t.pid == target.pid && interactive() && !failed)
            return true;
        {
            QScopedValueRollback<bool> lock(changing, true);
            if (!release())
                return false;
            if (target.sameWindow())
                last = target;
            target = t;
            disconnectPending = false;
            nextProbe = 0;
            deferredResize = false;
            if (t.hwnd)
                last = t;
            ambiguous = false;
            failed = false;
            failure.clear();
        }
        updateView();
        return !failed;
    }
    bool interactive() const {
        return saved.host && target.sameWindow() && GetParent(target.hwnd) == saved.host;
    }
    bool blocked() const { return failed; }
#ifdef PLUGIN_TEST
    QWidget *testViewport() const { return viewport; }
    static bool testRecovery(const Target &app) {
        HWND h = app.hwnd;
        Placement before;
        before.style = GetWindowLongPtrW(h, GWL_STYLE);
        before.extended = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if (!GetWindowRect(h, &before.bounds) || !remember(h, before))
            return false;
        if (recoverWindow(h))
            return false; // live session must remain untouched
        SetPropW(h, marker, reinterpret_cast<HANDLE>(UINT_PTR(0xfffffffe)));
        writeFlag(h, GWL_STYLE, before.style & ~WS_CAPTION);
        bool ok = recoverWindow(h) && !GetPropW(h, marker) && GetWindowLongPtrW(h, GWL_STYLE) == before.style;
        if (!ok) {
            forget(h);
            writeFlag(h, GWL_STYLE, before.style);
        }
        return ok;
    }
#endif
    void updateView() {
        if (changing)
            return;
        if (deferredResize && !disconnectPending && GetTickCount64() >= nextProbe)
            resizeViewport();
        QScopedValueRollback<bool> lock(changing, true);
        if (target.hwnd && !target.sameWindow()) {
            saved = {};
            target = {};
            nextProbe = 0;
            failed = false;
            lastSize = {};
            constrainedSize = {};
        }
        if (failed)
            return;
        if (!target.hwnd) {
            help(popped         ? "Popped out"
                 : !automatic() ? "Disconnected"
                 : pending      ? "Waiting to reconnect…"
                 : ambiguous    ? "Multiple matches. Choose a window."
                                : "Waiting for " + QFileInfo(spec.exe).completeBaseName());
            return;
        }
        if (saved.host && !interactive()) {
            release();
            error("The app detached its window.");
            return;
        }
        if (!isVisible() || window()->isMinimized())
            return;
        if (saved.host)
            fit();
        else if (target.alive()) {
            embed();
            // Keep a failed standalone window selectable. Manual Retry uses
            // last, while automatic matching can rescan the open windows.
            if (failed && !saved.host) {
                last = target;
                target = {};
                retryAfter = GetTickCount64() + 1000;
            }
        } else
            help("Waiting for the window to become visible");
    }
};
} // namespace win

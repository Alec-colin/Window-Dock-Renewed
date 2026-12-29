// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "windows.hpp"
#include <QDrag>
#include <QMimeData>
#include <QProcess>
#include <QPainter>
#include <QScreen>
#include <functional>

namespace win {
class DockTable final : public QTableWidget {
    int from = -1;
    void startDrag(Qt::DropActions) override {
        if (!dragEnabled() || currentRow() < 0)
            return;
        from = currentRow();
        QDrag drag(this);
        drag.setMimeData(model()->mimeData(selectionModel()->selectedIndexes()));
        drag.setPixmap(viewport()->grab(visualItemRect(item(from, 0))));
        drag.exec(Qt::MoveAction);
        from = -1;
    }
    void dropEvent(QDropEvent *e) override {
        if (e->source() != this || from < 0 || from >= rowCount() || !dragEnabled())
            return;
        auto p = e->position().toPoint();
        int dest = rowAt(p.y());
        if (dest < 0)
            dest = rowCount();
        else if (p.y() > visualItemRect(item(dest, 0)).center().y())
            ++dest;
        if (dest > from)
            --dest;
        if (dest != from && reorder)
            reorder(from, dest);
        e->setDropAction(Qt::MoveAction);
        e->accept();
    }

  public:
    std::function<void(int, int)> reorder;
    bool dragging() const { return from >= 0; }
    DockTable(int rows, int cols) : QTableWidget(rows, cols) {
        setDragDropMode(QAbstractItemView::InternalMove);
        setDragDropOverwriteMode(false);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
    }
};

// An independent, short-lived outline. Never change the target's frame,
// opacity, focus or z-order just to identify it.
class Outline final : public QWidget {
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setPen(QPen(QColor("#29c5ff"), 6));
        p.drawRect(rect().adjusted(3, 3, -3, -3));
    }

  public:
    explicit Outline(QWidget *parent)
        : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput |
                              Qt::WindowDoesNotAcceptFocus) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    static bool flash(QWidget *parent, const Target &t) {
        RECT r{};
        if (!t.alive() || IsIconic(t.hwnd) || !GetWindowRect(t.hwnd, &r))
            return false;
        auto *outline = new Outline(parent);
        outline->show();
        auto hwnd = reinterpret_cast<HWND>(outline->winId());
        bool ok = SetWindowPos(hwnd, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                               SWP_NOACTIVATE | SWP_SHOWWINDOW) != 0;
        QTimer::singleShot(1200, outline, &QObject::deleteLater);
        return ok;
    }
};

inline bool launchable(const QString &path) {
    if (path.size() < 4 || !path.at(0).isLetter() || path.at(1) != ':' ||
        (path.at(2) != '\\' && path.at(2) != '/') || path.mid(2).contains(':') ||
        !path.endsWith(".exe", Qt::CaseInsensitive) || path.contains(QChar::Null))
        return false;
    const auto root = QDir::toNativeSeparators(path.left(3));
    if (GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16())) != DRIVE_FIXED)
        return false;
    QFileInfo info(path);
    return info.isFile() && info.isAbsolute() && !info.isSymLink() &&
           info.fileName().compare("obs64.exe", Qt::CaseInsensitive) != 0;
}
// Include applications minimized to the notification area. When an identically
// named process cannot be inspected, conservatively avoid launching a duplicate.
inline bool processRunning(const QString &exe) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return true;
    PROCESSENTRY32W p{sizeof(p)};
    const QString fileName = QFileInfo(exe).fileName();
    bool found = false;
    for (BOOL ok = Process32FirstW(snapshot, &p); ok; ok = Process32NextW(snapshot, &p)) {
        if (fileName.compare(QString::fromWCharArray(p.szExeFile), Qt::CaseInsensitive))
            continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.th32ProcessID);
        if (!process) {
            found = true;
            break;
        }
        wchar_t path[32768];
        DWORD size = 32768;
        found =
            !QueryFullProcessImageNameW(process, 0, path, &size) ||
            !QDir::toNativeSeparators(exe).compare(QString::fromWCharArray(path, size), Qt::CaseInsensitive);
        CloseHandle(process);
        if (found)
            break;
    }
    CloseHandle(snapshot);
    return found;
}
inline QString diagnose(const Target &t, bool owned) {
    if (!t.alive())
        return "Window unavailable. Open the app and refresh the window list.";
    QStringList reasons;
    if (owned)
        reasons << "This window belongs to another dock. Disconnect that dock first.";
    else if (GetWindowLongPtrW(t.hwnd, GWL_STYLE) & WS_CHILD)
        reasons << "This is already a child window. Pick the standalone window.";
    if (t.exe.isEmpty())
        reasons << "The application path is unavailable. Only manual matching is possible.";
    if (IsIconic(t.hwnd))
        reasons << "The window is minimized. Restore it before docking.";
    DWORD_PTR answer = 0;
    SetLastError(0);
    if (!SendMessageTimeoutW(t.hwnd, WM_NULL, 0, 0, SMTO_BLOCK | SMTO_ABORTIFHUNG, 200, &answer)) {
        if (GetLastError() == ERROR_ACCESS_DENIED)
            reasons << "Windows denied access. Run OBS and the app with matching permissions.";
        else
            reasons << "The window did not respond within 200 ms. Wait for the app to finish loading.";
    }
    if (!AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(t.hwnd), GetThreadDpiAwarenessContext()))
        reasons << "The app uses a different DPI mode. Check its sizing after docking or moving between "
                   "monitors.";
    if (reasons.isEmpty())
        reasons << "No obvious blockers. Actual docking still depends on the application.";
    return reasons.join("\n");
}

inline void loadBinding(obs_hotkey_id id, const QByteArray &name) {
    auto *config = obs_frontend_get_profile_config();
    if (!config || id == OBS_INVALID_HOTKEY_ID)
        return;
    auto *json = config_get_string(config, "Hotkeys", name.constData());
    auto *obj = json ? obs_data_create_from_json(json) : nullptr;
    auto *array = obj ? obs_data_get_array(obj, "bindings") : nullptr;
    if (array)
        obs_hotkey_load(id, array);
    else
        obs_hotkey_load_bindings(id, nullptr, 0);
    obs_data_array_release(array);
    obs_data_release(obj);
}
} // namespace win

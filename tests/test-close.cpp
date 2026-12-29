// SPDX-License-Identifier: GPL-2.0-only
// Test harness used to compare OBS shutdown logs with and without the plugins.
#include "common.hpp"
#include <QDockWidget>
#include <QProcess>
#include <windows.h>
#include <tlhelp32.h>
// Only count the disposable executable beside the portable OBS binary.
static void launchTest(QMainWindow *main) {
    auto *dock = main->findChild<QDockWidget *>("wdn-launch-first");
    if (!dock) {
        ui::check(false, "Missing launch test dock");
        main->close();
        return;
    }
    ShowWindow(reinterpret_cast<HWND>(main->winId()), SW_SHOWNOACTIVATE);
    dock->show();
    QTimer::singleShot(3200, main, [main, dock] {
        auto expected = QCoreApplication::applicationDirPath() + "/wdn-launch-fixture.exe";
        auto processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{sizeof(entry)};
        int count = 0;
        DWORD pid = 0;
        if (processes != INVALID_HANDLE_VALUE) {
            for (BOOL ok = Process32FirstW(processes, &entry); ok; ok = Process32NextW(processes, &entry)) {
                if (_wcsicmp(entry.szExeFile, L"wdn-launch-fixture.exe") != 0)
                    continue;
                auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
                if (!process)
                    continue;
                wchar_t path[32768];
                DWORD size = 32768;
                if (QueryFullProcessImageNameW(process, 0, path, &size) &&
                    !expected.compare(QDir::fromNativeSeparators(QString::fromWCharArray(path, size)),
                                      Qt::CaseInsensitive)) {
                    ++count;
                    pid = entry.th32ProcessID;
                }
                CloseHandle(process);
            }
            CloseHandle(processes);
        }
        ui::check(count == 1, "Two launch rules share one fixture process");
        struct State {
            DWORD pid;
            bool connected;
        } state{pid, false};
        EnumChildWindows(
            reinterpret_cast<HWND>(dock->winId()),
            [](HWND h, LPARAM ctx) -> BOOL {
                auto &state = *reinterpret_cast<State *>(ctx);
                DWORD pid = 0;
                GetWindowThreadProcessId(h, &pid);
                if (pid && pid == state.pid && IsWindowVisible(h))
                    state.connected = true;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&state));
        ui::check(state.connected, "Started app attached to matching dock after reconnect delay");
        main->close();
    });
}
// Optional recovery test. The only child launched here is the local test
// fixture that the integration test copies beside its portable obs64.exe.
static void recoveryTest(QMainWindow *main, bool first) {
    auto *frame = main->findChild<QDockWidget *>("wdn-recovery-test");
    if (!frame) {
        ui::check(false, "Missing test dock");
        main->close();
        return;
    }
    ShowWindow(reinterpret_cast<HWND>(main->winId()), SW_SHOWNOACTIVATE);
    auto *process = new QProcess(main);
    process->setProgram(QCoreApplication::applicationDirPath() + "/dock-fixture.exe");
    process->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *a) { a->flags |= CREATE_NO_WINDOW; });
    auto connected = [frame, process] {
        if (process->state() != QProcess::Running)
            return false;
        struct Match {
            DWORD pid;
            bool found;
        } match{DWORD(process->processId()), false};
        EnumChildWindows(
            reinterpret_cast<HWND>(frame->winId()),
            [](HWND h, LPARAM param) -> BOOL {
                DWORD pid = 0;
                GetWindowThreadProcessId(h, &pid);
                auto &m = *reinterpret_cast<Match *>(param);
                if (pid == m.pid && IsWindowVisible(h))
                    m.found = true;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&match));
        return match.found;
    };
    process->start();
    if (first) {
        frame->setFloating(true);
        frame->setGeometry(155, 140, 480, 360);
        frame->show();
    }
    QTimer::singleShot(3600, main, [=] {
        auto g = frame->geometry();
        blog(LOG_INFO, "[Test layout] %d,%d %dx%d", g.x(), g.y(), g.width(), g.height());
        ui::check(connected(), "Fixture attached after OBS startup");
        if (first) {
            process->kill();
            process->waitForFinished(1200);
            QTimer::singleShot(650, main, [=] { process->start(); });
        } else {
            ui::check(frame->isFloating() && g == QRect(155, 140, 480, 360),
                      "Position and size retained after OBS restart");
            ui::check(!frame->features(), "Individual dock lock restored after OBS restart");
        }
    });
    QTimer::singleShot(first ? 8200 : 4200, main, [=] {
        if (first)
            ui::check(connected(), "App process restarted and reconnected");
        process->kill();
        process->waitForFinished(1200);
        main->close();
    });
}
OBS_DECLARE_MODULE()
bool obs_module_load(void) {
    if (!qEnvironmentVariableIsSet("WDN_SMOKE_TEST"))
        return false;
    obs_frontend_add_event_callback(
        [](obs_frontend_event e, void *) {
            if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
                auto *w = ui::mainWindow();
                if (qEnvironmentVariableIsSet("WDN_LAUNCH_TEST")) {
                    launchTest(w);
                    return;
                }
                if (qEnvironmentVariableIsSet("WDN_RESTART_TEST")) {
                    recoveryTest(w, qEnvironmentVariable("WDN_RESTART_TEST") == "first");
                    return;
                }
                QTimer::singleShot(1800, w, [w] { w->close(); });
            }
        },
        nullptr);
    return true;
}

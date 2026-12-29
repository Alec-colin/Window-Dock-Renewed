// SPDX-License-Identifier: GPL-2.0-only
// Included only in the integration test build.
void Manager::test() {
    auto pid = qEnvironmentVariableIntValue("WDN_FIXTURE_PID");
    if (!pid || !docks.isEmpty()) {
        ui::check(false, "Expected clean test profile");
        return;
    }
    auto *main = ui::mainWindow();
    ui::check(windowTitle() == "Window Dock Renewed" &&
                  QString::fromUtf8(obs_get_module_name(obs_current_module())) == windowTitle(),
              "Window Dock Renewed manager and OBS module display name");
    if (!IsWindowVisible(reinterpret_cast<HWND>(main->winId()))) {
        ShowWindow(reinterpret_cast<HWND>(main->winId()), SW_SHOWNOACTIVATE);
    }
    QTimer::singleShot(10300, main, [main] { main->close(); });
    // Leave room for both expanding and shrinking the right splitter even
    // when OBS starts with a compact layout on the test monitor.
    main->resize(qMax(main->width(), 1600), qMax(main->height(), 900));
    Target fixture{};
    for (auto t : windows())
        if (t.pid == DWORD(pid) && (t.type == "WDNIsolatedFixture" || (t.type.startsWith("HwndWrapper[") &&
                                                                       t.title.startsWith("Track test — "))))
            fixture = t;
    ui::check(fixture.title.contains("🎙"), "Unicode window discovery");
    if (!fixture.alive())
        return;
    auto h = fixture.hwnd;
    RECT original{};
    GetWindowRect(h, &original);
    auto originalStyle = GetWindowLongPtrW(h, GWL_STYLE);
    auto originalEx = GetWindowLongPtrW(h, GWL_EXSTYLE);
    auto originalOwner = GetWindow(h, GW_OWNER);
    auto wrapper = Spec{};
    wrapper.exe = fixture.exe;
    wrapper.type = "HwndWrapper[Streamer.bot.exe;UI;2ab12170-c43b-4cae-9140-0e9c1de1d8c5]";
    wrapper.title = "Chat";
    auto changed = fixture;
    changed.title = "Chat";
    changed.type = "HwndWrapper[Streamer.bot.exe;UI;bd5f7011-2840-4cf5-a9b8-a4a5bbb96143]";
    ui::check(wrapper.matches(changed), "WPF reconnect across class GUIDs");
    changed.title = "Other";
    ui::check(!wrapper.matches(changed), "WPF exact title required");
    changed.title = wrapper.title;
    changed.type = "HwndWrapper[Streamer.bot.exe;DifferentThread;bd5f7011-2840-4cf5-a9b8-a4a5bbb96143]";
    ui::check(!wrapper.matches(changed), "WPF class prefix required");
    auto rule = wrapper;
    changed.type = rule.type;
    changed.title = "Live CHAT / 音声";
    rule.reconnect = true;
    rule.matchRule = 3;
    rule.title = "chat";
    ui::check(rule.matches(changed), "Case-insensitive contains matching");
    rule.matchRule = 4;
    rule.title = "Live * / ??";
    ui::check(rule.matches(changed), "Wildcard matches Unicode and slashes");
    rule.matchRule = 5;
    rule.title = "^Live (CHAT|Events) / .+$";
    ui::check(rule.matches(changed), "Regular expression matching");
    changed.exe = "unrelated.exe";
    ui::check(!rule.matches(changed), "Pattern matching still checks executable");
    rule.title = "[";
    ui::check(!rule.validRule(), "Invalid regex rejected");
    ui::check(processRunning(fixture.exe) && launchable(fixture.exe) && !launchable("relative.exe") &&
                  !launchable("//server/share/app.exe"),
              "Startup eligibility and existing process detection");
    ui::check(diagnose({}, false).contains("unavailable") && diagnose(fixture, true).contains("another dock"),
              "Compatibility detects missing and occupied windows");
    if (fixture.type == "WDNIsolatedFixture")
        ui::check(Surface::testRecovery(fixture),
                  "Surviving window restored only for an expired OBS session");
    refreshSaved();
    auto savedSettings = ui::read(preferences);
    ui::check(lastTab == savedSettings["tab"].toInt(1) &&
                  margin->value() == savedSettings["margin"].toInt(6) &&
                  alphabetical->isChecked() == savedSettings["alphabetical"].toBool(),
              "Manager reloads preferences at startup");
    alphabetical->setChecked(false);
    margin->setValue(6);
    prepare();
    ui::check(!pages->isTabEnabled(1) && !create->isEnabled(), "Empty manager opens on the picker");
    ui::check(importNew->isEnabled() && !importNew->isHidden() && !exportSaved->isEnabled(),
              "Import available before the first dock");
    pages->setCurrentIndex(2);
    grab().save("window-dock-settings.png");
    ui::check(ui::read(preferences)["tab"].toInt() == 2 && lastTab == 2, "Settings tab persisted");
    bool hasVersion = false, hasLinks = false;
    for (auto *label : pages->widget(2)->findChildren<QLabel *>()) {
        hasVersion |= label->text().contains(version);
        hasLinks |= label->openExternalLinks() && label->text().contains("github.com/Alec-colin") &&
                    label->text().contains("github.com/OVERKLOC/window-dock");
    }
    ui::check(hasVersion && hasLinks, "About includes build version and both GitHub links");
    pages->setCurrentIndex(0);
    ui::check(fitToScreen({640, 420}, {1., .5}, {-1920, 0, 1920, 1080}) == QRect(-640, 330, 640, 420),
              "Scaled monitor preserves logical width and relative position");
    ui::check(fitToScreen({1600, 900}, {-.5, 2.}, {0, 20, 1280, 720}) == QRect(0, 20, 1280, 720),
              "Oversized floating dock fits the available display");
    auto sample = [](QString title, QString exe) {
        return Target{nullptr, 0, title, qEnvironmentVariable("SystemRoot") + exe, {}};
    };
    fillPicker({sample("Audio Mixer", "/System32/SndVol.exe"),
                sample("Broadcast notes.txt — Notepad", "/System32/notepad.exe"),
                sample("Calculator", "/System32/calc.exe"), sample("Clips — File Explorer", "/explorer.exe"),
                sample("Recordings — File Explorer", "/explorer.exe"),
                sample("Volume controls", "/System32/SndVol.exe")});
    picker->selectRow(0);
    reconnect->setCurrentIndex(1);
    ui::check(name->text() == "Audio Mixer", "Exact match suggests selected title");
    picker->selectRow(1);
    ui::check(name->text() == "Broadcast notes.txt — Notepad", "Changing window updates title");
    picker->selectRow(0);
    grab().save("window-dock.png");
    expand->setChecked(true);
    reconnect->setCurrentIndex(4);
    pattern->setText("Audio*");
    delay->setValue(3);
    customMargin->setValue(8);
    grab().save("window-dock-options.png");
    delay->setValue(0);
    customMargin->setValue(1);
    expand->setChecked(false);
    reconnect->setCurrentIndex(2);
    ui::check(name->text().isEmpty(), "Application-only clears title suggestion");
    name->setText("Audio controls");
    search->setText("no-results-123456");
    ui::check(!create->isEnabled() && !empty->isHidden(), "No match clears selection");
    search->clear();
    fillPicker({fixture});
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QApplication::sendEvent(search, &down);
    ui::check(picker->currentRow() == 0 && create->isEnabled(), "Keyboard selection");
    search->setText("音声");
    if (!create->isEnabled())
        search->setText("Track test");
    ui::check(create->isEnabled(), "Search selects available match");
    ui::check(Outline::flash(this, fixture) && GetParent(h) == originalOwner,
              "Highlight leaves the window on the desktop");
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(search, &enter);
    if (docks.empty()) {
        ui::check(false, "Add dock");
        return;
    }
    auto d = docks.first();
    ui::check(keys.size() == 4, "Four native OBS hotkeys registered per dock");
    bool namesOk = true;
    for (const auto &binding : keys)
        namesOk &= binding.key.startsWith("WindowDockNext.") &&
                   keyLabel(binding.dock, binding.action).startsWith("Window Dock Renewed · ");
    ui::check(namesOk, "Renewed hotkey labels retain original OBS binding IDs");
    for (auto id : keys.keys())
        if (keys[id].action == 2)
            obs_hotkey_trigger_routed_callback(id, true);
    QTimer::singleShot(150, this, [this, d] {
        ui::check(d->spec.locked, "OBS hotkey invokes dock action on the UI thread");
        setLocked(d, false);
    });
    ui::check(d && frame(d) && !frame(d)->isFloating(), "Dock inside OBS");
    auto copy = Spec::parse(ui::read(file)["docks"].toArray().first().toObject());
    auto next = fixture;
    next.title = "Streaming";
    ui::check(copy.matches(next), "Persistent app match");
    copy.flexible = false;
    ui::check(!copy.matches(next), "Exact match rejects changed title");
    ui::check(pages->currentIndex() == 1 && current() == d, "New dock selected on Saved docks");
    pages->setCurrentIndex(0);
    openManager();
    ui::check(pages->currentIndex() == 0 && ui::read(preferences)["tab"].toInt(-1) == 0,
              "Reopen manager on New dock with saved docks");
    hide();
    pages->setCurrentIndex(1);
    ui::check(lastTab == 1 && ui::read(preferences)["tab"].toInt() == 1, "Saved docks tab persisted");
    grab().save("window-dock-saved.png");
    edit->click();
    ui::check(editing == d && name->text() == d->spec.name && reconnect->currentIndex() == 2 &&
                  create->isEnabled(),
              "Edit retains options and selection");
    cancel->click();
    ui::check(pages->currentIndex() == 1 && !editing, "Cancel returns to saved docks");
    edit->click();
    name->setText("Audio mixer");
    create->click();
    ui::check(docks.size() == 1 && d->spec.name == "Audio mixer" &&
                  frame(d)->windowTitle() == "Audio mixer" &&
                  ui::read(file)["docks"].toArray().first().toObject()["id"] == copy.id,
              "Edit preserves dock identity and updates title");
    if (fixture.type == "WDNIsolatedFixture") {
        edit->click();
        SendMessageW(h, WM_APP + 8, 1, 0);
        reconnect->setCurrentIndex(1);
        ui::check(name->text() == "Audio mixer" &&
                      choices[picker->currentRow()].title == "Event  Feed — 音声 🎙",
                  "Choosing exact mode reads the embedded title and keeps a custom dock name");
        SendMessageW(h, WM_APP + 8, 2, 0);
        create->click();
        auto first = Spec::parse(ui::read(file)["docks"].toArray().first().toObject());
        ui::check(first.title == "Chat — 配信 🎙" && first.name == "Audio mixer" && first.reconnect &&
                      !first.flexible,
                  "Save reads a changed title independently of the custom name");
        edit->click();
        name->clear();
        SendMessageW(h, WM_APP + 8, 1, 0);
        create->click();
        auto latest = Spec::parse(ui::read(file)["docks"].toArray().first().toObject());
        ui::check(latest.title == "Event  Feed — 音声 🎙" && latest.name == latest.title &&
                      frame(d)->windowTitle() == latest.title,
                  "An empty dock name uses the current title verbatim");
        edit->click();
        SendMessageW(h, WM_APP + 8, 2, 0);
        suggestName(picker->currentRow());
        ui::check(name->text() == "Chat — 配信 🎙" && d->spec.title == latest.title,
                  "Live suggestion leaves the saved title unchanged");
        cancel->click();
        ui::check(d->spec.title == latest.title, "Cancelling preserves the saved title");
    }
    pages->setCurrentIndex(0);
    fillPicker({fixture});
    ui::check(!(picker->item(0, 0)->flags() & Qt::ItemIsEnabled), "Already docked window unavailable");
    pages->setCurrentIndex(1);
    QTimer::singleShot(500, this, [=, this] {
        HWND host = reinterpret_cast<HWND>(d->testViewport()->winId());
        ui::check(d->interactive() && GetParent(h) == host && IsChild(host, h),
                  "Embedded immediately in native dock");
        LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
        ui::check((style & WS_CHILD) && !(style & (WS_POPUP | WS_CAPTION | WS_THICKFRAME)),
                  "Child with no desktop frame");
        RECT client{}, rect{};
        GetClientRect(host, &client);
        GetWindowRect(h, &rect);
        MapWindowPoints(nullptr, host, reinterpret_cast<POINT *>(&rect), 2);
        ui::check(EqualRect(&rect, &client), "Embedded child fills dock");
        ui::check(ChildWindowFromPointEx(host, {20, 22}, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED) == h,
                  "Mouse hit goes to embedded app");
        HWND outer = reinterpret_cast<HWND>(d->winId());
        ui::check(ChildWindowFromPointEx(outer, {2, 30}, CWP_SKIPINVISIBLE) == outer &&
                      d->testViewport()->width() == d->width() - 12,
                  "Resize margin belongs to OBS");
        margin->setValue(1);
        ui::check(margin->value() == 2 && d->testViewport()->width() == d->width() - 4 &&
                      d->layout()->contentsMargins().left() == 2,
                  "Resize margin minimum applied live");
        margin->setValue(13);
        ui::check(margin->value() == 12 && d->testViewport()->width() == d->width() - 24 &&
                      ui::read(preferences)["margin"].toInt() == 12 && d->interactive(),
                  "Resize margin maximum saved without detaching");
        margin->setValue(6);
        QEvent scale(QEvent::DevicePixelRatioChange);
        QApplication::sendEvent(d->testViewport(), &scale);
        QTimer::singleShot(260, this, [=] {
            RECT area{}, bounds{};
            GetClientRect(host, &area);
            GetWindowRect(h, &bounds);
            MapWindowPoints(nullptr, host, reinterpret_cast<POINT *>(&bounds), 2);
            ui::check(EqualRect(&area, &bounds) && d->interactive(),
                      "Native client fits after scale change and resize");
        });
        auto pos = QPointF(2, d->height() / 2);
        auto p = QPointF(d->mapToGlobal(pos.toPoint()));
        auto w = frame(d)->width();
        // Dispatch events in order. Qt 6.8 shares pointing-device state
        // between synthesized events constructed before delivery.
        QMouseEvent press(QEvent::MouseButtonPress, pos, p, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(d, &press);
        QMouseEvent move(QEvent::MouseMove, pos - QPointF(70, 0), p - QPointF(70, 0), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(d, &move);
        QMouseEvent up(QEvent::MouseButtonRelease, pos, p - QPointF(70, 0), Qt::LeftButton, Qt::NoButton,
                       Qt::NoModifier);
        QApplication::sendEvent(d, &up);
        QTimer::singleShot(350, this, [this, d, w] {
            blog(LOG_INFO, "[Edge drag] %d -> %d, main width %d", w, frame(d)->width(),
                 ui::mainWindow()->width());
            ui::check(frame(d)->width() > w && d->interactive(), "Edge drag resizes OBS dock");
        });
        QTimer::singleShot(420, this, [=, this] {
            auto *menu = menuFor(d);
            for (auto *a : menu->actions())
                if (a->text() == "Lock dock")
                    a->trigger();
            menu->deleteLater();
            auto *dock = frame(d);
            ui::check(d->spec.locked && !dock->features() && d->interactive() &&
                          ui::read(file)["docks"].toArray().first().toObject()["locked"].toBool(),
                      "Lock persists and keeps the app interactive");
            auto r = dock->geometry();
            ui::check(lockedSplitter({r.left() - 1, r.center().y()}) && !lockedSplitter(r.center()),
                      "Only the splitter next to the locked dock is protected");
            QMouseEvent down(QEvent::MouseButtonPress, pos, p, Qt::LeftButton, Qt::LeftButton,
                             Qt::NoModifier);
            QApplication::sendEvent(d, &down);
            QMouseEvent drag(QEvent::MouseMove, pos, p - QPointF(85, 0), Qt::NoButton, Qt::LeftButton,
                             Qt::NoModifier);
            QApplication::sendEvent(d, &drag);
            QMouseEvent release(QEvent::MouseButtonRelease, pos, p, Qt::LeftButton, Qt::NoButton,
                                Qt::NoModifier);
            QApplication::sendEvent(d, &release);
            QTimer::singleShot(
                110, this, [=, this] { ui::check(frame(d)->geometry() == r, "Locked edge ignores drag"); });
            if (fixture.type == "WDNIsolatedFixture")
                PostMessageW(h, WM_APP + 7, 0, 0);
        });
    });
    QTimer::singleShot(1150, this, [=, this] {
        if (fixture.type == "WDNIsolatedFixture")
            ui::check(GetPropW(h, L"WDNInputOK") != nullptr, "Test edit accepts click and keyboard text");
        auto *global = main->findChild<QAction *>("lockDocks");
        if (global) {
            global->setChecked(true);
            setLocked(d, false);
            ui::check(!frame(d)->features(), "Unlock respects global OBS lock");
            setLocked(d, true);
            global->setChecked(false);
        }
        ui::check(global && !frame(d)->features(), "Global unlock keeps individual lock");
        setLocked(d, false);
        ui::check(frame(d)->features().testFlag(QDockWidget::DockWidgetMovable), "Unlock restores movement");
        frame(d)->hide();
    });
    QTimer::singleShot(1500, this, [=, this] {
        ui::check(d->interactive() && !IsWindowVisible(h), "Hidden dock does not pop out");
        display(d);
    });
    QTimer::singleShot(2000, this, [=, this] {
        blog(LOG_INFO, "[Dock visibility] app %d host %d main %d dock %d child %d", IsWindowVisible(h),
             IsWindowVisible(reinterpret_cast<HWND>(d->winId())),
             IsWindowVisible(reinterpret_cast<HWND>(main->winId())), frame(d)->isVisible(), d->interactive());
        ui::check(d->interactive() && IsWindowVisible(h), "Show restores embedded child");
        saved->selectRow(0);
        auto busy = [h] {
            PostMessageW(h, WM_APP + 10, 0, 0);
            for (int i = 0; i < 80 && !GetPropW(h, L"WDNBusy"); ++i)
                Sleep(1);
            return GetPropW(h, L"WDNBusy") != nullptr;
        };
        if (fixture.type == "WDNIsolatedFixture") {
            ui::check(busy(), "Fixture busy during resize");
            auto start = GetTickCount64();
            d->setMargin(10);
            auto resizeMs = GetTickCount64() - start;
            ui::check(resizeMs < 300 && d->interactive(), "Busy resize returns promptly");
            Sleep(1450);
            d->updateView();
            ui::check(d->testViewport()->x() == 10, "Deferred resize completes after recovery");
            d->setMargin(6);
            ui::check(busy(), "Fixture busy during disconnect");
            start = GetTickCount64();
            disconnectBtn->click();
            auto detachMs = GetTickCount64() - start;
            blog(LOG_INFO, "[Busy app] resize %llu ms, disconnect %llu ms", resizeMs, detachMs);
            ui::check(detachMs < 300 && d->disconnectPending,
                      "Busy disconnect queued without waiting for the app");
            Sleep(1450);
            tick();
            ui::check(!d->disconnectPending && !d->interactive(),
                      "Queued disconnect completes after recovery");
        } else
            disconnectBtn->click();
        auto paused = Spec::parse(ui::read(file)["docks"].toArray().first().toObject());
        ui::check(!d->target.hwnd && d->spec.paused && paused.paused && paused.reconnect &&
                      paused.title == d->spec.title && disconnectBtn->text() == "Reconnect",
                  "Disconnect preserves matching settings");
        ticks = 0;
        tick();
        ui::check(!d->target.hwnd && d->status() == "Disconnected",
                  "Manual pause suppresses automatic reconnect");
        RECT now{};
        GetWindowRect(h, &now);
        ui::check(EqualRect(&original, &now) && GetWindow(h, GW_OWNER) == originalOwner &&
                      !(GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD),
                  "Restore placement and owner");
        ui::check(GetWindowLongPtrW(h, GWL_STYLE) == originalStyle &&
                      GetWindowLongPtrW(h, GWL_EXSTYLE) == originalEx,
                  "Restore native frame flags");
        disconnectBtn->click();
        ui::check(d->interactive() && !d->spec.paused && d->target.hwnd == h, "One click reconnect");
        auto *menu = menuFor(d);
        QStringList labels;
        for (auto *a : menu->actions())
            labels << a->text();
        ui::check(labels.contains("Rename…") && labels.contains("Remove dock…") &&
                      labels.contains("Pop out") && labels.contains("Disconnect"),
                  "Dock context commands");
        for (auto *a : menu->actions())
            if (a->text() == "Pop out")
                a->trigger();
        menu->deleteLater();
        ticks = 0;
        tick();
        // GetParent can be null for an owned overlapped WPF window. Inspect
        // child style and owner separately, as for the disconnect test.
        ui::check(!d->interactive() && d->popped && !d->spec.paused &&
                      !(GetWindowLongPtrW(h, GWL_STYLE) & WS_CHILD) &&
                      GetWindow(h, GW_OWNER) == originalOwner,
                  "Temporary pop out");
        QMouseEvent dbl(QEvent::MouseButtonDblClick, QPointF(40, 40), QPointF(40, 40), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(d, &dbl);
        ui::check(d->interactive() && !d->popped, "Double click to dock again");
        ui::check(renameDock(d, "Test controls") && frame(d)->windowTitle() == "Test controls" &&
                      d->interactive(),
                  "Rename without detaching");
        disconnectDock(d);
        if (fixture.type == "WDNIsolatedFixture") {
            auto savedSpec = d->spec;
            ui::check(busy(), "Fixture busy during reconnect");
            reconnectDock(d);
            ui::check(d->blocked() && !taken(h) && d->spec.paused &&
                          ui::read(file)["docks"].toArray().first().toObject()["paused"].toBool(),
                      "Failed reconnect releases selection and preserves pause on disk");
            d->spec.paused = false;
            d->spec.title = caption(h);
            d->spec.delay = 0;
            d->spec.reconnect = true;
            Sleep(1450);
            reconnectAll(false);
            ui::check(d->interactive() && d->target.hwnd == h,
                      "Automatic reconnect retries after temporary failure");
            disconnectDock(d);
            d->spec = savedSpec;
            persist();
            auto second = reinterpret_cast<HWND>(SendMessageW(h, WM_APP + 9, 0, 0));
            Target extra;
            for (auto t : windows())
                if (t.hwnd == second && t.pid == fixture.pid)
                    extra = t;
            ui::check(extra.alive(), "Second test window available");
            auto initial = d->spec;
            d->spec.delay = 3;
            d->spec.margin = 9;
            d->spec.trim = 21;
            d->spec.launch = true;
            duplicate(d);
            ui::check(!editing && name->text() == "Test controls copy" && delay->value() == 3 &&
                          customMargin->value() == 9 && trim->value() == 21 && !launch->isChecked() &&
                          docks.size() == 1,
                      "Duplicate copies options without authorizing launches or stealing the target");
            hide();
            pages->setCurrentIndex(1);
            d->spec = initial;
            d->spec.delay = 2;
            ui::check(!d->ready(fixture, 1000) && !d->ready(fixture, 2999) && d->ready(fixture, 3000) &&
                          !d->ready(extra, 3001),
                      "Reconnect delay resets on candidate change");
            d->spec = initial;
            d->pending = nullptr;
            Spec other;
            other.id = "wdn-second";
            other.name = "Fixture events";
            other.type = extra.type;
            other.exe = extra.exe;
            other.title = extra.title;
            auto *e = add(other);
            if (!e) {
                ui::check(false, "Second dock");
                return;
            }
            display(e, true);
            e->attach(extra);
            e->spec.trim = 22;
            e->spec.margin = 10;
            e->setMargin(10);
            e->updateView();
            RECT childRect{};
            GetWindowRect(second, &childRect);
            MapWindowPoints(nullptr, reinterpret_cast<HWND>(e->testViewport()->winId()),
                            reinterpret_cast<POINT *>(&childRect), 2);
            ui::check(childRect.top == -qRound(22 * e->devicePixelRatioF()) && e->interactive(),
                      "Borderless title crop is DPI-aware");
            margin->setValue(4);
            ui::check(d->layout()->contentsMargins().left() == 4 &&
                          e->layout()->contentsMargins().left() == 10,
                      "Global resize margin respects per-dock override");
            margin->setValue(6);
            e->spec.trim = 0;
            e->spec.margin = 0;
            e->setMargin(6);
            disconnectDock(e, true);
            setLocked(d, true);
            ui::check(!frame(d)->features() && frame(e)->features(), "Only one of two docks locked");
            reconnectAllBtn->click();
            ui::check(d->interactive() && e->interactive() && d->target.hwnd == h &&
                          e->target.hwnd == second && !d->spec.paused && !e->popped &&
                          !reconnectAllBtn->isEnabled(),
                      "Reconnect all returns disconnected and popped-out windows");
            ui::check(!ui::read(file)["docks"].toArray().first().toObject()["paused"].toBool(),
                      "Reconnect all saves resumed state");
            refreshSaved();
            saved->selectRow(0);
            saved->reorder(0, 1);
            ui::check(saved->dragEnabled() && current() == d && docks.first() == e &&
                          ui::read(file)["docks"].toArray().first().toObject()["id"] == e->spec.id,
                      "Drag reorder persists with selection preserved");
            frame(e)->hide();
            ui::check(saveProfile("Gaming", true) && ui::read("profiles.json")["Gaming"].isArray(),
                      "Dock profile saved");
            display(e);
            moveDock(1, 0);
            setLocked(d, false);
            ui::check(saveProfile("Editing", true) && applyProfile("Gaming") && frame(e)->isHidden() &&
                          d->spec.locked && docks.first() == e && d->interactive(),
                      "Profile restores visibility, lock and order");
            ui::check(applyProfile("Editing") && !frame(e)->isHidden() && !d->spec.locked &&
                          docks.first() == d,
                      "Switch back to second layout");
            pages->setCurrentIndex(3);
            grab().save("window-dock-profiles.png");
            pages->setCurrentIndex(1);
            setLocked(d, true);
            notifyLoss->setChecked(true);
            tick();
            disconnectDock(e);
            tick();
            ui::check(!toast, "Intentional disconnect is quiet");
            e->last = {};
            e->spec.exe = "unavailable.exe";
            reconnectAllBtn->click();
            ui::check(d->interactive() && !e->interactive() && e->spec.paused && !editing &&
                          message->text().contains("1 unavailable"),
                      "Missing window skips picker and preserves live dock");
            disconnectDock(d);
            e->spec.exe = d->spec.exe;
            e->spec.type = d->spec.type;
            e->spec.title = caption(h);
            reconnectAllBtn->click();
            ui::check(!d->target.hwnd && !e->target.hwnd && d->ambiguous && e->ambiguous,
                      "Competing saved rules never grab the same window");
            e->spec = other;
            e->spec.paused = true;
            setLocked(e, true);
            auto backup = ui::path("sample-backup.json");
            refreshSaved();
            feedback();
            grab().save("window-dock-saved.png");
            saved->selectRow(0);
            alphabetical->setChecked(true);
            ui::check(rows.first() == e && current() == d && saved->currentRow() == 1 &&
                          ui::read(preferences)["alphabetical"].toBool(),
                      "Sort keeps selected dock identity");
            QKeyEvent f2(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
            QApplication::sendEvent(saved, &f2);
            auto *rename = main->findChild<QInputDialog *>();
            ui::check(rename && rename->textValue() == d->spec.name,
                      "F2 opens rename for the selected sorted row");
            if (rename) {
                rename->setTextValue("Audio test");
                rename->accept();
            }
            ui::check(d->spec.name == "Audio test" && current() == d && saved->currentRow() == 0,
                      "Rename resorts the selected row");
            renameDock(d, "Test controls");
            saved->selectRow(0);
            QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
            QApplication::sendEvent(saved, &del);
            auto *confirm = main->findChild<QMessageBox *>();
            ui::check(confirm && confirm->text().contains(e->spec.name) &&
                          confirm->defaultButton() == confirm->button(QMessageBox::Cancel) &&
                          docks.size() == 2,
                      "Delete asks before removing a sorted dock");
            if (confirm)
                confirm->button(QMessageBox::Cancel)->click();
            ui::check(docks.size() == 2 && current() == e, "Cancel leaves the dock selected");
            alphabetical->setChecked(false);
            ui::check(rows.first() == d && current() == e && saved->currentRow() == 1,
                      "Disable sorting restores original order");
            ui::check(exportDocks(backup) && ui::read("sample-backup.json") == snapshot(),
                      "JSON backup matches saved settings");
            ui::check(importDocks(backup) && docks.size() == 2 && message->text().contains("Skipped 2"),
                      "Repeat import skips existing docks");
            QApplication::sendEvent(saved, &del);
            for (auto *box : main->findChildren<QMessageBox *>()) {
                if (box->isVisible() && box->windowTitle() == "Remove dock")
                    box->button(QMessageBox::Yes)->click();
            }
            ui::check(docks.size() == 1 && docks.first() == d,
                      "Confirmed Delete removes only the selected dock");
            if (docks.size() == 2 && persist(e))
                erase(e);
            auto invalid = other.json();
            invalid["locked"] = "invalid";
            ui::save("invalid.json", {{"version", 1}, {"docks", QJsonArray{other.json(), invalid}}});
            ui::check(!importDocks(ui::path("invalid.json")) && docks.size() == 1 &&
                          ui::read(file)["docks"].toArray().size() == 1,
                      "Invalid backup rejected before any additions");
            ui::check(importDocks(backup) && docks.size() == 2 && docks.last()->spec.locked &&
                          docks.last()->spec.paused && !frame(docks.last())->features() &&
                          docks.last()->spec.json() ==
                              ui::read("sample-backup.json")["docks"].toArray().last().toObject(),
                      "Merge restores layout, matching and lock without overwriting existing dock");
            if (docks.size() == 2 && persist(docks.last()))
                erase(docks.last());
            auto legacy = other.json();
            legacy.remove("locked");
            legacy["launch"] = true;
            legacy["reconnect"] = true;
            ui::save("legacy.json", {{"version", 1}, {"docks", QJsonArray{legacy}}});
            ui::check(importDocks(ui::path("legacy.json")) && docks.size() == 2 && !docks.last()->spec.locked,
                      "Older backups default to unlocked");
            ui::check(!docks.last()->spec.launch, "Imported docks cannot authorize startup");
            if (docks.size() == 2) {
                auto *test = docks.last().data();
                test->attach(extra);
                tick();
                SendMessageW(second, WM_CLOSE, 0, 0);
                tick();
                ui::check(toast && toast->text().contains(other.name),
                          "Unexpected window disappearance triggers one notification");
            }
            notifyLoss->setChecked(false);
            if (docks.size() == 2 && persist(docks.last()))
                erase(docks.last());
            setLocked(d, false);
            saved->selectRow(0);
            if (extra.alive())
                PostMessageW(second, WM_CLOSE, 0, 0);
        }
        auto keep = d->spec;
        d->last = {};
        d->spec.exe = "missing-test-application.invalid";
        reconnectDock(d);
        ui::check(editing == d && pages->currentIndex() == 0 && d->spec.paused,
                  "Unavailable app opens picker");
        customMargin->setValue(11);
        delay->setValue(12);
        launch->setChecked(false);
        create->click();
        auto offline = Spec::parse(ui::read(file)["docks"].toArray().first().toObject());
        ui::check(!editing && offline.paused && offline.margin == 11 && offline.delay == 12 &&
                      !offline.launch && offline.exe == "missing-test-application.invalid" &&
                      offline.title == keep.title && !d->target.hwnd,
                  "Offline edit preserves target and pause without requiring a running app");
        hide();
        d->spec = keep;
        if (persist(d))
            erase(d);
        ui::check(ui::read(file)["docks"].toArray().isEmpty() && docks.empty() && d.isNull(),
                  "Delete persisted");
        ui::check(keys.empty(), "Removed docks unregister OBS hotkeys");
        auto follow = add(copy);
        if (!follow)
            return;
        follow->spec.flexible = true;
        display(follow, true);
        ticks = 0;
        tick();
        if (fixture.type.startsWith("HwndWrapper[")) {
            ui::check(!follow->target.hwnd, "Ambiguous application match ignored");
            // The fixture has a second WPF window. Use the user's exact-title mode.
            follow->spec.flexible = false;
            follow->spec.title = fixture.title;
            ticks = 0;
            tick();
        }
        ui::check(follow->target.hwnd == h, "Automatic reconnect");
        frame(follow)->setFloating(true);
        frame(follow)->resize(475, 380);
        frame(follow)->show();
        QTimer::singleShot(450, this, [this, follow] {
            ui::check(follow && follow->interactive(), "Floating dock stays embedded");
            rememberLayout();
            auto layout = follow->spec.layout;
            auto *hiddenFrame = frame(follow);
            hiddenFrame->hide();
            bool captured = saveProfile("Hidden", true);
            this->display(follow);
            hiddenFrame->resize(570, 420);
            rememberLayout();
            ui::check(captured && applyProfile("Hidden") && hiddenFrame->isHidden(),
                      "Profile keeps floating dock hidden");
            this->display(follow);
            rememberLayout();
            ui::check(hiddenFrame->width() == layout["width"].toInt() &&
                          follow->spec.layout["height"] == layout["height"],
                      "Hidden floating dock restores saved size when shown");
            ui::check(layout["floating"].toBool() && !layout["geometry"].toString().isEmpty(),
                      "Save floating layout");
            ui::check(layout["screen"].toObject()["scale"].toDouble() > 0. &&
                          layout["screen"].toObject()["width"].toInt() > 0,
                      "Save floating display scale and work area");
            auto scaled = layout["screen"].toObject();
            scaled["scale"] = 4.25;
            scaled["x"] = 0.2;
            scaled["y"] = 0.25;
            follow->spec.layout["screen"] = scaled;
            restoreLayout(follow);
            auto *display = frame(follow)->screen();
            ui::check(display && display->availableGeometry().contains(frame(follow)->geometry().center()) &&
                          frame(follow)->width() == layout["width"].toInt() && follow->interactive(),
                      "Restoring across a scale change keeps the floating app visible and interactive");
            follow->spec.layout = layout;
            auto *w = frame(follow);
            auto size = w->size();
            w->resize(360, 260);
            restoreLayout(follow);
            ui::check(w->size() == size, "Restore floating dock size");
            setLocked(follow, true);
            auto hwnd = reinterpret_cast<HWND>(w->winId());
            DWORD_PTR data{};
            ui::check(GetWindowSubclass(hwnd, lockedFrame, 1, &data) && follow->interactive(),
                      "Floating dock resize blocked without detaching");
            SendMessageW(hwnd, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            ui::check(!IsZoomed(hwnd) && w->size() == size, "Windows respects the floating dock lock");
            if (IsZoomed(hwnd))
                w->showNormal();
            setLocked(follow, false);
            ui::check(!GetWindowSubclass(hwnd, lockedFrame, 1, &data),
                      "Floating dock unlock restores movement");
        });
        QTimer::singleShot(800, this, [this, follow] {
            if (!follow)
                return;
            resetPosition(follow);
            ui::check(!frame(follow)->isFloating() &&
                          ui::mainWindow()->dockWidgetArea(frame(follow)) == Qt::RightDockWidgetArea,
                      "Reset position returns a floating window to the right side of OBS");
        });
        QTimer::singleShot(1600, this, [this, follow] {
            ui::check(follow && follow->interactive(), "Interactive at shutdown");
            rememberLayout();
            ui::check(!follow->spec.layout["floating"].toBool() && follow->spec.layout["width"].toInt() > 0,
                      "Save docked layout");
            // This last dock is transient. Keep subsequent test runs independent.
            persist(follow);
            valid = false;
        });
    });
}

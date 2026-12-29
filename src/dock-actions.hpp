// SPDX-License-Identifier: GPL-2.0-only
// Manager commands and optional controls. Included inside Manager.
void buildOptions(QVBoxLayout *box) {
    expand = new QPushButton("Advanced options");
    expand->setCheckable(true);
    expand->setAutoDefault(false);
    box->addWidget(expand, 0, Qt::AlignLeft);
    advanced = new QWidget;
    auto *form = new QFormLayout(advanced);
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(5);
    auto createSpin = [](int min, int max, const QString &special, const QString &suffix) {
        auto *spin = new QSpinBox;
        spin->setRange(min, max);
        spin->setSuffix(suffix);
        spin->setSpecialValueText(special);
        spin->setKeyboardTracking(false);
        spin->setMinimumWidth(104);
        return spin;
    };
    customMargin = createSpin(1, 12, "Default", " px");
    trim = createSpin(0, 120, "Off", " px");
    delay = createSpin(0, 120, "None", " s");
    auto *sizes = new QHBoxLayout;
    sizes->addWidget(customMargin);
    sizes->addSpacing(14);
    sizes->addWidget(new QLabel("Borderless crop"));
    sizes->addSpacing(8);
    sizes->addWidget(trim);
    sizes->addStretch();
    form->addRow("Resize margin", sizes);
    customMargin->setToolTip("Default follows Settings. Override with 2–12 px for this dock.");
    trim->setToolTip("Hide this many pixels of a custom title bar. Use 0 to keep all app content.");
    auto *run = new QHBoxLayout;
    run->addWidget(delay);
    run->addSpacing(14);
    launch = new QCheckBox("Launch app when OBS starts");
    run->addWidget(launch);
    run->addStretch();
    form->addRow("Reconnect delay", run);
    delay->setToolTip("Wait after a unique match appears. Manual reconnection is immediate.");
    connect(launch, &QCheckBox::clicked, this, [this](bool checked) {
        if (!checked)
            return;
        if (!launchable(launchPath)) {
            launch->setChecked(false);
            feedback("Select a local .exe on a fixed drive for startup.");
            return;
        }
        QMessageBox question(QMessageBox::Question, "Launch at OBS startup",
                             "Start this application when OBS opens if it is not already running?\n\n" +
                                 QDir::toNativeSeparators(launchPath) +
                                 "\n\nOnly enable this for an application you trust.",
                             QMessageBox::Yes | QMessageBox::Cancel, this);
        question.setTextFormat(Qt::PlainText);
        question.setDefaultButton(QMessageBox::Cancel);
        if (question.exec() != QMessageBox::Yes)
            launch->setChecked(false);
    });
    box->addWidget(advanced);
    advanced->hide();
    connect(expand, &QPushButton::toggled, advanced, &QWidget::setVisible);
}
void loadOptions(const Spec &s) {
    reconnect->setCurrentIndex(s.mode());
    pattern->setText(s.matchRule ? s.title : QString());
    customMargin->setValue(s.margin ? s.margin : 1);
    trim->setValue(s.trim);
    delay->setValue(s.delay);
    launchPath = s.exe;
    launch->setChecked(s.launch);
    expand->setChecked(s.margin || s.trim || s.delay || s.launch);
}
void duplicate(Surface *d) {
    auto s = d->spec;
    s.launch = false;
    prepare();
    loadOptions(s);
    copyLocked = s.locked;
    auto base = s.name + " copy";
    QString label = base;
    for (int n = 2; std::any_of(
             docks.cbegin(), docks.cend(),
             [&](auto other) { return other && !other->spec.name.compare(label, Qt::CaseInsensitive); });
         ++n)
        label = base + " " + QString::number(n);
    name->setText(label);
    feedback("Select another window. The copy keeps the docking options and has startup launching off.");
    ui::present(this);
}
void moveDock(int from, int to) {
    if (!valid || alphabetical->isChecked() || from == to || from < 0 || to < 0 || from >= docks.size() ||
        to >= docks.size())
        return;
    docks.move(from, to);
    if (!persist()) {
        docks.move(to, from);
        return;
    }
    // Wait for the internal drag to finish before replacing the item objects.
    if (saved->dragging())
        QTimer::singleShot(0, this, [this] { refreshSaved(); });
    else
        refreshSaved();
}
void resetPosition(Surface *d) {
    auto *w = frame(d);
    if (!w)
        return;
    w->setFloating(false);
    ui::mainWindow()->addDockWidget(Qt::RightDockWidgetArea, w);
    display(d, true);
    d->spec.layout = {{"area", int(Qt::RightDockWidgetArea)},
                      {"floating", false},
                      {"width", 400},
                      {"height", qMax(1, w->height())}};
    persist();
    d->scheduleRefit();
}
void showDiagnostics(Surface *d) {
    QString details;
    if (!d) {
        auto t = choices.value(picker->currentRow());
        details = diagnose(t, taken(t.hwnd, editing));
    } else if (d->interactive()) {
        details = "Connected and interactive. If the app draws a second title bar, use Borderless crop in "
                  "Advanced options.";
    } else {
        details = d->problem();
        if (!details.isEmpty())
            details += "\n";
        Target match;
        int count = 0;
        for (const auto &candidate : windows())
            if (d->spec.matches(candidate)) {
                ++count;
                match = candidate;
            }
        if (count == 1)
            details += diagnose(match, taken(match.hwnd, d));
        else if (count)
            details += QString("%1 windows match. Choose one manually or narrow the title rule.").arg(count);
        else if (d->spec.exe.isEmpty())
            details += "The app path was unavailable. Select the window manually.";
        else if (!QFileInfo::exists(d->spec.exe))
            details += "The application moved or is missing. Edit this dock to choose its new window.";
        else if (!processRunning(d->spec.exe))
            details += "The app is closed. Start it and open its window.";
        else
            details +=
                "The application is running, but no visible window matches the saved class and title rule.";
        if (d->spec.paused || d->popped)
            details += "\nAutomatic reconnect is paused. Choose Reconnect or Dock again.";
    }
    auto *info = new QMessageBox(QMessageBox::Information, "Window compatibility", details, QMessageBox::Ok,
                                 isVisible() ? static_cast<QWidget *>(this) : ui::mainWindow());
    info->setTextFormat(Qt::PlainText);
    info->setAttribute(Qt::WA_DeleteOnClose);
    info->open();
}
void announce(const QString &text) {
    if (toast)
        delete toast.data();
    auto *main = ui::mainWindow();
    auto *label =
        new QLabel(text, main, Qt::ToolTip | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
    toast = label;
    label->setTextFormat(Qt::PlainText);
    label->setAttribute(Qt::WA_ShowWithoutActivating);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setFrameShape(QFrame::StyledPanel);
    label->setAutoFillBackground(true);
    label->setMargin(12);
    label->setWordWrap(true);
    label->setMaximumWidth(400);
    label->adjustSize();
    auto screen = main->screen()->availableGeometry();
    auto corner = main->frameGeometry().intersected(screen).bottomRight();
    if (main->isMinimized() || !screen.contains(corner))
        corner = screen.bottomRight();
    label->move(qMax(screen.left(), corner.x() - label->width() - 18),
                qMax(screen.top(), corner.y() - label->height() - 22));
    label->show();
    QTimer::singleShot(3600, label, &QObject::deleteLater);
}
void launchMissing() {
    QSet<QString> attempted;
    QStringList failed;
    for (auto d : docks)
        if (d && d->spec.launch && d->automatic()) {
            const auto &exe = d->spec.exe;
            auto key = QDir::toNativeSeparators(exe).toCaseFolded();
            if (attempted.contains(key))
                continue;
            attempted.insert(key);
            const bool allowed = launchable(exe);
            if (allowed && processRunning(exe))
                continue;
            if (!allowed || !QProcess::startDetached(exe, {}, QFileInfo(exe).absolutePath()))
                failed.append(d->spec.name);
        }
    if (!failed.empty())
        announce("Could not launch · " + failed.join(", "));
}
QString keyLabel(Surface *d, int action) {
    static const QStringList actions{"Show / hide", "Reconnect / disconnect", "Lock / unlock",
                                     "Pop out / dock again"};
    return QString::fromUtf8(obs_module_name()) + " · " + d->spec.name + " · " + actions.value(action);
}
void runKey(obs_hotkey_id id) {
    if (!valid || !started || !keys.contains(id))
        return;
    const auto binding = keys.value(id);
    auto *d = binding.dock.data();
    if (!d || !frame(d))
        return;
    switch (binding.action) {
    case 0:
        if (frame(d)->isVisible() && !frame(d)->visibleRegion().isEmpty())
            frame(d)->hide();
        else
            display(d);
        break;
    case 1:
        if (d->interactive())
            disconnectDock(d);
        else
            reconnectDock(d);
        break;
    case 2:
        setLocked(d, !d->spec.locked);
        break;
    case 3:
        if (d->interactive())
            disconnectDock(d, true);
        else
            reconnectDock(d);
        break;
    }
}
void registerKeys(Surface *d) {
    static const QStringList commands{"visible", "connect", "lock", "pop"};
    for (int i = 0; i < commands.size(); ++i) {
        // Existing OBS profiles store their bindings under this stable key.
        auto key = ("WindowDockNext." + d->spec.id + "." + commands[i]).toUtf8();
        auto id = obs_hotkey_register_frontend(
            key.constData(), keyLabel(d, i).toUtf8().constData(),
            [](void *ctx, obs_hotkey_id id, obs_hotkey_t *, bool pressed) {
                if (!pressed)
                    return;
                auto *self = static_cast<Manager *>(ctx);
                QMetaObject::invokeMethod(self, [self, id] { self->runKey(id); }, Qt::QueuedConnection);
            },
            this);
        if (id == OBS_INVALID_HOTKEY_ID)
            continue;
        keys.insert(id, {d, i, key});
        loadBinding(id, key);
    }
}
void removeKeys(Surface *d) {
    for (auto id : keys.keys())
        if (!d || keys.value(id).dock == d) {
            keys.remove(id);
            obs_hotkey_unregister(id);
        }
}
void describeKeys(Surface *d) {
    for (auto id : keys.keys())
        if (keys.value(id).dock == d)
            obs_hotkey_set_description(id, keyLabel(d, keys.value(id).action).toUtf8().constData());
}

void refreshProfiles(const QString &select = {}) {
    profiles->clear();
    profiles->addItems(layouts.keys());
    if (!select.isEmpty())
        profiles->setCurrentText(select);
}
bool saveProfile(QString title, bool replace = false) {
    title = title.trimmed();
    if (title.isEmpty() || !valid || docks.empty())
        return false;
    for (const auto &key : layouts.keys())
        if (!key.compare(title, Qt::CaseInsensitive) && (!replace || key != title)) {
            feedback("Choose a unique profile name.");
            return false;
        }
    rememberLayout();
    QJsonArray layout;
    for (auto d : docks)
        if (d && frame(d)) {
            layout.append(QJsonObject{{"id", d->spec.id},
                                      {"layout", d->spec.layout},
                                      {"visible", !frame(d)->isHidden()},
                                      {"locked", d->spec.locked},
                                      {"margin", d->spec.margin}});
        }
    auto next = layouts;
    next.insert(title, layout);
    if (!ui::save("profiles.json", next)) {
        feedback("Could not save profiles.");
        return false;
    }
    layouts = next;
    refreshProfiles(title);
    feedback("Saved profile · " + title);
    return true;
}
bool applyProfile(const QString &title) {
    if (!valid || !layouts.contains(title))
        return false;
    QList<QPointer<Surface>> order;
    QHash<QString, QJsonObject> entries;
    for (auto item : layouts[title].toArray()) {
        auto o = item.toObject();
        auto id = o["id"].toString();
        if (entries.contains(id))
            continue;
        for (auto d : docks)
            if (d && d->spec.id == id) {
                order.append(d);
                entries.insert(id, o);
            }
    }
    if (order.empty()) {
        feedback("None of this profile’s docks are still saved.");
        return false;
    }
    const auto previous = docks;
    QHash<Surface *, Spec> originals;
    for (auto d : docks)
        if (d) {
            if (!entries.contains(d->spec.id)) {
                order.append(d);
                continue;
            }
            auto o = entries.value(d->spec.id);
            originals.insert(d, d->spec);
            d->spec.layout = o["layout"].toObject();
            d->spec.locked = o["locked"].toBool();
            d->spec.margin = o["margin"].toInt();
        }
    docks = order;
    if (!persist()) {
        docks = previous;
        for (auto *d : originals.keys())
            d->spec = originals.value(d);
        return false;
    }
    for (auto d : docks)
        if (d && frame(d)) {
            auto o = entries.value(d->spec.id);
            applyLock(d);
            d->setMargin(d->spec.margin ? d->spec.margin : margin->value());
            if (!o["visible"].toBool()) {
                frame(d)->hide();
                if (!o.isEmpty())
                    restoreLayout(d, false);
            } else if (d->spec.layout.isEmpty())
                display(d, true);
            else
                restoreLayout(d);
        }
    refreshSaved();
    feedback("Applied profile · " + title);
    return true;
}
void buildProfiles() {
    auto *page = new QWidget;
    pages->addTab(page, "Profiles");
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(8, 16, 8, 0);
    v->setSpacing(12);
    profiles = new QComboBox;
    profiles->setAccessibleName("Dock profile");
    profiles->setPlaceholderText("No saved profiles");
    bool ok = false;
    layouts = ui::read("profiles.json", &ok);
    refreshProfiles();
    auto *line = new QHBoxLayout;
    v->addLayout(line);
    line->addWidget(profiles, 1);
    auto *apply = ui::button(line, "Apply");
    apply->setProperty("class", "button-primary");
    auto *tools = new QHBoxLayout;
    v->addLayout(tools);
    auto *save = ui::button(tools, "Save as…");
    auto *update = ui::button(tools, "Update");
    tools->addStretch();
    auto *remove = ui::button(tools, "Delete profile…");
    v->addWidget(
        ui::hint("Save the current dock positions, visibility, order, locks and resize margins. Applying a "
                 "profile hides docks added later. OBS manages shared tabs and splitters."));
    if (!ok)
        v->addWidget(ui::hint("Cannot read profiles.json. Changes are disabled to preserve the file."));
    v->addStretch();
    auto *end = new QHBoxLayout;
    v->addLayout(end);
    end->addStretch();
    connect(ui::button(end, "Close"), &QPushButton::clicked, this, &QDialog::close);
    auto enable = [=, this] {
        bool has = ok && profiles->currentIndex() >= 0;
        apply->setEnabled(has);
        remove->setEnabled(has);
        update->setEnabled(has && !docks.isEmpty());
        save->setEnabled(ok && !docks.isEmpty());
    };
    connect(profiles, &QComboBox::currentIndexChanged, this, enable);
    connect(pages, &QTabWidget::currentChanged, this, enable);
    enable();
    connect(save, &QPushButton::clicked, this, [this] {
        bool ok = false;
        auto name =
            QInputDialog::getText(this, "Save dock profile", "Profile name", QLineEdit::Normal, {}, &ok);
        if (ok)
            saveProfile(name);
    });
    connect(update, &QPushButton::clicked, this, [this] { saveProfile(profiles->currentText(), true); });
    connect(apply, &QPushButton::clicked, this, [this] { applyProfile(profiles->currentText()); });
    connect(remove, &QPushButton::clicked, this, [this] {
        auto title = profiles->currentText();
        if (QMessageBox::question(
                this, "Delete profile", "Delete the selected profile? Your docks will remain.",
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        auto next = layouts;
        next.remove(title);
        if (!ui::save("profiles.json", next)) {
            feedback("Could not save profiles.");
            return;
        }
        layouts = next;
        refreshProfiles();
        feedback("Profile removed.");
    });
}

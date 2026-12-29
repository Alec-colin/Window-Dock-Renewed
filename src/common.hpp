// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace ui {
inline QMainWindow *mainWindow() {
    return static_cast<QMainWindow *>(obs_frontend_get_main_window());
}
inline QString path(const char *file) {
    char *p = obs_module_config_path(file);
    auto result = QString::fromUtf8(p);
    bfree(p);
    return result;
}
inline bool save(const QString &name, const QJsonObject &obj) {
    auto file = path(name.toUtf8());
    QSaveFile dst(file);
    auto bytes = QJsonDocument(obj).toJson();
    return !file.isEmpty() && QDir().mkpath(QFileInfo(file).absolutePath()) &&
           dst.open(QIODevice::WriteOnly) && dst.write(bytes) == bytes.size() && dst.commit();
}
inline QJsonObject read(const char *name, bool *ok = nullptr) {
    QFile file(path(name));
    const bool exists = file.exists();
    auto doc =
        exists && file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument();
    if (ok)
        *ok = !exists || doc.isObject();
    return doc.object();
}
inline QLabel *hint(const QString &text) {
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName("muted");
    return label;
}
template <class Table = QTableWidget> inline Table *table(QStringList labels, int stretch = 0) {
    auto *t = new Table(0, int(labels.size()));
    t->setHorizontalHeaderLabels(labels);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setSectionResizeMode(stretch, QHeaderView::Stretch);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(36);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setShowGrid(false);
    return t;
}
inline void cell(QTableWidget *t, int row, int column, const QString &text) {
    auto *item = new QTableWidgetItem("  " + text + "  ");
    item->setToolTip(text.toHtmlEscaped());
    t->setItem(row, column, item);
}
inline QPushButton *button(QHBoxLayout *row, const QString &text) {
    auto *b = new QPushButton(text);
    b->setAutoDefault(false);
    row->addWidget(b);
    return b;
}
inline void present(QWidget *w) {
    w->showNormal();
    w->raise();
    w->activateWindow();
}
#ifdef PLUGIN_TEST
inline void check(bool ok, const char *what) {
    blog(ok ? LOG_INFO : LOG_ERROR, "[Plugin test] %s %s", ok ? "PASS" : "FAIL", what);
}
#endif
} // namespace ui

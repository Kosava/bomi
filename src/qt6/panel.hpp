// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
class Panel : public QObject {
  Q_OBJECT
public:
  using QObject::QObject;
signals:
  void request(QString action, double amount);
};

#include <QStringList>
class WindowRequest : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.bomi.Player")
public:
  using QObject::QObject;
public slots:
  void Open(const QStringList &paths, bool append) {
    emit received(paths, append);
  }
signals:
  void received(QStringList paths, bool append);
};

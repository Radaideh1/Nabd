// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What the small browser makes of a page: text for QTextBrowser, and the forms,
// which QTextBrowser does not know.
namespace app {

struct WebField {
  enum class Kind { Text, Number, Slider, Box, Choice, Hidden, Button };
  Kind kind = Kind::Text;
  QString name = {}, value = {}, label = {};
  QStringList choices = {}, choiceValues = {};
  double low = 0, high = 100;
  bool checked = false, secret = false;
};
struct WebForm {
  QString action = {};
  bool post = false;
  QList<WebField> fields = {};
};
struct WebPage {
  QString html = {}, title = {};
  QList<WebForm> forms = {};
  int refresh = 0;    // seconds, or 0
  QString refreshTo = {};
  bool scripts = false;
};
WebPage readPage(const QString &html);

// "a=1&b=x+y", as a form sends it.
QString encoded(const QList<QPair<QString, QString>> &fields);
// Where a link leads, seen from the page at `from`, which begins with http://.
QString follow(const QString &from, const QString &link);

} // namespace app

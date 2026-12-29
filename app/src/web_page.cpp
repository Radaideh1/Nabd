// SPDX-License-Identifier: GPL-3.0-or-later
#include "web_page.h"

#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QUrl>

#include <algorithm>

namespace app {
namespace {

using Options = QRegularExpression::PatternOptions;
const Options kLoose = QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;

QRegularExpression loose(const char *pattern) { return QRegularExpression(pattern, kLoose); }

QString plain(const QString &html) { return QTextDocumentFragment::fromHtml(html).toPlainText().simplified(); }

// Of a tag, for example the name in <input name="a">.
QString attribute(const QString &tag, const char *name, const QString &otherwise = {}) {
  const QRegularExpression find(QString(R"~(\s%1\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))~").arg(name), kLoose);
  const auto match = find.match(tag);
  if (!match.hasMatch()) return otherwise;
  for (int i = 1; i <= 3; ++i)
    if (match.hasCaptured(i)) return QString(match.captured(i)).replace("&quot;", "\"").replace("&#39;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&");
  return otherwise;
}
bool has(const QString &tag, const char *name) { return tag.contains(QRegularExpression(QString(R"~(\s%1(?=[\s=>/]))~").arg(name), kLoose)); }

WebForm readForm(const QString &tag, const QString &inside) {
  WebForm form{.action = attribute(tag, "action"), .post = attribute(tag, "method").compare("post", Qt::CaseInsensitive) == 0};
  static const QRegularExpression parts = loose(R"~(<input\b[^>]*>|<select\b[^>]*>.*?</select>|<textarea\b[^>]*>.*?</textarea>|<button\b[^>]*>.*?</button>)~");
  static const QRegularExpression option = loose(R"~((<option\b[^>]*>)([^<]*))~");
  qsizetype last = 0;
  for (auto it = parts.globalMatch(inside); it.hasNext();) {
    const auto match = it.next();
    const QString all = match.captured(), first = all.left(all.indexOf('>') + 1);
    const QString before = plain(inside.mid(last, match.capturedStart() - last));
    last = match.capturedEnd();
    WebField f{.name = attribute(first, "name"), .value = attribute(first, "value")};
    f.label = !before.isEmpty() ? before.right(60) : attribute(first, "placeholder", f.name);
    if (first.startsWith("<select", Qt::CaseInsensitive)) {
      f.kind = WebField::Kind::Choice;
      for (auto o = option.globalMatch(all); o.hasNext();) {
        const auto one = o.next();
        f.choices << plain(one.captured(2));
        f.choiceValues << attribute(one.captured(1), "value", f.choices.back());
        if (f.choices.size() == 1 || has(one.captured(1), "selected")) f.value = f.choiceValues.back();
      }
    } else if (first.startsWith("<textarea", Qt::CaseInsensitive)) {
      f.value = plain(all);
    } else if (first.startsWith("<button", Qt::CaseInsensitive)) {
      if (attribute(first, "type").compare("button", Qt::CaseInsensitive) == 0) continue; // only for scripts
      f.kind = WebField::Kind::Button;
      f.label = plain(all);
    } else {
      const QString type = attribute(first, "type", "text").toLower();
      if (type == "submit" || type == "image") f.kind = WebField::Kind::Button, f.label = f.value.isEmpty() ? "Submit" : f.value;
      else if (type == "hidden") f.kind = WebField::Kind::Hidden;
      else if (type == "checkbox" || type == "radio") f.kind = WebField::Kind::Box, f.checked = has(first, "checked"), f.value = attribute(first, "value", "on");
      else if (type == "range") f.kind = WebField::Kind::Slider;
      else if (type == "number") f.kind = WebField::Kind::Number;
      else if (type == "button" || type == "reset" || type == "file") continue;
      f.secret = type == "password";
      f.low = attribute(first, "min", "0").toDouble();
      f.high = attribute(first, "max", "100").toDouble();
    }
    form.fields << f;
  }
  return form;
}

} // namespace

WebPage readPage(const QString &source) {
  WebPage page;
  QString html = source;
  static const QRegularExpression comment = loose("<!--.*?-->"), script = loose(R"~(<script\b.*?(?:</script>|$))~"), title = loose(R"~(<title\b[^>]*>(.*?)</title>)~");
  static const QRegularExpression form = loose(R"~((<form\b[^>]*>)(.*?)(?:</form>|$))~"), meta = loose(R"~(<meta\b[^>]*>)~"), button = loose(R"~((<button\b[^>]*>)(.*?)</button>)~");
  static const QRegularExpression place = loose(R"~(location(?:\.href)?\s*=\s*['"]([^'"]+)['"])~"), input = loose(R"~(<input\b[^>]*>)~");
  html.remove(comment);
  page.scripts = html.contains(script);
  html.remove(script);
  page.title = plain(title.match(html).captured(1));
  for (auto it = meta.globalMatch(html); it.hasNext();) {
    const QString tag = it.next().captured();
    if (attribute(tag, "http-equiv").compare("refresh", Qt::CaseInsensitive) != 0) continue;
    const QString content = attribute(tag, "content");
    page.refresh = std::clamp(static_cast<int>(content.section(';', 0, 0).toDouble()), 1, 86'400);
    page.refreshTo = content.section(';', 1).trimmed().remove(loose("^url\\s*=\\s*")).remove('\'').remove('"');
  }
  html.remove(meta);
  for (auto it = form.globalMatch(html); it.hasNext();) {
    const auto match = it.next();
    page.forms << readForm(match.captured(1), match.captured(2));
  }
  html.remove(form); // it stands below the page
  // <a href="/on"><button>On</button></a> is a link, and so is a button that goes to a place.
  QString shown;
  qsizetype last = 0;
  for (auto it = button.globalMatch(html); it.hasNext();) {
    const auto match = it.next();
    const QString tag = match.captured(1), text = "[&nbsp;" + plain(match.captured(2)).toHtmlEscaped() + "&nbsp;]";
    const QString to = place.match(attribute(tag, "onclick")).captured(1);
    if (to.isEmpty() && has(tag, "onclick")) page.scripts = true;
    shown += html.mid(last, match.capturedStart() - last) + (to.isEmpty() ? text : "<a href=\"" + to.toHtmlEscaped() + "\">" + text + "</a>");
    last = match.capturedEnd();
  }
  html = shown + html.mid(last);
  if (html.contains(input)) page.scripts = true; // without a form only a script can use it
  page.html = html.remove(input);
  return page;
}

QString encoded(const QList<QPair<QString, QString>> &fields) {
  QStringList all;
  const auto code = [](const QString &text) { return QString::fromLatin1(QUrl::toPercentEncoding(text, " ")).replace(' ', '+'); };
  for (const auto &[name, value] : fields) all << code(name) + '=' + code(value);
  return all.join('&');
}

QString follow(const QString &from, const QString &link) {
  const QUrl to = QUrl(from).resolved(QUrl(link));
  return QString::fromLatin1(to.toEncoded(QUrl::RemoveFragment));
}

} // namespace app

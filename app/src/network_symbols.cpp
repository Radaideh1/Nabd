// SPDX-License-Identifier: GPL-3.0-or-later
// Parts of a network and of its dashboard. They have no pins: boards reach them
// through the air, and the dashboard reaches the boards through the MQTT broker.
#include "symbol_drawing.h"

#include "net/mqtt.h"

#include <QCoreApplication>
#include <QFontMetricsF>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace app {
namespace {

using core::Params;

constexpr const char *kNetwork = QT_TRANSLATE_NOOP("Symbols", "Network"), *kDashboard = QT_TRANSLATE_NOOP("Symbols", "Dashboard");

std::vector<PinShape> noPins(const Params &) { return {}; }
template <int W, int H> QRectF box(const Params &) { return {-W / 2.0, -H / 2.0, W, H}; }

QString textOf(const SymbolState &s, const char *key) {
  if (!s.texts) return {};
  const auto it = s.texts->find(key);
  return it == s.texts->end() ? QString() : QString::fromStdString(it->second);
}

// Any text in a box, shortened if it is too long. The size is in tenths of a grid step.
void words(QPainter &g, const QString &text, const QRectF &place, int size, Qt::Alignment how = Qt::AlignCenter, bool bold = false) {
  g.save();
  QFont font = g.font();
  font.setPixelSize(size); // drawn at a tenth of the size, as in drawText()
  font.setBold(bold);
  g.setFont(font);
  g.translate(place.topLeft());
  g.scale(0.1, 0.1);
  const QRectF area(0, 0, place.width() * 10, place.height() * 10);
  g.drawText(area, how | Qt::TextSingleLine, QFontMetricsF(font).elidedText(text, Qt::ElideRight, area.width()));
  g.restore();
}

void thin(QPainter &g) {
  QPen pen = g.pen();
  pen.setWidthF(kThin);
  g.setPen(pen);
}

// A small switch that can be pushed to the left or right, with I or O in its knob.
void drawToggle(QPainter &g, const SymbolColors &colors, const SymbolState &state, QPointF center, double size) {
  const bool on = state.value == core::Logic::One;
  g.save();
  thin(g);
  g.setBrush(on ? state.lit : colors.fill);
  g.drawRoundedRect(QRectF(center.x() - size, center.y() - size / 2, 2 * size, size), size / 2, size / 2);
  g.setBrush(colors.fill);
  const QPointF knob = center + QPointF((on ? 0.5 : -0.5) * size, 0);
  g.drawEllipse(knob, 0.4 * size, 0.4 * size);
  if (on) line(g, knob.x(), knob.y() - 0.17 * size, knob.x(), knob.y() + 0.17 * size);
  else g.drawEllipse(knob, 0.14 * size, 0.17 * size);
  g.restore();
}
bool near(QPointF at, QPointF center, double size) { return std::abs(at.x() - center.x()) <= size + 0.3 && std::abs(at.y() - center.y()) <= size / 2 + 0.3; }

// --- Router and servers ---

constexpr QPointF kSignal{0, 3.1};

void drawRouter(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  line(g, -4.2, -1.5, -5, -4.4);
  line(g, 4.2, -1.5, 5, -4.4);
  g.drawRoundedRect(QRectF(-6, -1.5, 12, 6.5), 0.8, 0.8);
  // As many waves as the signal is strong.
  const unsigned percent = percentOf(p, state);
  thin(g);
  g.setBrush(Qt::NoBrush);
  for (int i = 0; i < 3; ++i) {
    const double r = 0.8 + 0.8 * i;
    QPen pen = g.pen();
    pen.setStyle(percent > 25u * static_cast<unsigned>(i + 1) - 20u ? Qt::SolidLine : Qt::DotLine);
    g.setPen(pen);
    g.drawArc(QRectF(-r, -2.2 - r, 2 * r, 2 * r), 45 * 16, 90 * 16);
  }
  g.setPen(QPen(colors.line, kThin));
  g.setBrush(colors.line);
  g.drawEllipse(QPointF(0, -2.3), 0.18, 0.18);
  words(g, textOf(state, "name"), {-5.6, -1.2, 11.2, 1.6}, 13, Qt::AlignCenter, true);
  const QString password = textOf(state, "password");
  words(g, password.isEmpty() ? QCoreApplication::translate("Symbols", "no password") : password, {-5.6, 0.3, 11.2, 1.3}, 10);
  g.setPen(QPen(colors.line, kLineWidth));
  drawSlider(g, p, colors, state, kSignal);
}
std::optional<Choice> routerAt(QPointF at) { return sliderAt(at, kSignal); }

constexpr QPointF kServerSwitch{0, 3.7};

void server(QPainter &g, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(QRectF(-5, -5, 10, 10), 0.8, 0.8);
  words(g, textOf(state, "name"), {-4.6, 1, 9.2, 1.7}, 13, Qt::AlignCenter, true);
  drawToggle(g, colors, state, kServerSwitch, 1.1);
}

// One in the middle that passes on what the others say.
void drawBroker(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  server(g, colors, state);
  thin(g);
  const QPointF middle(0, -1.9);
  for (int i = 0; i < 5; ++i) {
    const double a = std::numbers::pi * (1 + 0.25 * i);
    const QPointF end = middle + QPointF(2.5 * std::cos(a), 2.1 * std::sin(a));
    g.setBrush(colors.fill);
    g.drawLine(middle, end);
    g.drawEllipse(end, 0.4, 0.4);
  }
  g.setBrush(state.value == core::Logic::One ? state.lit : colors.fill);
  g.drawEllipse(middle, 0.8, 0.8);
  words(g, "MQTT", {-3, -0.9, 6, 1.6}, 11);
}

// A page with a title and two lines.
void drawWebServer(QPainter &g, const Params &, const SymbolColors &colors, const SymbolState &state) {
  server(g, colors, state);
  thin(g);
  g.drawRoundedRect(QRectF(-3.2, -4.2, 6.4, 4.4), 0.3, 0.3);
  line(g, -3.2, -3.1, 3.2, -3.1);
  g.setBrush(state.value == core::Logic::One ? state.lit : colors.fill);
  g.drawEllipse(QPointF(-2.6, -3.65), 0.25, 0.25);
  g.setBrush(Qt::NoBrush);
  words(g, "http://", {-3, -2.9, 6, 1.6}, 11);
  line(g, -2.4, -1, 2.4, -1);
  line(g, -2.4, -0.4, 1.2, -0.4);
}
bool serverSwitchAt(QPointF at) { return near(at, kServerSwitch, 1.1); }

// --- Dashboard ---

QString number(double value) {
  const double size = std::abs(value);
  return size != 0 && (size >= 1e6 || size < 1e-3) ? QString::number(value, 'g', 3) : QString::number(std::round(value * 1000) / 1000, 'g', 6);
}
QString withUnit(const QString &text, const SymbolState &state) {
  const QString unit = textOf(state, "unit");
  return unit.isEmpty() ? text : text + ' ' + unit;
}

void card(QPainter &g, const QRectF &area, const SymbolColors &colors, const SymbolState &state) {
  g.setBrush(colors.fill);
  g.drawRoundedRect(area, 0.6, 0.6);
  const QString title = textOf(state, "title");
  words(g, title.isEmpty() ? textOf(state, "topic") : title, {area.left() + 0.5, area.top() + 0.2, area.width() - 1, 1.5}, 11);
}
QString lastText(const SymbolState &state) {
  if (!state.widget || state.widget->at < 0) return QString::fromUtf8("\u2013");
  return withUnit(state.widget->value ? number(*state.widget->value) : QString::fromStdString(state.widget->text).simplified(), state);
}

void drawValue(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const QRectF area = box<12, 6>(p);
  card(g, area, colors, state);
  words(g, lastText(state), {area.left() + 0.4, area.top() + 1.7, area.width() - 0.8, 3.8}, 26, Qt::AlignCenter, true);
}

void drawGauge(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const QRectF area = box<12, 10>(p);
  card(g, area, colors, state);
  const double low = !state.values.empty() ? state.values[0] : 0, high = state.values.size() > 1 ? state.values[1] : 100;
  const QPointF middle(0, 2.1);
  constexpr double kRadius = 4.6;
  const QRectF circle(middle.x() - kRadius, middle.y() - kRadius, 2 * kRadius, 2 * kRadius);
  g.setBrush(Qt::NoBrush);
  thin(g);
  g.drawArc(circle, 0, 180 * 16);
  for (int i = 0; i <= 10; ++i) {
    const double a = std::numbers::pi * (1 + i / 10.0), inner = i % 5 == 0 ? 0.8 : 0.9;
    const QPointF way(kRadius * std::cos(a), kRadius * std::sin(a));
    g.drawLine(middle + way * inner, middle + way);
  }
  words(g, number(low), {-5.7, 2.3, 3.4, 1.3}, 10);
  words(g, number(high), {2.3, 2.3, 3.4, 1.3}, 10);
  if (state.widget && state.widget->value && high != low) {
    const double place = std::clamp((*state.widget->value - low) / (high - low), -0.03, 1.03);
    QPen pen(colors.line, 0.45);
    pen.setCapStyle(Qt::FlatCap);
    g.setPen(pen);
    g.drawArc(circle.adjusted(0.3, 0.3, -0.3, -0.3), 180 * 16, -static_cast<int>(std::clamp(place, 0.0, 1.0) * 180 * 16));
    const double a = std::numbers::pi * (1 + place);
    g.setPen(QPen(colors.line, kLineWidth));
    g.drawLine(middle, middle + QPointF(3.4 * std::cos(a), 3.4 * std::sin(a)));
  }
  g.setPen(QPen(colors.line, kThin));
  g.setBrush(colors.line);
  g.drawEllipse(middle, 0.35, 0.35);
  words(g, lastText(state), {-5.6, 3.1, 11.2, 1.8}, 15, Qt::AlignCenter, true);
}

void drawCurve(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  const QRectF area = box<20, 12>(p);
  card(g, area, colors, state);
  const QRectF plot(area.left() + 3.6, area.top() + 2, area.width() - 4.4, area.height() - 4);
  g.setPen(QPen(colors.line, kThin));
  g.drawLine(plot.topLeft(), plot.bottomLeft());
  g.drawLine(plot.bottomLeft(), plot.bottomRight());
  const double seconds = !state.values.empty() ? state.values[0] : 60;
  words(g, QString::fromUtf8("\u2212%1 s").arg(number(seconds)), {plot.left(), plot.bottom() + 0.2, 5, 1.4}, 10, Qt::AlignLeft | Qt::AlignVCenter);
  words(g, lastText(state), {plot.right() - 9, plot.bottom() + 0.2, 9, 1.5}, 12, Qt::AlignRight | Qt::AlignVCenter, true);
  if (!state.widget || state.widget->history.empty()) return;
  // Only what can be seen decides about the scale; the last one before is where the line comes in.
  const auto &all = state.widget->history;
  const double now = std::max(state.now, static_cast<double>(all.back().first) * 1e-9);
  auto first = std::find_if(all.begin(), all.end(), [&](const auto &v) { return static_cast<double>(v.first) * 1e-9 >= now - seconds; });
  if (first != all.begin()) --first;
  const auto [least, most] = std::minmax_element(first, all.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
  double low = least->second, high = most->second;
  if (high - low < 1e-9 * std::max(1.0, std::abs(high))) low -= 1, high += 1;
  words(g, number(high), {area.left() + 0.2, plot.top() - 0.7, 3.2, 1.4}, 10, Qt::AlignRight | Qt::AlignVCenter);
  words(g, number(low), {area.left() + 0.2, plot.bottom() - 0.7, 3.2, 1.4}, 10, Qt::AlignRight | Qt::AlignVCenter);
  QPolygonF curve;
  for (auto v = first; v != all.end(); ++v) curve << QPointF(plot.right() - (now - static_cast<double>(v->first) * 1e-9) / seconds * plot.width(), plot.bottom() - (v->second - low) / (high - low) * plot.height());
  g.save();
  g.setClipRect(plot.adjusted(0, -0.2, 0.3, 0.2), Qt::IntersectClip);
  g.setBrush(Qt::NoBrush);
  QPen pen(colors.line, 0.2);
  pen.setJoinStyle(Qt::RoundJoin);
  g.setPen(pen);
  g.drawPolyline(curve);
  g.setBrush(colors.line);
  g.drawEllipse(curve.back(), 0.15, 0.15);
  g.restore();
}

constexpr QPointF kDashSwitch{0, 0.9};
void drawDashSwitch(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  card(g, box<10, 6>(p), colors, state);
  drawToggle(g, colors, state, kDashSwitch, 2);
}
bool dashSwitchAt(QPointF at) { return near(at, kDashSwitch, 2); }

constexpr double kTrack = 5; // half of its length
constexpr QPointF kDashSlider{0, 0.1};
void drawDashSlider(QPainter &g, const Params &p, const SymbolColors &colors, const SymbolState &state) {
  card(g, box<14, 6>(p), colors, state);
  const double part = percentOf(p, state) / 100.0;
  const double low = !state.values.empty() ? state.values[0] : 0, high = state.values.size() > 1 ? state.values[1] : 100;
  thin(g);
  line(g, -kTrack, kDashSlider.y(), kTrack, kDashSlider.y());
  g.setPen(QPen(colors.line, 0.35));
  const double knob = -kTrack + 2 * kTrack * part;
  if (part > 0) line(g, -kTrack, kDashSlider.y(), knob, kDashSlider.y());
  g.setBrush(colors.line);
  g.setPen(QPen(colors.line, kThin));
  g.drawEllipse(QPointF(knob, kDashSlider.y()), 0.55, 0.55);
  words(g, withUnit(number(low + (high - low) * part), state), {-6, 0.9, 12, 1.8}, 14, Qt::AlignCenter, true);
}
std::optional<Choice> dashSliderAt(QPointF at) {
  if (std::abs(at.y() - kDashSlider.y()) > 0.9) return std::nullopt;
  return Choice{static_cast<unsigned>(std::clamp(std::round((at.x() + kTrack) / (2 * kTrack) * 100), 0.0, 100.0))};
}

// The whole symbol, made smaller, as if it was used.
template <auto Draw, int W, int H> void small(QPainter &g, const SymbolColors &colors) {
  const double scale = std::min(7.0 / W, 5.0 / H);
  g.scale(scale, scale);
  g.setPen(QPen(colors.line, kLineWidth / scale));
  static const std::map<std::string, std::string> kNone;
  static const net::Widget kExample{.value = 60, .at = 60 * net::kSecond, .history = {{0, 20}, {15 * net::kSecond, 45}, {30 * net::kSecond, 35}, {45 * net::kSecond, 70}, {60 * net::kSecond, 60}}};
  Params p;
  p.data = {70};
  Draw(g, p, colors, {.value = core::Logic::One, .lit = QColor(255, 214, 64), .texts = &kNone, .widget = &kExample, .now = 60});
}

} // namespace

void addNetworkSymbols(std::vector<Symbol> &all) {
  all.push_back({"router", QT_TRANSLATE_NOOP("Symbols", "Wi-Fi router"), kNetwork, "iot network wifi wlan access point ssid password signal internet", false, noPins, box<12, 10>, drawRouter, small<drawRouter, 12, 10>, routerAt});
  all.push_back({"mqtt_broker", QT_TRANSLATE_NOOP("Symbols", "MQTT broker"), kNetwork, "iot network server mosquitto publish subscribe topic", false, noPins, box<10, 10>, drawBroker, small<drawBroker, 10, 10>, nullptr, serverSwitchAt});
  all.push_back({"web_server", QT_TRANSLATE_NOOP("Symbols", "Web server"), kNetwork, "iot network http api rest json page", false, noPins, box<10, 10>, drawWebServer, small<drawWebServer, 10, 10>, nullptr, serverSwitchAt});
  all.push_back({"dash_value", QT_TRANSLATE_NOOP("Symbols", "Value"), kDashboard, "iot network dashboard mqtt text number show", false, noPins, box<12, 6>, drawValue, small<drawValue, 12, 6>});
  all.push_back({"dash_gauge", QT_TRANSLATE_NOOP("Symbols", "Gauge"), kDashboard, "iot network dashboard mqtt meter needle show", false, noPins, box<12, 10>, drawGauge, small<drawGauge, 12, 10>});
  all.push_back({"dash_curve", QT_TRANSLATE_NOOP("Symbols", "Curve"), kDashboard, "iot network dashboard mqtt chart graph plot history show", false, noPins, box<20, 12>, drawCurve, small<drawCurve, 20, 12>});
  all.push_back({"dash_switch", QT_TRANSLATE_NOOP("Symbols", "Dashboard switch"), kDashboard, "iot network mqtt button on off send control", false, noPins, box<10, 6>, drawDashSwitch, small<drawDashSwitch, 10, 6>, nullptr, dashSwitchAt});
  all.push_back({"dash_slider", QT_TRANSLATE_NOOP("Symbols", "Dashboard slider"), kDashboard, "iot network mqtt number send control", false, noPins, box<14, 6>, drawDashSlider, small<drawDashSlider, 14, 6>, dashSliderAt});
}

} // namespace app

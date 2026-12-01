/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ManetteGlyphs.h"

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QPainter>
#include <QPainterPath>

using ManettePad::Style;

namespace
{
const QColor BODY(36, 38, 48);
const QColor RIM(255, 255, 255, 46);
const QColor INK(238, 240, 248);

QRectF Square(const QRectF& rect)
{
  const qreal s = std::min(rect.width(), rect.height());
  return QRectF(rect.center().x() - s / 2, rect.center().y() - s / 2, s, s);
}

void Text(QPainter& p, const QRectF& r, const QString& text, qreal px, QColor color, int weight = 800)
{
  QFont f = p.font();
  f.setPixelSize(std::max(1, int(px)));
  f.setWeight(static_cast<QFont::Weight>(weight));
  f.setLetterSpacing(QFont::PercentageSpacing, 100);
  p.setFont(f);
  p.setPen(color);
  p.drawText(r, Qt::AlignCenter, text);
}

void Disc(QPainter& p, const QRectF& r, QColor fill)
{
  p.setPen(QPen(RIM, std::max<qreal>(1, r.width() * 0.04)));
  QRadialGradient g(r.center() - QPointF(r.width() * 0.15, r.height() * 0.2), r.width() * 0.7);
  g.setColorAt(0, fill.lighter(125));
  g.setColorAt(1, fill);
  p.setBrush(g);
  p.drawEllipse(r);
}

// The four face symbols of the PlayStation, as strokes
void PsSymbol(QPainter& p, const QRectF& r, const QString& which)
{
  const qreal s = r.width();
  const QPointF c = r.center();
  QPen pen;
  pen.setWidthF(s * 0.075);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  p.setBrush(Qt::NoBrush);
  if (which == QLatin1String("A"))  // cross
  {
    pen.setColor(QColor(124, 178, 232));
    p.setPen(pen);
    const qreal d = s * 0.19;
    p.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
    p.drawLine(c + QPointF(-d, d), c + QPointF(d, -d));
  }
  else if (which == QLatin1String("B"))  // circle
  {
    pen.setColor(QColor(255, 102, 102));
    p.setPen(pen);
    p.drawEllipse(c, s * 0.2, s * 0.2);
  }
  else if (which == QLatin1String("X"))  // square
  {
    pen.setColor(QColor(232, 140, 200));
    p.setPen(pen);
    const qreal d = s * 0.18;
    p.drawRect(QRectF(c.x() - d, c.y() - d, 2 * d, 2 * d));
  }
  else  // triangle
  {
    pen.setColor(QColor(64, 226, 160));
    p.setPen(pen);
    const qreal d = s * 0.22;
    QPainterPath t;
    t.moveTo(c.x(), c.y() - d);
    t.lineTo(c.x() + d * 0.95, c.y() + d * 0.65);
    t.lineTo(c.x() - d * 0.95, c.y() + d * 0.65);
    t.closeSubpath();
    p.drawPath(t);
  }
}

void FaceButton(QPainter& p, const QRectF& rect, const QString& which, Style style)
{
  const QRectF r = Square(rect).adjusted(rect.width() * 0.06, rect.width() * 0.06,
                                         -rect.width() * 0.06, -rect.width() * 0.06);
  switch (style)
  {
  case Style::PlayStation:
    Disc(p, r, BODY);
    PsSymbol(p, r, which);
    break;
  case Style::Nintendo:
    Disc(p, r, BODY);
    Text(p, r, which, r.height() * 0.5, INK);
    break;
  default:
  {
    QColor color = which == QLatin1String("A") ? QColor(96, 190, 74) :
                   which == QLatin1String("B") ? QColor(222, 64, 58) :
                   which == QLatin1String("X") ? QColor(52, 128, 226) :
                                                 QColor(242, 186, 32);
    Disc(p, r, BODY);
    Text(p, r, which, r.height() * 0.52, color.lighter(115));
    break;
  }
  }
}

// Shoulder (flat top) or trigger (rounded top) with its name
void Shoulder(QPainter& p, const QRectF& rect, const QString& text, bool trigger)
{
  const QRectF s = Square(rect);
  QRectF r(s.left() + s.width() * 0.02, s.top() + s.height() * (trigger ? 0.14 : 0.24),
           s.width() * 0.96, s.height() * (trigger ? 0.72 : 0.52));
  QPainterPath path;
  if (trigger)
  {
    const qreal rad = r.width() * 0.32;
    path.moveTo(r.left(), r.bottom() - r.height() * 0.12);
    path.lineTo(r.left(), r.top() + rad);
    path.quadTo(r.left(), r.top(), r.left() + rad, r.top());
    path.lineTo(r.right() - rad, r.top());
    path.quadTo(r.right(), r.top(), r.right(), r.top() + rad);
    path.lineTo(r.right(), r.bottom() - r.height() * 0.12);
    path.quadTo(r.right(), r.bottom(), r.right() - r.height() * 0.12, r.bottom());
    path.lineTo(r.left() + r.height() * 0.12, r.bottom());
    path.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - r.height() * 0.12);
  }
  else
  {
    path.addRoundedRect(r, r.height() * 0.42, r.height() * 0.42);
  }
  p.setPen(QPen(RIM, std::max<qreal>(1, s.width() * 0.03)));
  p.setBrush(BODY);
  p.drawPath(path);
  Text(p, r, text, r.height() * (text.size() > 2 ? 0.42 : 0.5), INK);
}

// A pill (start / select) with a symbol drawn inside
void Pill(QPainter& p, const QRectF& rect, const std::function<void(const QRectF&)>& inside)
{
  const QRectF s = Square(rect);
  const QRectF r(s.left() + s.width() * 0.06, s.top() + s.height() * 0.24, s.width() * 0.88,
                 s.height() * 0.52);
  p.setPen(QPen(RIM, std::max<qreal>(1, s.width() * 0.03)));
  p.setBrush(BODY);
  p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
  inside(r);
}

void DPad(QPainter& p, const QRectF& rect, const QString& dirs)
{
  const QRectF s = Square(rect);
  const QPointF c = s.center();
  const qreal arm = s.width() * 0.44, t = s.width() * 0.16;
  QPainterPath cross;
  cross.addRoundedRect(QRectF(c.x() - arm, c.y() - t, 2 * arm, 2 * t), t * 0.4, t * 0.4);
  cross.addRoundedRect(QRectF(c.x() - t, c.y() - arm, 2 * t, 2 * arm), t * 0.4, t * 0.4);
  cross.setFillRule(Qt::WindingFill);
  p.setPen(QPen(RIM, std::max<qreal>(1, s.width() * 0.03)));
  p.setBrush(BODY);
  p.drawPath(cross.simplified());
  p.setPen(Qt::NoPen);
  for (const QChar ch : dirs)
  {
    QRectF part;
    if (ch == QLatin1Char('U'))
      part = QRectF(c.x() - t, c.y() - arm, 2 * t, arm - t);
    else if (ch == QLatin1Char('D'))
      part = QRectF(c.x() - t, c.y() + t, 2 * t, arm - t);
    else if (ch == QLatin1Char('L'))
      part = QRectF(c.x() - arm, c.y() - t, arm - t, 2 * t);
    else if (ch == QLatin1Char('R'))
      part = QRectF(c.x() + t, c.y() - t, arm - t, 2 * t);
    else
      continue;
    p.setBrush(QColor(255, 255, 255, 200));
    p.drawRoundedRect(part.adjusted(t * 0.25, t * 0.25, -t * 0.25, -t * 0.25), t * 0.25, t * 0.25);
  }
  if (dirs.isEmpty())
  {
    // little arrows
    p.setBrush(QColor(255, 255, 255, 120));
    const qreal a = t * 0.5;
    for (int i = 0; i < 4; ++i)
    {
      p.save();
      p.translate(c);
      p.rotate(90 * i);
      QPainterPath tri;
      tri.moveTo(0, -arm + t * 0.35);
      tri.lineTo(a, -arm + t * 0.35 + a);
      tri.lineTo(-a, -arm + t * 0.35 + a);
      tri.closeSubpath();
      p.drawPath(tri);
      p.restore();
    }
  }
}

void Stick(QPainter& p, const QRectF& rect, const QString& letter, const QString& dirs, bool click)
{
  const QRectF s = Square(rect);
  const QPointF c = s.center();
  const qreal r = s.width() * 0.44;
  p.setPen(QPen(RIM, std::max<qreal>(1, s.width() * 0.03)));
  p.setBrush(QColor(24, 25, 32));
  p.drawEllipse(c, r, r);
  QRadialGradient g(c - QPointF(r * 0.2, r * 0.25), r);
  g.setColorAt(0, BODY.lighter(150));
  g.setColorAt(1, BODY);
  p.setBrush(g);
  p.drawEllipse(c, r * 0.72, r * 0.72);
  Text(p, QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), click ? letter + QStringLiteral("3") : letter,
       r * (click ? 0.62 : 0.78), INK);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, 210));
  for (const QChar ch : dirs)
  {
    const QPointF v = ch == QLatin1Char('U') ? QPointF(0, -1) :
                      ch == QLatin1Char('D') ? QPointF(0, 1) :
                      ch == QLatin1Char('L') ? QPointF(-1, 0) :
                      ch == QLatin1Char('R') ? QPointF(1, 0) :
                                               QPointF();
    if (!v.isNull())
      p.drawEllipse(c + v * r * 0.88, r * 0.13, r * 0.13);
  }
}

QString Dirs(const QString& name)
{
  const qsizetype dash = name.lastIndexOf(QLatin1Char('-'));
  if (dash <= 0)
    return {};
  const QString tail = name.mid(dash + 1);
  for (const QChar ch : tail)
  {
    if (!QStringLiteral("UDLR").contains(ch))
      return {};
  }
  return tail;
}
}  // namespace

namespace ManetteGlyphs
{
void Draw(QPainter& p, const QString& raw, const QRectF& rect, Style style)
{
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  QString name = raw;
  if (name == QLatin1String("Start-Pause"))
    name = QStringLiteral("Start");

  if (name == QLatin1String("A") || name == QLatin1String("B") || name == QLatin1String("X") ||
      name == QLatin1String("Y"))
  {
    FaceButton(p, rect, name, style);
  }
  else if (name == QLatin1String("L") || name.startsWith(QLatin1String("L-")))
  {
    Shoulder(p, rect,
             style == Style::Xbox ? QStringLiteral("LB") :
             style == Style::PlayStation ? QStringLiteral("L1") : QStringLiteral("L"),
             false);
  }
  else if (name == QLatin1String("R") || name.startsWith(QLatin1String("R-")))
  {
    Shoulder(p, rect,
             style == Style::Xbox ? QStringLiteral("RB") :
             style == Style::PlayStation ? QStringLiteral("R1") : QStringLiteral("R"),
             false);
  }
  else if (name == QLatin1String("Z") || name.startsWith(QLatin1String("Z-")))
  {
    Shoulder(p, rect,
             style == Style::Xbox ? QStringLiteral("LT") :
             style == Style::PlayStation ? QStringLiteral("L2") : QStringLiteral("ZL"),
             true);
  }
  else if (name == QLatin1String("ZR"))
  {
    Shoulder(p, rect,
             style == Style::Xbox ? QStringLiteral("RT") :
             style == Style::PlayStation ? QStringLiteral("R2") : QStringLiteral("ZR"),
             true);
  }
  else if (name == QLatin1String("Start"))
  {
    Pill(p, rect, [&](const QRectF& r) {
      if (style == Style::Nintendo)
      {
        Text(p, r, QStringLiteral("+"), r.height() * 0.95, INK, 700);
        return;
      }
      if (style == Style::PlayStation)
      {
        Text(p, r, QStringLiteral("OPTIONS"), r.height() * 0.34, INK, 700);
        return;
      }
      // Xbox "menu": three lines
      p.setPen(QPen(INK, r.height() * 0.09, Qt::SolidLine, Qt::RoundCap));
      const qreal w = r.height() * 0.42;
      for (int i = -1; i <= 1; ++i)
      {
        const qreal y = r.center().y() + i * r.height() * 0.17;
        p.drawLine(QPointF(r.center().x() - w / 2, y), QPointF(r.center().x() + w / 2, y));
      }
    });
  }
  else if (name == QLatin1String("Select"))
  {
    Pill(p, rect, [&](const QRectF& r) {
      if (style == Style::Nintendo)
      {
        Text(p, r, QStringLiteral("−"), r.height() * 0.95, INK, 700);
        return;
      }
      if (style == Style::PlayStation)
      {
        Text(p, r, QStringLiteral("SHARE"), r.height() * 0.36, INK, 700);
        return;
      }
      // Xbox "view": two overlapping windows
      p.setPen(QPen(INK, r.height() * 0.08));
      p.setBrush(Qt::NoBrush);
      const qreal w = r.height() * 0.34;
      const QPointF c = r.center();
      p.drawRoundedRect(QRectF(c.x() - w * 0.75, c.y() - w * 0.65, w, w * 0.8), 1.5, 1.5);
      p.setBrush(BODY);
      p.drawRoundedRect(QRectF(c.x() - w * 0.25, c.y() - w * 0.15, w, w * 0.8), 1.5, 1.5);
    });
  }
  else if (name == QLatin1String("Guide"))
  {
    const QRectF r = Square(rect).adjusted(rect.width() * 0.08, rect.width() * 0.08,
                                           -rect.width() * 0.08, -rect.width() * 0.08);
    Disc(p, r, style == Style::Xbox ? QColor(32, 120, 40) : BODY);
    Text(p, r,
         style == Style::Xbox ? QStringLiteral("X") :
         style == Style::PlayStation ? QStringLiteral("PS") : QStringLiteral("⌂"),
         r.height() * (style == Style::PlayStation ? 0.4 : 0.55), INK);
  }
  else if (name.startsWith(QLatin1String("D-Pad")))
  {
    DPad(p, rect, Dirs(name));
  }
  else if (name.startsWith(QLatin1String("Control_Stick")) || name == QLatin1String("L3"))
  {
    Stick(p, rect, QStringLiteral("L"), Dirs(name), name == QLatin1String("L3"));
  }
  else if (name.startsWith(QLatin1String("C-Stick")) || name == QLatin1String("R3"))
  {
    Stick(p, rect, QStringLiteral("R"), Dirs(name), name == QLatin1String("R3"));
  }
  p.restore();
}

QString Label(const QString& name, Style style)
{
  if (style == Style::PlayStation)
  {
    if (name == QLatin1String("A"))
      return QStringLiteral("✕");
    if (name == QLatin1String("B"))
      return QStringLiteral("○");
    if (name == QLatin1String("X"))
      return QStringLiteral("□");
    if (name == QLatin1String("Y"))
      return QStringLiteral("△");
    if (name == QLatin1String("L"))
      return QStringLiteral("L1");
    if (name == QLatin1String("R"))
      return QStringLiteral("R1");
    if (name == QLatin1String("Z"))
      return QStringLiteral("L2");
    if (name == QLatin1String("ZR"))
      return QStringLiteral("R2");
    if (name.startsWith(QLatin1String("Start")))
      return QStringLiteral("OPTIONS");
    if (name == QLatin1String("Select"))
      return QStringLiteral("SHARE");
    if (name == QLatin1String("Guide"))
      return QStringLiteral("PS");
  }
  else if (style == Style::Nintendo)
  {
    if (name == QLatin1String("Z"))
      return QStringLiteral("ZL");
    if (name.startsWith(QLatin1String("Start")))
      return QStringLiteral("+");
    if (name == QLatin1String("Select"))
      return QStringLiteral("−");
    if (name == QLatin1String("Guide"))
      return QStringLiteral("HOME");
  }
  else
  {
    if (name == QLatin1String("L"))
      return QStringLiteral("LB");
    if (name == QLatin1String("R"))
      return QStringLiteral("RB");
    if (name == QLatin1String("Z"))
      return QStringLiteral("LT");
    if (name == QLatin1String("ZR"))
      return QStringLiteral("RT");
    if (name.startsWith(QLatin1String("Start")))
      return QStringLiteral("Menu");
    if (name == QLatin1String("Select"))
      return QStringLiteral("Affichage");
    if (name == QLatin1String("Guide"))
      return QStringLiteral("Xbox");
  }
  if (name.startsWith(QLatin1String("D-Pad")))
    return QStringLiteral("croix");
  if (name.startsWith(QLatin1String("Control_Stick")))
    return QStringLiteral("stick gauche");
  if (name.startsWith(QLatin1String("C-Stick")))
    return QStringLiteral("stick droit");
  return name;
}
}  // namespace ManetteGlyphs

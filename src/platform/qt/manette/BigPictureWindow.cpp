/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Controller-friendly fullscreen interface, adapted from the "Mode manette" of the
 * DestyNova42/dolphin and DestyNova42/RMG forks.
 */

#include "BigPictureWindow.h"
#include "Cartridge3D.h"
#include "ManetteCore.h"
#include "ManetteGlyphs.h"
#include "ManetteRemap.h"
#include "ManetteTrace.h"
#include "ManetteWin.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QLocale>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QTime>
#include <QTimer>
#include <QTransform>
#include <QUrl>
#include <QWheelEvent>
#include <QWindow>

#include <mgba/core/core.h>

#include "BigPictureAudio.h"
#include "ManettePad.hpp"

using Sound = BigPictureAudio::Sound;
namespace Prefs = BigPicturePrefs;

// ================================================================== small shims

std::string ManetteGame::GetGameID() const
{
  if (crc32 != 0)
    return QStringLiteral("%1").arg(crc32, 8, 16, QLatin1Char('0')).toStdString();
  return QStringLiteral("f%1").arg(QString::number(qHash(QString::fromStdString(file)), 16)).toStdString();
}

std::string ManetteGame::GetFileName() const
{
  return QFileInfo(QString::fromStdString(file)).completeBaseName().toStdString();
}

std::chrono::milliseconds TimePlayed::GetTimePlayed(const std::string& game_id) const
{
  return std::chrono::milliseconds(
      ManetteQSettings()
          .value(QStringLiteral("playtime/") + QString::fromStdString(game_id), 0)
          .toLongLong());
}

void TimePlayed::Add(const std::string& game_id, std::chrono::milliseconds time)
{
  if (game_id.empty() || time.count() <= 0)
    return;
  const QString key = QStringLiteral("playtime/") + QString::fromStdString(game_id);
  QSettings& q = ManetteQSettings();
  q.setValue(key, q.value(key, 0).toLongLong() + time.count());
}

namespace
{
// Theme colours (changed by ApplyTheme)
QColor BG(13, 11, 26);
QColor SURFACE(23, 20, 43);
QColor SURFACE_DEEP(18, 15, 36);
QColor RAISED(34, 29, 61);
QColor LINE(46, 40, 80);
QColor TEXT_MAIN(244, 241, 255);
QColor TEXT_SOFT(185, 178, 214);
QColor TEXT_DIM(141, 133, 179);
QColor ACCENT(139, 108, 255);
QColor ACCENT_SOFT(201, 185, 255);

struct Palette
{
  QColor bg, surface, deep, raised, line, text, soft, dim, accent, accent_soft;
};

Palette PaletteFor(BigPicturePrefs::Theme theme)
{
  using T = BigPicturePrefs::Theme;
  switch (theme)
  {
  case T::Indigo:  // the original purple console
    return {{30, 22, 66},     {44, 34, 92},     {37, 28, 79},     {58, 46, 116},
            {76, 62, 142},    {246, 243, 255},  {200, 192, 236},  {150, 142, 196},
            {150, 128, 255},  {208, 196, 255}};
  case T::Glacier:  // translucent blue
    return {{12, 36, 54},     {18, 52, 76},     {15, 44, 65},     {26, 70, 100},
            {38, 92, 126},    {236, 248, 255},  {180, 216, 238},  {130, 170, 196},
            {98, 206, 240},   {186, 232, 250}};
  case T::Fuchsia:
    return {{52, 12, 40},     {76, 20, 58},     {64, 16, 49},     {98, 28, 76},
            {124, 40, 96},    {255, 240, 250},  {244, 190, 226},  {200, 140, 180},
            {255, 96, 184},   {255, 186, 226}};
  case T::Orange:
    return {{56, 24, 8},      {82, 36, 12},     {69, 30, 10},     {106, 48, 18},
            {134, 64, 26},    {255, 244, 234},  {255, 208, 176},  {212, 160, 126},
            {255, 150, 52},   {255, 202, 150}};
  case T::Black:
    return {{8, 8, 10},       {22, 22, 26},     {14, 14, 17},     {36, 36, 42},
            {54, 54, 62},     {242, 242, 246},  {174, 174, 184},  {124, 124, 136},
            {160, 160, 178},  {218, 218, 228}};
  case T::Platinum:  // Game Boy Advance SP silver
    return {{40, 42, 48},     {56, 59, 67},     {48, 50, 57},     {72, 76, 86},
            {94, 98, 110},    {246, 247, 250},  {200, 204, 214},  {150, 154, 166},
            {120, 170, 232},  {196, 220, 250}};
  case T::Spice:
    return {{58, 34, 10},     {84, 50, 16},     {71, 42, 13},     {108, 66, 22},
            {136, 86, 30},    {255, 248, 236},  {246, 220, 176},  {204, 176, 132},
            {255, 196, 60},   {255, 226, 150}};
  case T::Gold:
    return {{52, 41, 10},     {76, 60, 16},     {64, 50, 13},     {98, 78, 24},
            {126, 102, 36},   {255, 250, 232},  {242, 222, 162},  {198, 178, 118},
            {244, 198, 50},   {255, 230, 142}};
  default:
    return {{15, 14, 26},     {25, 24, 43},     {20, 19, 36},     {36, 34, 58},
            {48, 46, 76},     {241, 242, 250},  {186, 188, 214},  {140, 142, 176},
            {91, 200, 232},   {143, 220, 242}};
  }
}
const QColor OK_GREEN(91, 214, 154);
const QColor WARN(255, 180, 71);
const QColor DANGER(255, 180, 163);

constexpr int POLL_INTERVAL_MS = 16;
constexpr qint64 REPEAT_DELAY_MS = 350;
constexpr qint64 REPEAT_RATE_MS = 85;
constexpr int SLOT_COUNT = 8;

constexpr u32 Bit(int action)
{
  return 1u << action;
}

qreal EaseOut(qreal t)
{
  t = std::clamp<qreal>(t, 0, 1);
  return 1 - (1 - t) * (1 - t) * (1 - t);
}

qreal EaseInOut(qreal t)
{
  t = std::clamp<qreal>(t, 0, 1);
  return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

// Deterministic pseudo-random in [0, 1) for the background effects.
qreal Hash01(int i, int salt)
{
  u32 x = static_cast<u32>(i) * 747796405u + static_cast<u32>(salt) * 2891336453u;
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return (x & 0xFFFFFF) / static_cast<qreal>(0x1000000);
}

QPainterPath CubePath(qreal s)
{
  // Outline of a Game Boy Advance (body, screen, cross, A / B) centred on (0, 0), width s.
  const qreal w = s * 0.5, h = s * 0.27;
  QPainterPath p;
  p.addRoundedRect(QRectF(-w, -h, 2 * w, 2 * h), h * 0.8, h * 0.8);
  p.addRoundedRect(QRectF(-w * 0.5, -h * 0.7, w, h * 1.4), s * 0.03, s * 0.03);
  const QPointF d(-w * 0.74, 0);
  const qreal t = s * 0.035, l = s * 0.09;
  p.addRect(QRectF(d.x() - l, d.y() - t, 2 * l, 2 * t));
  p.addRect(QRectF(d.x() - t, d.y() - l, 2 * t, 2 * l));
  p.addEllipse(QPointF(w * 0.8, -h * 0.18), s * 0.05, s * 0.05);
  p.addEllipse(QPointF(w * 0.64, h * 0.18), s * 0.05, s * 0.05);
  return p;
}

QString PlatformName(const ManetteGame& g)
{
  if (g.platform == mPLATFORM_GB)
    return g.color ? QStringLiteral("Game Boy Color") : QStringLiteral("Game Boy");
  return QStringLiteral("Game Boy Advance");
}

// Region from the ROM database name ("(E)", "(U)"…) or the header
QString RegionName(const std::string& region)
{
  const QString r = QString::fromStdString(region).toLower();
  if (r.contains(QStringLiteral("japan")) || r == QStringLiteral("j"))
    return QStringLiteral("Japon");
  if (r.contains(QStringLiteral("usa")) || r.contains(QStringLiteral("america")) ||
      r.contains(QStringLiteral("ntsc")))
    return QStringLiteral("Amérique");
  if (r.contains(QStringLiteral("europe")) || r.contains(QStringLiteral("pal")) ||
      r.contains(QStringLiteral("germany")) || r.contains(QStringLiteral("france")) ||
      r.contains(QStringLiteral("spain")) || r.contains(QStringLiteral("italy")) ||
      r.contains(QStringLiteral("australia")))
    return QStringLiteral("Europe");
  return QString();
}

// Second line under the title: the full name of the game database, or the file name
QString GameDescription(const ManetteGame& g)
{
  const QString title = QString::fromStdString(g.title).trimmed();
  if (!title.isEmpty())
    return title;
  return QFileInfo(QString::fromStdString(g.file)).fileName();
}

QString LastPlayedKey(const QString& path)
{
  return QStringLiteral("lastplayed/") + QString::number(qHash(path), 16);
}

// Pause menu entries
enum PauseItem
{
  PAUSE_RESUME,
  PAUSE_SAVE,
  PAUSE_LOAD,
  PAUSE_QUICK,
  PAUSE_SETTINGS,
  PAUSE_RESET,
  PAUSE_SCREENSHOT,
  PAUSE_QUIT,
};

// Clean title from the No-Intro name: "Golden Sun (Europe) (En,Fr)" -> "Golden Sun"
QString CleanTitle(const QString& name)
{
  QString t = name;
  t.remove(QRegularExpression(QStringLiteral("\\s*[\\(\\[][^\\)\\]]*[\\)\\]]")));
  return t.trimmed();
}
}  // namespace

namespace
{
// Logo: a little Game Boy Advance seen from the front (body, screen, cross, A / B), in the
// colours of the original indigo console.
void DrawCubeLogo(QPainter& painter, const QPointF& c, qreal s, qreal opacity = 1.0)
{
  painter.save();
  painter.setOpacity(painter.opacity() * opacity);
  painter.setPen(Qt::NoPen);
  const QRectF body(c.x() - s * 1.15, c.y() - s * 0.62, s * 2.3, s * 1.24);
  QLinearGradient g(body.topLeft(), body.bottomLeft());
  g.setColorAt(0, QColor(126, 104, 232));
  g.setColorAt(1, QColor(78, 58, 176));
  painter.setBrush(g);
  painter.drawRoundedRect(body, s * 0.5, s * 0.5);
  // screen bezel and screen
  const QRectF bezel(c.x() - s * 0.6, c.y() - s * 0.44, s * 1.2, s * 0.86);
  painter.setBrush(QColor(38, 34, 60));
  painter.drawRoundedRect(bezel, s * 0.1, s * 0.1);
  const QRectF screen = bezel.adjusted(s * 0.12, s * 0.12, -s * 0.12, -s * 0.12);
  QLinearGradient sg(screen.topLeft(), screen.bottomRight());
  sg.setColorAt(0, QColor(120, 210, 240));
  sg.setColorAt(1, QColor(60, 120, 200));
  painter.setBrush(sg);
  painter.drawRect(screen);
  // cross
  painter.setBrush(QColor(30, 26, 48));
  const QPointF d(c.x() - s * 0.86, c.y() - s * 0.02);
  const qreal t = s * 0.09, l = s * 0.24;
  painter.drawRoundedRect(QRectF(d.x() - l, d.y() - t, 2 * l, 2 * t), t * 0.4, t * 0.4);
  painter.drawRoundedRect(QRectF(d.x() - t, d.y() - l, 2 * t, 2 * l), t * 0.4, t * 0.4);
  // A and B
  painter.setBrush(QColor(44, 38, 72));
  painter.drawEllipse(QPointF(c.x() + s * 0.95, c.y() - s * 0.1), s * 0.13, s * 0.13);
  painter.drawEllipse(QPointF(c.x() + s * 0.76, c.y() + s * 0.1), s * 0.13, s * 0.13);
  painter.restore();
}

// "mGBA" in heavy slanted letters with a slight extrusion
QString g_logo_family;  // GameCube.ttf: the lettering of the logo

// "mGBA": the lowercase m does not exist in the GameCube lettering, it is drawn in its
// style (straight stems, rounded top), followed by "GBA" in the font.
QPainterPath WordmarkPath(const QFont& font)
{
  QPainterPath path;
  const QFontMetricsF fm(font);
  const qreal cap = fm.capHeight() > 0 ? fm.capHeight() : fm.ascent() * 0.7;
  const qreal t = cap * 0.26, h = cap * 0.74, w = cap * 1.32, r = t * 1.1;
  // m, baseline at y = 0
  QPainterPath m;
  m.moveTo(0, 0);
  m.lineTo(0, -h + r);
  m.quadTo(0, -h, r, -h);
  m.lineTo(w - r, -h);
  m.quadTo(w, -h, w, -h + r);
  m.lineTo(w, 0);
  m.closeSubpath();
  const qreal cw = (w - 3 * t) / 2, cr = t * 0.45;
  for (const qreal x0 : {t, 2 * t + cw})
  {
    QPainterPath counter;
    counter.moveTo(x0, 1);
    counter.lineTo(x0, -h + t + cr);
    counter.quadTo(x0, -h + t, x0 + cr, -h + t);
    counter.lineTo(x0 + cw - cr, -h + t);
    counter.quadTo(x0 + cw, -h + t, x0 + cw, -h + t + cr);
    counter.lineTo(x0 + cw, 1);
    counter.closeSubpath();
    m = m.subtracted(counter);
  }
  path.addPath(m);
  path.addText(QPointF(w + cap * 0.24, 0), font, QStringLiteral("GBA"));
  return path;
}

void DrawWordmark(QPainter& painter, const QFont& base, const QRectF& r, Qt::Alignment align,
                  const QColor& face, qreal depth, qreal opacity = 1.0)
{
  painter.save();
  painter.setOpacity(painter.opacity() * opacity);
  painter.setRenderHint(QPainter::Antialiasing);
  QFont font(g_logo_family.isEmpty() ? base.family() : g_logo_family);
  font.setPixelSize(std::max(1, int(base.pixelSize() * 0.92)));
  font.setHintingPreference(QFont::PreferNoHinting);
  QPainterPath path = WordmarkPath(font);
  const QRectF b = path.boundingRect();
  qreal x = r.left() - b.left();
  if (align & Qt::AlignHCenter)
    x = r.center().x() - b.center().x();
  else if (align & Qt::AlignRight)
    x = r.right() - b.right();
  qreal y = r.center().y() - b.center().y();
  if (align & Qt::AlignTop)
    y = r.top() - b.top();
  else if (align & Qt::AlignBottom)
    y = r.bottom() - b.bottom();
  path.translate(x, y);
  painter.setPen(Qt::NoPen);
  const int steps = std::max(2, int(depth));
  for (int i = steps; i >= 1; --i)
  {
    const qreal t = static_cast<qreal>(i) / steps;
    painter.setBrush(QColor(40, 28, 110).lighter(100 + int(40 * (1 - t))));
    painter.drawPath(path.translated(depth * t * 0.6, depth * t));
  }
  painter.setBrush(face);
  painter.drawPath(path);
  painter.restore();
}

}  // namespace

// Small click-through window used to show notifications over a running game.
class NotifierWidget final : public QWidget
{
public:
  explicit NotifierWidget(std::function<void(QPainter&)> paint)
      : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                             Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus),
        m_paint(std::move(paint))
  {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
  }

protected:
  void paintEvent(QPaintEvent*) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    m_paint(painter);
  }

private:
  std::function<void(QPainter&)> m_paint;
};

// ================================================================== lifecycle

BigPictureWindow::BigPictureWindow(QWidget* parent) : QWidget(parent)
{
  setWindowTitle(tr("mGBA - Mode manette"));
  // Above the game window: launching and the pause menu happen over it, with no flash
  setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
  setAttribute(Qt::WA_TranslucentBackground);  // the pause menu shows the game behind it
  setFocusPolicy(Qt::StrongFocus);
  setCursor(Qt::BlankCursor);
  setMouseTracking(true);
  m_cursor_timer = new QTimer(this);
  m_cursor_timer->setSingleShot(true);
  m_cursor_timer->setInterval(2500);
  connect(m_cursor_timer, &QTimer::timeout, this, [this] { setCursor(Qt::BlankCursor); });

  ManetteTrace::Write("mode manette : manettes (SDL)");
  ManettePad::Init();
  ManetteTrace::Write("mode manette : manettes pretes");

  m_cartridge = std::make_unique<Cartridge3D>();

  const auto load_font = [&](const QString& file) {
    const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/Manette/Fonts/") + file);
    const QStringList families =
        id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList{};
    return families.isEmpty() ? QStringLiteral("Segoe UI") : families.front();
  };
  m_display_family = load_font(QStringLiteral("SpaceGrotesk.ttf"));
  m_text_family = load_font(QStringLiteral("Inter.ttf"));
  g_logo_family = load_font(QStringLiteral("GameCube.ttf"));

  const QStringList favorites =
      ManetteQSettings().value(QStringLiteral("favorites")).toStringList();
  m_favorites = QSet<QString>(favorites.begin(), favorites.end());

  ManetteTrace::Write("mode manette : son");
  m_audio = std::make_unique<BigPictureAudio>();
  ManetteTrace::Write("mode manette : son pret");

  BigPictureSettingsHost host;
  host.open_classic = [this] { QTimer::singleShot(0, this, [this] { emit ClassicRequested(); }); };
  host.test_controller = [this] {
    QTimer::singleShot(0, this, [this] {
      m_test_port = 0;
      m_test_start_since = -1;
      m_mode_before_players = m_mode;
      BeginTransition(0);
      m_mode = Mode::PadTest;
    });
  };
  host.device_diagnostic = [this] {
    QTimer::singleShot(0, this, [this] {
      m_test_port = 0;
      m_test_start_since = -1;
      m_mode_before_players = m_mode;
      BeginTransition(0);
      m_mode = Mode::DeviceDiag;
    });
  };
  host.notify = [this](const QString& text) { Toast(text); };
  host.interface_changed = [this] { ApplyPreferences(); };
  host.refresh_library = [this] {
    m_cover_tried.clear();
    emit RefreshRequested();
    Toast(tr("Bibliothèque en cours de rafraîchissement…"));
  };
  host.choose_rom_directory = [this] {
    QTimer::singleShot(0, this, [this] { emit ChooseRomDirectoryRequested(); });
  };
  host.remap = [this](int port) { QTimer::singleShot(0, this, [this, port] { OpenRemap(port); }); };
  host.in_game = [] { return (CoreIsEmulationRunning() || CoreIsEmulationPaused()); };
  host.apply_config = [this] { emit ConfigChanged(); };
  host.set_shader = [this](const QString& path) { emit ShaderRequested(path); };
  host.quit = [this] { QTimer::singleShot(0, this, [this] { emit QuitRequested(); }); };
  m_settings = BuildBigPictureSettings(host);
  m_quick_settings = BuildBigPictureQuickSettings(host);

  m_notifier = new NotifierWidget([this](QPainter& p) {
    const qreal a = std::min<qreal>(1, std::min(m_notify_t / 0.3, (3.0 - m_notify_t) / 0.25));
    const QRectF r = QRectF(m_notifier->rect()).adjusted(8, 8, -8, -8);
    p.setOpacity(std::clamp<qreal>(a, 0, 1));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(SURFACE.red(), SURFACE.green(), SURFACE.blue(), 235));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setBrush(ACCENT);
    p.drawEllipse(QPointF(r.left() + r.height() / 2, r.center().y()), 7, 7);
    QFont font(m_text_family);
    font.setPixelSize(int(r.height() * 0.34));
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    p.setPen(TEXT_MAIN);
    p.drawText(r.adjusted(r.height(), 0, -20, 0), Qt::AlignVCenter, m_notify_text);
  });

  m_clock.start();

  m_poll_timer = new QTimer(this);
  m_poll_timer->setInterval(POLL_INTERVAL_MS);
  connect(m_poll_timer, &QTimer::timeout, this, &BigPictureWindow::PollController);

  m_game_timer = new QTimer(this);
  m_game_timer->setInterval(30);
  connect(m_game_timer, &QTimer::timeout, this, &BigPictureWindow::PollInGame);

  m_anim_timer = new QTimer(this);
  m_anim_timer->setInterval(16);
  m_anim_timer->setTimerType(Qt::PreciseTimer);
  connect(m_anim_timer, &QTimer::timeout, this, &BigPictureWindow::Tick);

  m_rebuild_timer = new QTimer(this);
  m_rebuild_timer->setSingleShot(true);
  m_rebuild_timer->setInterval(150);
  connect(m_rebuild_timer, &QTimer::timeout, this, &BigPictureWindow::RebuildList);

  ApplyPreferences();
  RebuildList();
}

BigPictureWindow::~BigPictureWindow()
{
  FlushPlayTime();
  delete m_notifier;
}

void BigPictureWindow::closeEvent(QCloseEvent* event)
{
  // Alt+F4 on the controller mode closes mGBA entirely
  if (m_active)
  {
    event->ignore();
    QTimer::singleShot(0, this, [this] { emit QuitRequested(); });
    return;
  }
  QWidget::closeEvent(event);
}

void BigPictureWindow::ApplyTheme()
{
  const Palette pal = PaletteFor(Prefs::GetTheme());
  BG = pal.bg;
  SURFACE = pal.surface;
  SURFACE_DEEP = pal.deep;
  RAISED = pal.raised;
  LINE = pal.line;
  TEXT_MAIN = pal.text;
  TEXT_SOFT = pal.soft;
  TEXT_DIM = pal.dim;
  ACCENT = pal.accent;
  ACCENT_SOFT = pal.accent_soft;
  if (Prefs::GetTheme() == Prefs::Theme::GameColor && m_ambient.isValid())
  {
    // Accent follows the selected game's cover colour.
    ACCENT = m_ambient;
    ACCENT_SOFT = m_ambient.lighter(150);
  }
}

void BigPictureWindow::ApplyPreferences()
{
  m_view = Prefs::GetView();
  m_effect = Prefs::GetEffect();
  m_transition = Prefs::GetTransition();
  m_swap_menu_buttons = Prefs::SwapMenuButtons();
  ApplyTheme();
  m_audio->SetVolumes(Prefs::MusicEnabled() ? Prefs::MusicVolume() / 100.0f : 0.0f,
                      Prefs::SfxVolume() / 100.0f);
  ApplyTab();
  update();
}

void BigPictureWindow::Open()
{
  setCursor(Qt::BlankCursor);  // shown again as soon as the mouse moves
  m_resume_known.clear();
  m_resume_shot_path.clear();
  m_audio->EnsureStream();
  m_blank = false;
  m_active = true;
  m_game_timer->stop();
  // Ignore buttons that are still held (e.g. the one used to quit the game).
  m_prev_held = ~0u;
  m_last_tick = m_clock.elapsed();

  if (!m_intro_done && Prefs::IntroEnabled())
  {
    m_mode = Mode::Intro;
    m_intro_t = 0;
    QTimer::singleShot(250, this, [this] { m_audio->Play(Sound::Startup); });
  }
  else
  {
    m_intro_done = true;
    m_mode = Mode::Library;
    m_overlay_t = 0;
    m_trans_t = 1;
    m_audio->StartMusic();
  }

  if (const QScreen* scr = screen())
    setGeometry(scr->geometry());
  showFullScreen();
  raise();
  activateWindow();
  setFocus();
  m_poll_timer->start();
  m_anim_timer->start();
}

void BigPictureWindow::Suspend()
{
  m_poll_timer->stop();
  m_anim_timer->stop();
  m_audio->StopMusic();
  HideClean();
}

void BigPictureWindow::Close()
{
  m_active = false;
  m_game_timer->stop();
  Suspend();
}

void BigPictureWindow::FlushPlayTime()
{
  if (m_play_started < 0 || !m_running_entry.game)
    return;
  TimePlayed::Add(m_running_entry.game->GetGameID(),
                  std::chrono::milliseconds(m_clock.elapsed() - m_play_started));
  m_play_started = -1;
}

void BigPictureWindow::OnEmulationStarted()
{
  if (!m_active)
    return;
  m_play_started = m_clock.elapsed();
  if (!m_pending_state.isEmpty())
  {
    // Resume point: loaded once the game runs
    const QString state = m_pending_state;
    m_pending_state.clear();
    // Asked while the game is paused (the emulation thread reads the request at its next
    // frame), then the game goes on.
    QTimer::singleShot(400, this, [this, state] {
      if (!CoreIsEmulationRunning())
        return;
      CorePauseEmulation();
      QTimer::singleShot(120, this, [state] {
        if (!CoreIsEmulationPaused())
          return;
        CoreLoadSaveState(std::filesystem::path(state.toStdWString()));
        CoreResumeEmulation();
      });
    });
  }
  if (m_mode == Mode::Closing)
    return;
  if (m_mode == Mode::Launching)
  {
    // Reveal the game smoothly once its first images are there: the menu fades away
    // over the running game.
    m_home_was_down = true;
    QTimer::singleShot(900, this, [this] {
      if (m_mode == Mode::Launching && CoreIsEmulationRunning())
      {
        m_mode = Mode::FadingOut;
        m_fade_out = 0;
      }
    });
    return;
  }
  if (m_mode != Mode::InGame && m_mode != Mode::FadingOut)
  {
    m_mode = Mode::InGame;
    Suspend();
  }
  m_home_was_down = true;
  m_game_timer->start();
}

void BigPictureWindow::OnEmulationPaused(bool paused)
{
  if (!m_active)
    return;
  if (paused)
  {
    FlushPlayTime();
    return;
  }
  m_play_started = m_clock.elapsed();
  // (a late signal of an earlier resume must not close a pause menu opened since)
  if (m_mode == Mode::Pause && !CoreIsEmulationPaused())
  {
    // Resumed from elsewhere (hotkey): close the pause menu.
    m_mode = Mode::InGame;
    Suspend();
    m_home_was_down = true;
    m_game_timer->start();
  }
}

void BigPictureWindow::OnEmulationFinished()
{
  FlushPlayTime();
  m_pending_state.clear();
  if (!m_active)
    return;
  m_game_timer->stop();
  if (m_mode == Mode::InGame || m_mode == Mode::Pause || m_mode == Mode::Launching ||
      m_mode == Mode::FadingOut || m_mode == Mode::Closing)
  {
    m_pause_settings = false;
    QTimer::singleShot(0, this, [this] {
      if (m_active)
      {
        setWindowOpacity(1.0);
        Open();
        m_fade_in = 0;  // fade in from black: no flash of the desktop
      }
    });
  }
}

void BigPictureWindow::SetGames(std::vector<ManetteGame> games)
{
  m_games = std::move(games);
  m_cover_cache.clear();
  m_ambient_cache.clear();
  ScheduleRebuild();
}

void BigPictureWindow::ScheduleRebuild()
{
  m_rebuild_timer->start();
}

void BigPictureWindow::RebuildList()
{
  m_all.clear();
  for (const ManetteGame& g : m_games)
  {
    Entry entry;
    entry.game = std::make_shared<const ManetteGame>(g);
    entry.path = QString::fromStdString(g.file);
    entry.discs << entry.path;
    // Name from the No-Intro database; unknown ROMs: the file name
    entry.title = CleanTitle(QString::fromStdString(g.title));
    if (entry.title.isEmpty())
      entry.title = CleanTitle(QString::fromStdString(g.GetFileName()));
    if (entry.title.isEmpty())
      entry.title = QString::fromStdString(g.internal_title).trimmed();
    if (entry.title.isEmpty())
      entry.title = QString::fromStdString(g.GetFileName());
    m_all.push_back(std::move(entry));
  }
  std::sort(m_all.begin(), m_all.end(), [](const Entry& a, const Entry& b) {
    return QString::localeAwareCompare(a.title, b.title) < 0;
  });
  ApplyTab();
}

void BigPictureWindow::ApplyTab()
{
  QString selected_path;
  if (const Entry* sel = Selected())
    selected_path = sel->path;

  m_entries.clear();
  const QSettings& settings = ManetteQSettings();
  switch (m_tab)
  {
  case Tab::All:
    m_entries = m_all;
    break;
  case Tab::Favorites:
    for (const Entry& e : m_all)
    {
      if (m_favorites.contains(e.path))
        m_entries.push_back(e);
    }
    break;
  case Tab::Recent:
  {
    std::vector<std::pair<qint64, Entry>> recent;
    for (const Entry& e : m_all)
    {
      const qint64 when = settings.value(LastPlayedKey(e.path), 0).toLongLong();
      if (when > 0)
        recent.emplace_back(when, e);
    }
    std::sort(recent.begin(), recent.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    for (auto& [when, e] : recent)
      m_entries.push_back(std::move(e));
    break;
  }
  case Tab::Settings:
    break;
  }

  // Sorting (not the "Recent" tab, which is already by date)
  const int sort = settings.value(QStringLiteral("sort"), 0).toInt();
  if (m_tab != Tab::Recent && sort != 0)
  {
    static TimePlayed s_played;
    s_played.Reload();
    std::map<QString, qint64> key;
    for (const Entry& e : m_entries)
    {
      key[e.path] = sort == 1 ?
                        settings.value(LastPlayedKey(e.path), 0).toLongLong() :
                        std::chrono::duration_cast<std::chrono::seconds>(
                            s_played.GetTimePlayed(e.game->GetGameID()))
                            .count();
    }
    std::stable_sort(m_entries.begin(), m_entries.end(), [&key](const Entry& a, const Entry& b) {
      return key[a.path] > key[b.path];
    });
  }

  m_selected = 0;
  for (size_t i = 0; i < m_entries.size(); ++i)
  {
    if (m_entries[i].path == selected_path)
      m_selected = static_cast<int>(i);
  }
  m_focus.assign(m_entries.size(), 0.0);
  if (!m_focus.empty())
    m_focus[m_selected] = 1.0;
  m_scroll = std::max(0, m_selected - 2) * 344.0;
  m_list_scroll = std::max(0, m_selected - 3);
  m_hero_t = 0;
  update();
}

const BigPictureWindow::Entry* BigPictureWindow::Selected() const
{
  if (m_selected < 0 || m_selected >= static_cast<int>(m_entries.size()))
    return nullptr;
  return &m_entries[m_selected];
}

void BigPictureWindow::SetSelected(int index)
{
  const int count = static_cast<int>(m_entries.size());
  index = std::clamp(index, 0, std::max(0, count - 1));
  if (index == m_selected || count == 0)
    return;
  m_selected = index;
  m_hero_t = 0;
  m_audio->Play(Sound::Move);
}

void BigPictureWindow::Toast(const QString& text)
{
  m_toast = text;
  m_toast_t = 2.6;
}

void BigPictureWindow::SetMode(Mode mode)
{
  if (mode == Mode::Menu || mode == Mode::ConfirmQuit || mode == Mode::Pause)
    m_overlay_t = 0;
  m_mode = mode;
}

// ================================================================== input

void BigPictureWindow::PollController()
{
  if (!m_active || !isVisible() || !isActiveWindow())
    return;
  if (m_mode == Mode::InGame || m_mode == Mode::Launching || m_mode == Mode::FadingOut ||
      m_mode == Mode::Closing)
    return;
  if (m_mode == Mode::Remap && m_remap_wait != 0)
  {
    PollRemap();
    return;
  }
  using namespace ManettePad;
  const Status pad = Read();
  if (m_mode == Mode::PadTest || m_mode == Mode::DeviceDiag)
  {
    // Every button is being tested: hold START for one second to leave.
    const qint64 t = m_clock.elapsed();
    if (pad.buttons & BTN_START)
    {
      if (m_test_start_since < 0)
        m_test_start_since = t;
      else if (t - m_test_start_since > 1000)
      {
        m_test_start_since = -1;
        m_audio->Play(Sound::Back);
        BeginTransition(-1);
        m_mode = m_mode_before_players;
        m_prev_held = ~0u;
      }
    }
    else
    {
      m_test_start_since = -1;
    }
    return;
  }

  constexpr float STICK = 0.5f;
  u32 held = 0;
  if ((pad.buttons & BTN_UP) || pad.y > STICK)
    held |= Bit(int(Action::Up));
  if ((pad.buttons & BTN_DOWN) || pad.y < -STICK)
    held |= Bit(int(Action::Down));
  if ((pad.buttons & BTN_LEFT) || pad.x < -STICK)
    held |= Bit(int(Action::Left));
  if ((pad.buttons & BTN_RIGHT) || pad.x > STICK)
    held |= Bit(int(Action::Right));
  if (pad.buttons & BTN_A)
    held |= Bit(int(Action::Accept));
  if (pad.buttons & BTN_B)
    held |= Bit(int(Action::Back));
  if (pad.buttons & BTN_START)
    held |= Bit(int(Action::Menu));
  if (pad.buttons & BTN_BACK)
    held |= Bit(int(Action::NewGame));
  if (pad.buttons & BTN_L)
    held |= Bit(int(Action::PageUp));
  if (pad.buttons & BTN_R)
    held |= Bit(int(Action::PageDown));
  if (pad.buttons & BTN_Y)
    held |= Bit(int(Action::Favorite));
  if (pad.buttons & BTN_X)
    held |= Bit(int(Action::Options));
  if (pad.buttons & BTN_Z)
    held |= Bit(int(Action::Sort));

  // Option: A/B and X/Y swapped in the menus only (never in a game)
  if (m_swap_menu_buttons)
  {
    const auto swap = [&held](Action p, Action q) {
      const bool hp = held & Bit(int(p)), hq = held & Bit(int(q));
      held &= ~(Bit(int(p)) | Bit(int(q)));
      if (hp)
        held |= Bit(int(q));
      if (hq)
        held |= Bit(int(p));
    };
    swap(Action::Accept, Action::Back);
    swap(Action::Options, Action::Favorite);
  }

  const qint64 now = m_clock.elapsed();

  // Right stick in the library: jump by letter (or by 10 games when not sorted by name).
  if (m_mode == Mode::Library && m_tab != Tab::Settings && !m_entries.empty())
  {
    const bool list = m_view == Prefs::View::List;
    const float v = list ? -pad.cy : pad.cx;  // list: down = forward; covers: right = forward
    const int dir = v > STICK ? 1 : v < -STICK ? -1 : 0;
    if (dir != 0 && (m_jump_dir != dir || now - m_jump_last > 260))
    {
      m_jump_dir = dir;
      m_jump_last = now;
      JumpLetter(dir);
    }
    else if (dir == 0)
    {
      m_jump_dir = 0;
    }
  }

  for (int a = 0; a < int(Action::Count); ++a)
  {
    const bool is_held = held & Bit(a);
    const bool was_held = m_prev_held & Bit(a);
    if (is_held && !was_held)
    {
      m_held_since[a] = m_last_repeat[a] = now;
      Press(static_cast<Action>(a));
    }
    else if (is_held && was_held && a <= int(Action::Right))
    {
      // Held longer, it speeds up: 85 ms, then 40 ms after 1.2 s, 20 ms after 2.5 s
      const qint64 held_for = now - m_held_since[a];
      const qint64 rate = held_for > 2500 ? 20 : held_for > 1200 ? 40 : REPEAT_RATE_MS;
      if (held_for > REPEAT_DELAY_MS && now - m_last_repeat[a] > rate)
      {
        m_last_repeat[a] = now;
        Press(static_cast<Action>(a));
      }
    }
  }
  m_prev_held = held;
}

// While a game runs: the chosen button (Guide, Select, L3 + R3 or START + Z) opens the menu.
void BigPictureWindow::PollInGame()
{
  if (!m_active || m_mode != Mode::InGame)
    return;
  if (!CoreIsEmulationRunning() || CoreIsEmulationPaused())
    return;
  using namespace ManettePad;
  const Status pad = Read();
  const int choice = Prefs::MenuButton();
  bool open = false;
  if (choice == 0 || choice == 1)
    open |= (pad.buttons & BTN_GUIDE) != 0;
  // Select is a button of the console: never alone in automatic mode. SteamOS keeps Guide
  // for its own menu: both sticks pressed, or START + SELECT, work everywhere.
  if (choice == 2)
    open |= (pad.buttons & BTN_BACK) != 0;
  if (choice == 0 || choice == 3)
    open |= (pad.buttons & BTN_L3) && (pad.buttons & BTN_R3);
  if (choice == 0 || choice == 4)
    open |= (pad.buttons & BTN_START) && (pad.buttons & BTN_BACK);
  if (open && !m_home_was_down)
    OpenPause();
  m_home_was_down = open;
}

bool BigPictureWindow::PauseFromHotkey()
{
  if (!m_active || m_mode != Mode::InGame || !CoreIsEmulationRunning())
    return false;
  OpenPause();
  return true;
}

bool BigPictureWindow::QuitFromHotkey()
{
  if (!m_active || m_mode != Mode::InGame || !CoreIsEmulationRunning())
    return false;
  // Same path as "Quitter le jeu": a picture and a resume point first, then the fade out.
  OpenPause();
  QTimer::singleShot(450, this, [this] {
    if (m_mode == Mode::Pause)
      QuitGame();
  });
  return true;
}

void BigPictureWindow::QuitGame()
{
  m_resume_wait_path.clear();
  m_audio->Play(Sound::Back);
  // Fade to black over the paused game, then stop: the menu comes back from black.
  // (set first: saving the resume point un-pauses the game, which must not close the menu)
  m_mode = Mode::Closing;
  m_close_t = 0;
  m_stop_sent = false;
  SaveResume();
}

void BigPictureWindow::keyPressEvent(QKeyEvent* event)
{
  if (m_mode == Mode::DeviceDiag && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right))
  {
    m_diag_index += event->key() == Qt::Key_Right ? 1 : -1;
    update();
    return;
  }
  if (m_mode == Mode::Remap && m_remap_wait != 0)
  {
    if (event->key() == Qt::Key_Escape && !event->isAutoRepeat())
    {
      m_remap_wait = 0;
      m_prev_held = ~0u;
      m_audio->Play(Sound::Cancel);
    }
    return;
  }
  if (m_mode == Mode::PadTest || m_mode == Mode::DeviceDiag)
  {
    if (event->key() == Qt::Key_Escape && !event->isAutoRepeat())
    {
      BeginTransition(-1);
      m_mode = m_mode_before_players;
    }
    return;
  }
  const bool repeat = event->isAutoRepeat();
  const auto once = [&](Action a) {
    if (!repeat)
      Press(a);
  };
  switch (event->key())
  {
  case Qt::Key_Up:
    Press(Action::Up);
    break;
  case Qt::Key_Down:
    Press(Action::Down);
    break;
  case Qt::Key_Left:
    Press(Action::Left);
    break;
  case Qt::Key_Right:
    Press(Action::Right);
    break;
  case Qt::Key_Return:
  case Qt::Key_Enter:
  case Qt::Key_Space:
    once(Action::Accept);
    break;
  case Qt::Key_Escape:
  case Qt::Key_Backspace:
    once(Action::Back);
    break;
  case Qt::Key_Tab:
  case Qt::Key_F1:
    once(Action::Menu);
    break;
  case Qt::Key_PageUp:
  case Qt::Key_Q:
    once(Action::PageUp);
    break;
  case Qt::Key_PageDown:
  case Qt::Key_E:
    once(Action::PageDown);
    break;
  case Qt::Key_F:
    once(Action::Favorite);
    break;
  case Qt::Key_N:
    once(Action::NewGame);
    break;
  case Qt::Key_S:
    once(Action::Sort);
    break;
  default:
    QWidget::keyPressEvent(event);
  }
}

void BigPictureWindow::Press(Action action)
{
  if (m_mode == Mode::Intro)
  {
    // Any button skips the intro.
    if (action == Action::Accept || action == Action::Back || action == Action::Menu)
      m_intro_t = std::max<qreal>(m_intro_t, 0.92);
    return;
  }
  HandleAction(action);
  update();
}

void BigPictureWindow::ToggleFavorite()
{
  const Entry* sel = Selected();
  if (!sel)
    return;
  const bool added = !m_favorites.contains(sel->path);
  if (added)
    m_favorites.insert(sel->path);
  else
    m_favorites.remove(sel->path);
  ManetteQSettings().setValue(QStringLiteral("favorites"),
                                    QStringList(m_favorites.begin(), m_favorites.end()));
  m_audio->Play(Sound::Toggle);
  Toast(added ? tr("Ajouté aux favoris") : tr("Retiré des favoris"));
  if (m_tab == Tab::Favorites)
    ApplyTab();
}

void BigPictureWindow::HandleAction(Action action)
{
  switch (m_mode)
  {
  case Mode::Library:
    if (m_tab == Tab::Settings)
      HandleSettings(action);
    else
      HandleLibrary(action);
    break;
  case Mode::Menu:
    HandleMenu(action);
    break;
  case Mode::GameSettings:
    HandleSettings(action);
    break;
  case Mode::Gallery:
    HandleGallery(action);
    break;
  case Mode::Stats:
    HandleStats(action);
    break;
  case Mode::Remap:
    HandleRemap(action);
    break;
  case Mode::Pause:
    if (m_pause_settings)
      HandleSettings(action);
    else
      HandlePause(action);
    break;
  case Mode::ConfirmQuit:
    if (action == Action::Accept)
    {
      m_audio->Play(Sound::Confirm);
      m_mode = Mode::Library;
      emit QuitRequested();
    }
    else if (action == Action::Back)
    {
      m_audio->Play(Sound::Cancel);
      BeginTransition(0);
      m_mode = Mode::Library;
    }
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleLibrary(Action action)
{
  const bool list = m_view == Prefs::View::List;
  switch (action)
  {
  case Action::Right:
  case Action::Left:
  {
    if (list)
      break;
    const int dir = action == Action::Right ? 1 : -1;
    if (m_hero_focus)
    {
      if (const Entry* sel = Selected())
      {
        const int n = static_cast<int>(HeroButtons(*sel).size());
        const int next = std::clamp(m_hero_button + dir, 0, n - 1);
        if (next != m_hero_button)
        {
          m_hero_button = next;
          m_audio->Play(Sound::Move);
        }
      }
      break;
    }
    SetSelected(m_selected + dir);
    break;
  }
  case Action::Down:
    if (!list)
    {
      // Back from the buttons to the covers
      if (m_hero_focus)
      {
        m_hero_focus = false;
        m_audio->Play(Sound::Move);
      }
      break;
    }
    SetSelected(m_selected + 1);
    break;
  case Action::Up:
    if (!list)
    {
      // Up: the game's buttons (Reprendre, Nouvelle partie, Réglages, Favori)
      if (!m_hero_focus && Selected())
      {
        m_hero_focus = true;
        m_hero_button = 0;
        m_audio->Play(Sound::Move);
      }
      break;
    }
    SetSelected(m_selected - 1);
    break;
  case Action::PageDown:
  case Action::PageUp:
  {
    const int dir = action == Action::PageDown ? 1 : -1;
    BeginTransition(dir);
    // "Récents" is no longer a tab: the sort has a "recent" order
    {
      constexpr Tab order[] = {Tab::All, Tab::Favorites, Tab::Settings};
      int pos = 0;
      for (int t = 0; t < 3; ++t)
      {
        if (order[t] == m_tab)
          pos = t;
      }
      m_tab = order[(pos + 3 + dir) % 3];
    }
    m_audio->Play(Sound::Page);
    m_settings_in_items = false;
    m_hero_focus = false;
    ApplyTab();
    break;
  }
  case Action::Accept:
    if (const Entry* sel = Selected())
    {
      if (m_hero_focus)
      {
        const auto buttons = HeroButtons(*sel);
        ActivateHero(buttons[std::clamp(m_hero_button, 0, int(buttons.size()) - 1)]);
      }
      else if (HasResume(*sel))
      {
        Launch(*sel, 0, true);
      }
      else
      {
        StartNewGame(*sel);
      }
    }
    else
    {
      m_audio->Play(Sound::Error);
    }
    break;
  case Action::Sort:
    CycleSort();
    break;
  case Action::Favorite:
    ToggleFavorite();
    break;
  case Action::Options:
    if (Selected())
      ActivateHero(HERO_SETTINGS);
    break;
  case Action::NewGame:
    if (const Entry* sel = Selected(); sel && HasResume(*sel))
      ActivateHero(HERO_NEW);
    break;
  case Action::Back:
    m_audio->Play(Sound::Back);
    SetMode(Mode::ConfirmQuit);
    break;
  case Action::Menu:
    m_audio->Play(Sound::MenuOpen);
    SetMode(Mode::Menu);
    m_menu_index = 0;
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleSettings(Action action)
{
  const int cats = static_cast<int>(Cats().size());
  m_settings_cat = std::clamp(m_settings_cat, 0, std::max(0, cats - 1));
  auto& items = Cats()[m_settings_cat].items;
  const int count = static_cast<int>(items.size());

  // L / R still switch tabs in the library.
  if ((action == Action::PageUp || action == Action::PageDown) && !m_pause_settings &&
      m_mode != Mode::GameSettings)
  {
    SaveBigPictureSettings();
    HandleLibrary(action);
    return;
  }

  // In the pause menu, L / R go from one category to the other, wherever the cursor is.
  if ((action == Action::PageUp || action == Action::PageDown) &&
      (m_pause_settings || m_mode == Mode::GameSettings) && cats > 1)
  {
    const int next = std::clamp(m_settings_cat + (action == Action::PageDown ? 1 : -1), 0,
                                cats - 1);
    if (next != m_settings_cat)
    {
      SaveBigPictureSettings();
      m_settings_cat = next;
      m_settings_item = 0;
      m_settings_scroll = 0;
      m_audio->Play(Sound::Move);
    }
    return;
  }

  if (!m_settings_in_items)
  {
    switch (action)
    {
    case Action::Down:
      if (m_settings_cat < cats - 1)
      {
        m_settings_cat++;
        m_settings_item = 0;
        m_settings_scroll = 0;
        m_audio->Play(Sound::Move);
      }
      break;
    case Action::Up:
      if (m_settings_cat > 0)
      {
        m_settings_cat--;
        m_settings_item = 0;
        m_settings_scroll = 0;
        m_audio->Play(Sound::Move);
      }
      break;
    case Action::Right:
    case Action::Accept:
      m_settings_in_items = true;
      m_settings_item = 0;
      m_audio->Play(Sound::Confirm);
      break;
    case Action::Back:
      SaveBigPictureSettings();
      m_audio->Play(Sound::Back);
      BeginTransition(-1);
      if (m_pause_settings)
      {
        m_pause_settings = false;
        m_quick = false;
      }
      else
      {
        m_tab = Tab::All;
        ApplyTab();
      }
      break;
    case Action::Menu:
      if (!m_pause_settings)
      {
        m_audio->Play(Sound::MenuOpen);
        SetMode(Mode::Menu);
        m_menu_index = 0;
      }
      break;
    default:
      break;
    }
    return;
  }

  BigPictureSettingItem& item = items[std::clamp(m_settings_item, 0, std::max(0, count - 1))];
  switch (action)
  {
  case Action::Down:
    if (m_settings_item < count - 1)
    {
      m_settings_item++;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::Up:
    if (m_settings_item > 0)
    {
      m_settings_item--;
      m_audio->Play(Sound::Move);
    }
    break;
  case Action::Left:
  case Action::Right:
    if (item.kind == BigPictureSettingItem::Kind::Action)
    {
      if (action == Action::Left)
      {
        m_settings_in_items = false;
        m_audio->Play(Sound::Back);
      }
      break;
    }
    item.change(action == Action::Right ? 1 : -1);
    m_audio->Play(Sound::Toggle);
    break;
  case Action::Accept:
    if (item.activate)
      item.activate();
    m_audio->Play(item.kind == BigPictureSettingItem::Kind::Action ? Sound::Confirm :
                                                                      Sound::Toggle);
    break;
  case Action::Back:
    m_audio->Play(Sound::Back);
    SaveBigPictureSettings();
    if (m_quick)
    {
      // quick settings: straight back to the pause menu
      m_pause_settings = false;
      m_quick = false;
      m_settings_in_items = false;
      break;
    }
    m_settings_in_items = false;
    // back to the list of categories (B once more closes the settings)
    break;
  case Action::Menu:
    if (m_quick)
    {
      SaveBigPictureSettings();
      m_audio->Play(Sound::Confirm);
      Resume();
    }
    break;
  case Action::Options:
    if (item.clear)
    {
      item.clear();
      m_audio->Play(Sound::Erase);
    }
    break;
  default:
    break;
  }
}

void BigPictureWindow::HandleMenu(Action action)
{
  constexpr int ITEMS = 7;
  switch (action)
  {
  case Action::Down:
    m_menu_index = (m_menu_index + 1) % ITEMS;
    m_audio->Play(Sound::Move);
    break;
  case Action::Up:
    m_menu_index = (m_menu_index + ITEMS - 1) % ITEMS;
    m_audio->Play(Sound::Move);
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    BeginTransition(0);
    m_mode = Mode::Library;
    break;
  case Action::Accept:
    m_audio->Play(Sound::Confirm);
    BeginTransition(0);
    m_mode = Mode::Library;
    switch (m_menu_index)
    {
    case 1:
      m_tab = Tab::Settings;
      m_settings_in_items = false;
      break;
    case 2:
      OpenGallery();
      break;
    case 3:
      OpenStats();
      break;
    case 4:
      OpenRemap(0);
      break;
    case 5:
      emit ClassicRequested();
      break;
    case 6:
      SetMode(Mode::ConfirmQuit);
      break;
    default:
      break;
    }
    break;
  default:
    break;
  }
}

// ================================================================== pause menu

std::vector<int> BigPictureWindow::PauseItems() const
{
  return {PAUSE_RESUME, PAUSE_SAVE,  PAUSE_LOAD,       PAUSE_QUICK,
          PAUSE_SETTINGS, PAUSE_RESET, PAUSE_SCREENSHOT, PAUSE_QUIT};
}

QString BigPictureWindow::PauseShotPath() const
{
  return ManetteDataDir(QStringLiteral("Pause")) + QStringLiteral("/pause.png");
}

QString BigPictureWindow::SlotThumbPath(int slot) const
{
  std::filesystem::path path;
  if (!CoreGetSaveStatePath(slot, path))
    return {};
  return QString::fromStdWString(path.wstring()) + QStringLiteral(".png");
}

void BigPictureWindow::LoadSlotThumbs()
{
  for (int s = 1; s <= SLOT_COUNT; ++s)
    m_slot_thumbs[s] = QPixmap(SlotThumbPath(s));
}

void BigPictureWindow::OpenPause()
{
  // The current image, for the save-state thumbnails, then pause.
  QFile::remove(PauseShotPath());
  CorePauseEmulation();
  {
    const QImage frame = CoreGetFrame();
    if (!frame.isNull())
      frame.save(PauseShotPath());
    m_pause_bg = QPixmap::fromImage(frame);
  }
  LoadSlotThumbs();
  m_mode = Mode::Pause;
  m_overlay_t = 0;
  m_pause_index = 0;
  m_pause_settings = false;
  m_prev_held = ~0u;
  m_last_tick = m_clock.elapsed();
  m_blank = false;
  showFullScreen();
  raise();
  activateWindow();
  setFocus();
  repaint();  // the menu at once, not at the next tick
  m_poll_timer->start();
  m_anim_timer->start();
  m_audio->Play(Sound::MenuOpen);
  emit PauseOpened();
  // stay in front of the game window
  for (int ms : {80, 300})
  {
    QTimer::singleShot(ms, this, [this] {
      if (m_mode == Mode::Pause && isVisible())
      {
        raise();
        activateWindow();
        ManetteWin::BringToFront(this);
      }
    });
  }
}

void BigPictureWindow::Resume()
{
  SaveBigPictureSettings();
  m_mode = Mode::InGame;
  m_pause_settings = false;
  m_poll_timer->stop();
  m_anim_timer->stop();
  m_home_was_down = true;
  HideClean();
  if (CoreIsEmulationPaused())
    CoreResumeEmulation();
  m_game_timer->start();
  emit ResumeRequested();
}

void BigPictureWindow::HandlePause(Action action)
{
  const std::vector<int> items = PauseItems();
  const int n = static_cast<int>(items.size());
  m_pause_index = std::clamp(m_pause_index, 0, n - 1);
  const int item = items[m_pause_index];

  switch (action)
  {
  case Action::Down:
    m_pause_index = (m_pause_index + 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Up:
    m_pause_index = (m_pause_index + n - 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Left:
  case Action::Right:
    if (item == PAUSE_SAVE || item == PAUSE_LOAD)
    {
      m_slot = (m_slot - 1 + (action == Action::Right ? 1 : -1) + SLOT_COUNT) % SLOT_COUNT + 1;
      m_audio->Play(Sound::Toggle);
    }
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    Resume();
    break;
  case Action::Accept:
    switch (item)
    {
    case PAUSE_RESUME:
      m_audio->Play(Sound::Confirm);
      Resume();
      break;
    case PAUSE_SAVE:
    {
      CoreSetSaveStateSlot(m_slot);
      CoreSaveState();
      const QString thumb = SlotThumbPath(m_slot);
      if (!thumb.isEmpty())
      {
        QFile::remove(thumb);
        QFile::copy(PauseShotPath(), thumb);
        m_slot_thumbs[m_slot] = QPixmap(thumb);
      }
      m_audio->Play(Sound::SaveState);
      Toast(tr("État sauvegardé dans l'emplacement %1").arg(m_slot));
      break;
    }
    case PAUSE_LOAD:
    {
      std::filesystem::path path;
      if (!CoreGetSaveStatePath(m_slot, path) || !std::filesystem::exists(path))
      {
        m_audio->Play(Sound::Error);
        Toast(tr("L'emplacement %1 est vide").arg(m_slot));
        break;
      }
      m_audio->Play(Sound::LoadState);
      CoreSetSaveStateSlot(m_slot);
      CoreLoadSaveState();
      if (CoreIsEmulationPaused())
        CoreResumeEmulation();
      QTimer::singleShot(250, this, [this] {
        if (m_mode == Mode::Pause)
          Resume();
      });
      break;
    }
    case PAUSE_SETTINGS:
      m_audio->Play(Sound::Confirm);
      BeginTransition(1);
      m_pause_settings = true;
      m_quick = false;
      m_settings_cat = 0;
      for (size_t i = 0; i < m_settings.size(); ++i)
      {
        if (m_settings[i].name == tr("Vidéo"))
          m_settings_cat = static_cast<int>(i);
      }
      m_settings_in_items = false;
      break;
    case PAUSE_RESET:
      m_audio->Play(Sound::Confirm);
      if (CoreIsEmulationPaused())
        CoreResumeEmulation();
      CoreResetEmulation();
      Resume();
      break;
    case PAUSE_SCREENSHOT:
    {
      // The picture taken when the menu opened, in mGBA's screenshot folder
      const QString name =
          (m_running_entry.title.isEmpty() ? QStringLiteral("Capture") : m_running_entry.title)
              .remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]"))) +
          QDateTime::currentDateTime().toString(QStringLiteral(" yyyy-MM-dd HH-mm-ss")) +
          QStringLiteral(".png");
      const QString out =
          QString::fromStdWString(CoreGetScreenshotDirectory().wstring()) + QStringLiteral("/") + name;
      if (QFile::copy(PauseShotPath(), out))
      {
        m_audio->Play(Sound::Confirm);
        Toast(tr("Capture d'écran enregistrée"));
      }
      else
      {
        m_audio->Play(Sound::Error);
        Toast(tr("Capture impossible"));
      }
      break;
    }
    case PAUSE_QUIT:
      QuitGame();
      break;
    case PAUSE_QUICK:
      m_audio->Play(Sound::Confirm);
      BeginTransition(1);
      m_pause_settings = true;
      m_quick = true;
      m_settings_cat = 0;
      m_settings_item = 0;
      m_settings_in_items = true;
      break;
    default:
      break;
    }
    break;
  default:
    break;
  }
}

// ================================================================== animation

void BigPictureWindow::BeginTransition(int direction)
{
  if (m_transition == Prefs::Transition::None || m_frame.isNull() || !isVisible())
    return;
  m_trans_from = m_frame;
  m_trans_dir = direction;
  m_trans_t = 0;
}

void BigPictureWindow::Tick()
{
  const qint64 now = m_clock.elapsed();
  const qreal dt = std::clamp((now - m_last_tick) / 1000.0, 0.0, 0.1);
  m_last_tick = now;
  m_time += dt;

  // Exponential smoothing, frame-rate independent.
  const auto approach = [dt](qreal& value, qreal target, qreal speed) {
    value += (target - value) * (1 - std::exp(-speed * dt));
    if (std::abs(target - value) < 0.0005)
      value = target;
  };

  if (m_mode == Mode::Intro)
  {
    m_intro_t += dt / (Prefs::GetIntroStyle() == Prefs::IntroStyle::Console ? 4.6 : 3.0);
    if (m_intro_t >= 1)
    {
      m_intro_done = true;
      m_mode = Mode::Library;
      m_trans_from = m_frame;
      m_trans_dir = 0;
      m_trans_t = m_frame.isNull() ? 1 : 0;
      m_audio->StartMusic();
    }
  }

  if (m_mode == Mode::FadingOut)
  {
    m_fade_out = std::min<qreal>(1, m_fade_out + dt / 0.45);
    setWindowOpacity(1.0 - EaseInOut(m_fade_out));
    if (m_fade_out >= 1)
    {
      m_mode = Mode::InGame;
      Suspend();
      setWindowOpacity(1.0);
      m_game_timer->start();
      emit ResumeRequested();
      return;
    }
  }
  if (m_fade_in < 1)
    m_fade_in = std::min<qreal>(1, m_fade_in + dt / 0.6);
  if (m_mode == Mode::Closing)
  {
    m_close_t = std::min<qreal>(1, m_close_t + dt / 0.9);
    bool state_ready = true;
    if (!m_resume_wait_path.isEmpty())
    {
      const QFileInfo info(m_resume_wait_path);
      const qint64 size = info.exists() ? info.size() : -1;
      if (size != m_resume_wait_size)
      {
        m_resume_wait_size = size;
        m_resume_wait_changed = m_clock.elapsed();
      }
      state_ready = (size > 0 && m_clock.elapsed() - m_resume_wait_changed > 300) ||
                    m_clock.elapsed() - m_resume_wait_since > 5000;
      if (state_ready)
        m_resume_wait_path.clear();
    }
    if (m_close_t >= 1 && state_ready && !m_stop_sent)
    {
      m_stop_sent = true;
      emit StopRequested();
      // Never stay on a black screen: if the game does not stop, ask again, then come back
      // to the library anyway.
      QTimer::singleShot(4000, this, [this] {
        if (m_mode == Mode::Closing && (CoreIsEmulationRunning() || CoreIsEmulationPaused()))
          emit StopRequested();
      });
      QTimer::singleShot(8000, this, [this] {
        if (m_mode != Mode::Closing)
          return;
        if ((CoreIsEmulationRunning() || CoreIsEmulationPaused()))
          emit StopRequested();
        else
          OnEmulationFinished();
      });
    }
  }
  if (Prefs::GetTheme() == Prefs::Theme::GameColor && m_ambient.isValid())
  {
    ACCENT = m_ambient;
    ACCENT_SOFT = m_ambient.lighter(150);
  }

  for (size_t i = 0; i < m_focus.size(); ++i)
    approach(m_focus[i], static_cast<int>(i) == m_selected ? 1.0 : 0.0, 14);
  approach(m_scroll, std::max(0, m_selected - 2) * 344.0, 10);
  approach(m_list_scroll, std::max(0, m_selected - 3), 10);
  m_hero_t = std::min<qreal>(1, m_hero_t + dt / 0.35);
  m_overlay_t = std::min<qreal>(1, m_overlay_t + dt / 0.28);
  if (m_trans_t < 1)
    m_trans_t = std::min<qreal>(1, m_trans_t + dt / 0.38);
  if (m_toast_t > 0)
    m_toast_t = std::max<qreal>(0, m_toast_t - dt);

  if (m_settings_in_items || m_pause_settings || m_tab == Tab::Settings)
    approach(m_settings_scroll, std::max(0, m_settings_item - 5), 12);

  // Ambient glow follows the selected game's cover colour.
  QColor target = SURFACE;
  if (const Entry* sel = Selected(); sel && m_tab != Tab::Settings)
    target = AmbientFor(*sel);
  if (!m_ambient.isValid())
    m_ambient = target;
  const qreal k = 1 - std::exp(-4 * dt);
  m_ambient = QColor::fromRgbF(
      static_cast<float>(m_ambient.redF() + (target.redF() - m_ambient.redF()) * k),
      static_cast<float>(m_ambient.greenF() + (target.greenF() - m_ambient.greenF()) * k),
      static_cast<float>(m_ambient.blueF() + (target.blueF() - m_ambient.blueF()) * k));

  update();
}

// ================================================================== assets

// Part of a picture that fills a frame of another shape without stretching it (centred crop)
static QRectF CropToFill(const QRectF& source, const QRectF& target)
{
  if (source.isEmpty() || target.isEmpty())
    return source;
  const qreal want = target.width() / target.height();
  const qreal have = source.width() / source.height();
  if (have > want)
  {
    const qreal w = source.height() * want;
    return QRectF(source.left() + (source.width() - w) / 2, source.top(), w, source.height());
  }
  const qreal h = source.width() / want;
  return QRectF(source.left(), source.top() + (source.height() - h) / 2, source.width(), h);
}

QString BigPictureWindow::CoverFile(const Entry& entry) const
{
  const ManetteGame& g = *entry.game;
  const QString downloaded = ManetteDataDir(QStringLiteral("Jaquettes")) + QStringLiteral("/") +
                             QString::fromStdString(g.GetGameID()) + QStringLiteral(".png");
  if (QFile::exists(downloaded))
    return downloaded;
  return {};
}

// Box art, at its own proportions (Western boxes are wider than Japanese ones), fitted in
// the slot. Null when it is not there (yet): it is downloaded in the background.
QPixmap BigPictureWindow::BoxArtFor(const Entry& entry, const QSize& slot)
{
  const QString key = QStringLiteral("box:") + entry.path +
                      QStringLiteral("@%1x%2").arg(slot.width()).arg(slot.height());
  const auto it = m_cover_cache.constFind(key);
  if (it != m_cover_cache.constEnd())
    return *it;
  const QString file = CoverFile(entry);
  if (file.isEmpty())
  {
    DownloadCover(entry);
    return {};
  }
  QImage image(file);
  if (image.isNull())
    return {};
  const qreal dpr = devicePixelRatioF();
  const QSize fit = (QSizeF(image.size()).scaled(QSizeF(slot), Qt::KeepAspectRatio) * dpr).toSize();
  QPixmap pix = QPixmap::fromImage(image.scaled(fit, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
  pix.setDevicePixelRatio(dpr);
  m_cover_cache.insert(key, pix);
  return pix;
}

// Picture of a game for the small places (list, loading, statistics): its box art if chosen,
// otherwise its cartridge with its label.
QPixmap BigPictureWindow::CoverFor(const Entry& entry, const QSize& size)
{
  const qreal dpr = devicePixelRatioF();
  QPixmap pix((QSizeF(size) * dpr).toSize());
  pix.setDevicePixelRatio(dpr);
  pix.fill(Qt::transparent);
  const QRectF slot(QPointF(0, 0), QSizeF(size));
  QPainter p(&pix);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  if (BigPicturePrefs::ShowBoxArt())
  {
    const QPixmap box = BoxArtFor(entry, size);
    if (!box.isNull())
    {
      QRectF r(QPointF(0, 0), QSizeF(box.size()) / box.devicePixelRatio());
      r.moveCenter(slot.center());
      p.drawPixmap(r, box, QRectF(box.rect()));
      return pix;
    }
  }
  QRectF cart = CartridgeRect(*entry.game, slot.adjusted(size.width() * 0.04, size.height() * 0.04,
                                                         -size.width() * 0.04, -size.height() * 0.04));
  cart.moveCenter(slot.center());
  const QPixmap c = CartridgeFor(entry, cart.size().toSize());
  p.drawPixmap(cart, c, QRectF(c.rect()));
  return pix;
}

namespace
{
// libretro-thumbnails file names: lower case letters and digits only, for matching
QString MatchKey(QString s)
{
  s = s.toLower();
  s.replace(QStringLiteral("&"), QStringLiteral("and"));
  s.remove(QRegularExpression(QStringLiteral("[^a-z0-9]")));
  return s;
}

// "Golden Sun (Europe) (En,Fr,De)" -> key of the title, preferred region (French first)
std::pair<QString, QString> TitleAndRegion(const QString& good_name)
{
  QString region;
  const QString lower = good_name.toLower();
  if (lower.contains(QStringLiteral("(france")) || lower.contains(QStringLiteral("europe")) ||
      lower.contains(QStringLiteral(" fr")))
    region = lower.contains(QStringLiteral("(france")) ? QStringLiteral("france") :
                                                          QStringLiteral("europe");
  else if (lower.contains(QStringLiteral("usa")))
    region = QStringLiteral("usa");
  else if (lower.contains(QStringLiteral("japan")))
    region = QStringLiteral("japan");
  QString title = good_name;
  title.remove(QRegularExpression(QStringLiteral("\\s*[\\(\\[][^\\)\\]]*[\\)\\]]")));
  return {MatchKey(title), region};
}

QHash<QString, QStringList> s_thumb_names;  // per "repository/kind": every picture
QSet<QString> s_thumb_list_loading;
QNetworkAccessManager* s_netman = nullptr;

QString ThumbRepo(const ManetteGame& g)
{
  if (g.platform == mPLATFORM_GB)
    return g.color ? QStringLiteral("Nintendo_-_Game_Boy_Color") :
                     QStringLiteral("Nintendo_-_Game_Boy");
  return QStringLiteral("Nintendo_-_Game_Boy_Advance");
}
}  // namespace

// Box art (list view) or logo (drawn on the generated labels) from libretro-thumbnails.
// The cartridges never show box art.
void BigPictureWindow::DownloadCover(const Entry& entry)
{
  DownloadThumb(entry, QStringLiteral("Named_Boxarts"), QStringLiteral("Jaquettes"));
}

void BigPictureWindow::DownloadThumb(const Entry& entry, const QString& kind, const QString& folder)
{
  if (!ManetteQSettings().value(QStringLiteral("download_covers"), true).toBool())
    return;
  const QString id = QString::fromStdString(entry.game->GetGameID());
  const QString tried = kind + QLatin1Char('/') + id;
  if (id.isEmpty() || m_cover_tried.contains(tried))
    return;
  if (!s_netman)
    s_netman = new QNetworkAccessManager(qApp);

  const QString repo = ThumbRepo(*entry.game);
  const QString list_key = repo + QLatin1Char('/') + kind;
  const QString list_file = ManetteDataDir(QStringLiteral("Jaquettes")) + QStringLiteral("/liste-") +
                            repo + QLatin1Char('-') + kind + QStringLiteral(".txt");
  QStringList& names_ref = s_thumb_names[list_key];
  if (names_ref.isEmpty())
  {
    QFile f(list_file);
    if (f.open(QIODevice::ReadOnly) &&
        QFileInfo(f).lastModified().daysTo(QDateTime::currentDateTime()) < 30)
    {
      names_ref = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    }
  }
  if (names_ref.isEmpty())
  {
    if (s_thumb_list_loading.contains(repo))
      return;
    s_thumb_list_loading.insert(repo);
    QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/libretro-thumbnails/") + repo +
                             QStringLiteral("/git/trees/master?recursive=1")));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mGBA-Manette"));
    QNetworkReply* reply = s_netman->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, repo] {
      reply->deleteLater();
      s_thumb_list_loading.remove(repo);
      const QString data = QString::fromUtf8(reply->readAll());
      bool any = false;
      for (const QString& k : {QStringLiteral("Named_Boxarts"), QStringLiteral("Named_Logos")})
      {
        const QRegularExpression re(QStringLiteral("\"path\":\"") + k +
                                    QStringLiteral("/([^\"]+)\\.png\""));
        QStringList names;
        for (auto it = re.globalMatch(data); it.hasNext();)
          names << it.next().captured(1);
        if (names.isEmpty())
          continue;
        any = true;
        s_thumb_names[repo + QLatin1Char('/') + k] = names;
        QFile f(ManetteDataDir(QStringLiteral("Jaquettes")) + QStringLiteral("/liste-") + repo +
                QLatin1Char('-') + k + QStringLiteral(".txt"));
        if (f.open(QIODevice::WriteOnly))
          f.write(names.join(QLatin1Char('\n')).toUtf8());
      }
      if (!any)
        return;
      m_cover_tried.clear();
      m_cover_cache.clear();
      update();
    });
    return;
  }
  m_cover_tried.insert(tried, true);

  // Best match: same title, then the region of the ROM
  const QString full = QString::fromStdString(entry.game->title);
  const auto [key, region] = TitleAndRegion(full.isEmpty() ? entry.title : full);
  const QString alt = MatchKey(entry.title);
  QString best;
  int best_score = 0;
  for (const QString& name : names_ref)
  {
    if (name == full)
    {
      best = name;
      break;
    }
    const auto [nkey, nregion_unused] = TitleAndRegion(name);
    (void)nregion_unused;
    int score = 0;
    if (nkey == key || nkey == alt)
      score = 10;
    else
      continue;
    const QString lower = name.toLower();
    if (!region.isEmpty() && lower.contains(region))
      score += 5;
    if (lower.contains(QStringLiteral("(beta")) || lower.contains(QStringLiteral("(proto")) ||
        lower.contains(QStringLiteral("(demo")))
      score -= 4;
    if (score > best_score)
    {
      best_score = score;
      best = name;
    }
  }
  if (best.isEmpty())
    return;
  QString file_name = best;
  // libretro replaces &*/:`<>?\| by _
  file_name.replace(QRegularExpression(QStringLiteral("[&*/:`<>?\\\\|\"]")), QStringLiteral("_"));
  QNetworkRequest req(QUrl(QStringLiteral("https://raw.githubusercontent.com/libretro-thumbnails/") +
                           repo + QStringLiteral("/master/") + kind + QLatin1Char('/') +
                           QString::fromUtf8(QUrl::toPercentEncoding(file_name)) +
                           QStringLiteral(".png")));
  req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mGBA-Manette"));
  QNetworkReply* reply = s_netman->get(req);
  const QString out = ManetteDataDir(folder) + QStringLiteral("/") + id + QStringLiteral(".png");
  connect(reply, &QNetworkReply::finished, this, [this, reply, out] {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError)
      return;
    const QByteArray data = reply->readAll();
    QImage image;
    if (!image.loadFromData(data))
      return;
    image.save(out);
    m_cover_cache.clear();
    m_label_cache.clear();
    m_ambient_cache.clear();
    update();
  });
}


// ================================================================== cartridges and labels

namespace
{
bool IsGB(const ManetteGame& g)
{
  return g.platform == mPLATFORM_GB;
}
// Front of the cartridge: Game Boy Advance 57.5 x 35 mm, Game Boy 57 x 65 mm
qreal CartAspect(const ManetteGame& g)
{
  return IsGB(g) ? 57.0 / 65.0 : 1000.0 / 574.0;  // GBA: the picture of the cartridge
}
// Label: part of the front, and its own proportions
QRectF LabelArea(const ManetteGame& g, const QRectF& r)
{
  if (IsGB(g))
    return QRectF(r.left() + r.width() * 0.10, r.top() + r.height() * 0.30, r.width() * 0.80,
                  r.height() * 0.62);
  // where the label sits on the picture of the cartridge (Resource/Cartridges/gba_front.png)
  return QRectF(r.left() + r.width() * 0.134, r.top() + r.height() * (130.0 / 574.0),
                r.width() * 0.732, r.height() * (373.0 / 574.0));
}
QSize LabelSize(const ManetteGame& g)
{
  return IsGB(g) ? QSize(800, 680) : QSize(980, 500);
}
QColor TitleHue(const QString& title)
{
  const uint h = qHash(title);
  return QColor::fromHsv(int(h % 360), 150 + int((h >> 9) % 70), 150 + int((h >> 17) % 60));
}
}  // namespace

QRectF BigPictureWindow::CartridgeRect(const ManetteGame& g, const QRectF& slot) const
{
  const qreal aspect = CartAspect(g);
  qreal w = slot.width(), h = w / aspect;
  if (h > slot.height())
  {
    h = slot.height();
    w = h * aspect;
  }
  return QRectF(slot.center().x() - w / 2, slot.bottom() - h, w, h);
}

QPainterPath BigPictureWindow::CartridgePath(const ManetteGame& g, const QRectF& r) const
{
  QPainterPath p;
  const qreal rad = r.width() * 0.045;
  if (IsGB(g))
  {
    // the corner cut at the top right
    const qreal cut = r.width() * 0.12;
    p.moveTo(r.left() + rad, r.top());
    p.lineTo(r.right() - cut, r.top());
    p.lineTo(r.right(), r.top() + cut);
    p.lineTo(r.right(), r.bottom() - rad);
    p.quadTo(r.right(), r.bottom(), r.right() - rad, r.bottom());
    p.lineTo(r.left() + rad, r.bottom());
    p.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - rad);
    p.lineTo(r.left(), r.top() + rad);
    p.quadTo(r.left(), r.top(), r.left() + rad, r.top());
    return p;
  }
  // GBA: the outline of the picture
  p.addRoundedRect(r, r.width() * 0.035, r.width() * 0.035);
  return p;
}

// A real label from Manette/Etiquettes: by No-Intro name, title, file name, code or CRC
QString BigPictureWindow::LabelFile(const Entry& entry) const
{
  const ManetteGame& g = *entry.game;
  const QString dir = ManetteDataDir(QStringLiteral("Etiquettes"));
  QStringList names = {QString::fromStdString(g.title), entry.title,
                       QFileInfo(QString::fromStdString(g.file)).completeBaseName(),
                       QString::fromStdString(g.internal_code), QString::fromStdString(g.GetGameID())};
  for (QString name : names)
  {
    if (name.isEmpty())
      continue;
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    for (const char* ext : {".png", ".jpg", ".jpeg", ".webp"})
    {
      const QString path = dir + QLatin1Char('/') + name + QString::fromLatin1(ext);
      if (QFile::exists(path))
        return path;
    }
  }
  return {};
}

// The label of the game: the real one, or one made from its logo and its name. Never box art.
QImage BigPictureWindow::LabelFor(const Entry& entry)
{
  const auto it = m_label_cache.constFind(entry.path);
  if (it != m_label_cache.constEnd())
    return *it;
  const ManetteGame& g = *entry.game;
  const QSize size = LabelSize(g);
  QImage label;
  const QString file = LabelFile(entry);
  if (!file.isEmpty() && label.load(file))
  {
    label = label.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // labels scanned sideways
    if ((label.width() < label.height()) != (size.width() < size.height()))
      label = label.transformed(QTransform().rotate(90));
    m_label_cache.insert(entry.path, label);
    return label;
  }

  label = QImage(size, QImage::Format_ARGB32_Premultiplied);
  QPainter p(&label);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  const QColor hue = TitleHue(entry.title);
  const QRectF all(QPointF(0, 0), QSizeF(size));
  QLinearGradient bg(all.topLeft(), all.bottomRight());
  bg.setColorAt(0, hue.lighter(118));
  bg.setColorAt(1, hue.darker(170));
  p.fillRect(all, bg);
  // soft diagonal light
  QLinearGradient sheen(all.topLeft(), all.bottomLeft());
  sheen.setColorAt(0, QColor(255, 255, 255, 50));
  sheen.setColorAt(0.5, QColor(255, 255, 255, 0));
  p.fillRect(all, sheen);

  // Game Boy: band at the top with the console and the code, like the printed labels.
  // Game Boy Advance: the console is moulded on the cartridge, the code sits bottom right.
  const qreal band = IsGB(g) ? size.height() * 0.12 : 0;
  if (!IsGB(g) && !g.internal_code.empty())
  {
    QFont code = Font(false, int(size.height() * 0.07), 600);
    p.setFont(code);
    p.setPen(QColor(255, 255, 255, 230));
    p.drawText(QRectF(0, 0, size.width() - size.height() * 0.06, size.height() - size.height() * 0.04),
               Qt::AlignRight | Qt::AlignBottom, QString::fromStdString(g.internal_code));
  }
  if (band > 0)
    p.fillRect(QRectF(0, 0, size.width(), band), QColor(16, 16, 22, 215));
  QFont small = Font(true, std::max(1, int(band * 0.5)), 700);
  small.setLetterSpacing(QFont::AbsoluteSpacing, band * 0.06);
  p.setFont(small);
  p.setPen(QColor(240, 240, 246));
  if (band > 0)
    p.drawText(QRectF(band * 0.5, 0, size.width() - band, band), Qt::AlignVCenter | Qt::AlignLeft,
               PlatformName(g).toUpper());
  if (band > 0 && !g.internal_code.empty())
  {
    p.setFont(Font(false, int(band * 0.42), 600));
    p.setPen(QColor(200, 200, 210));
    p.drawText(QRectF(band * 0.5, 0, size.width() - band, band), Qt::AlignVCenter | Qt::AlignRight,
               QString::fromStdString(g.internal_code));
  }

  const QRectF art(size.width() * 0.07, band + size.height() * 0.06, size.width() * 0.86,
                   size.height() - band - size.height() * (IsGB(g) ? 0.12 : 0.2));
  QImage logo(ManetteDataDir(QStringLiteral("Logos")) + QLatin1Char('/') +
              QString::fromStdString(g.GetGameID()) + QStringLiteral(".png"));
  if (logo.isNull())
    DownloadThumb(entry, QStringLiteral("Named_Logos"), QStringLiteral("Logos"));
  if (!logo.isNull())
  {
    const QSizeF ls = QSizeF(logo.size()).scaled(art.size(), Qt::KeepAspectRatio);
    const QRectF lr(art.center().x() - ls.width() / 2, art.center().y() - ls.height() / 2,
                    ls.width(), ls.height());
    // a little shadow behind the logo
    QImage shadow(logo.size(), QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    {
      QPainter sp(&shadow);
      sp.drawImage(0, 0, logo);
      sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
      sp.fillRect(shadow.rect(), QColor(0, 0, 0, 120));
    }
    p.drawImage(lr.translated(size.width() * 0.006, size.width() * 0.008), shadow);
    p.drawImage(lr, logo);
  }
  else
  {
    // the name of the game in big letters
    QString title = entry.title;
    int px = int(art.height() * 0.42);
    QFont f = Font(true, px, 800);
    for (; px > 20; px -= 4)
    {
      f = Font(true, px, 800);
      const QRectF need = QFontMetricsF(f).boundingRect(art, Qt::AlignCenter | Qt::TextWordWrap, title);
      if (need.width() <= art.width() && need.height() <= art.height())
        break;
    }
    p.setFont(f);
    p.setPen(QColor(0, 0, 0, 110));
    p.drawText(art.translated(px * 0.04, px * 0.06), Qt::AlignCenter | Qt::TextWordWrap, title);
    p.setPen(QColor(255, 255, 255));
    p.drawText(art, Qt::AlignCenter | Qt::TextWordWrap, title);
  }
  p.end();
  m_label_cache.insert(entry.path, label);
  return label;
}

// Front of the cartridge, flat (shelf, list, Game Boy games)
QPixmap BigPictureWindow::CartridgeFor(const Entry& entry, const QSize& slot)
{
  const ManetteGame& g = *entry.game;
  const QRectF r = CartridgeRect(g, QRectF(QPointF(0, 0), QSizeF(slot)));
  const QString key = QStringLiteral("cart:") + entry.path +
                      QStringLiteral("@%1x%2").arg(int(r.width())).arg(int(r.height()));
  const auto it = m_cover_cache.constFind(key);
  if (it != m_cover_cache.constEnd())
    return *it;
  const qreal dpr = devicePixelRatioF();
  QPixmap pix((r.size() * dpr).toSize());
  pix.setDevicePixelRatio(dpr);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  const QRectF body(0, 0, r.width(), r.height());
  if (!IsGB(g))
  {
    static const QImage front(QStringLiteral(":/Manette/Cartridges/gba_front.png"));
    p.drawImage(body, front);
    const QRectF label_r = LabelArea(g, body);
    QPainterPath lab;
    lab.addRoundedRect(label_r, r.width() * 0.012, r.width() * 0.012);
    p.save();
    p.setClipPath(lab);
    const QImage label = LabelFor(entry);
    p.drawImage(label_r, label, CropToFill(QRectF(label.rect()), label_r));
    QLinearGradient gloss(label_r.topLeft(), label_r.bottomRight());
    gloss.setColorAt(0, QColor(255, 255, 255, 40));
    gloss.setColorAt(0.45, QColor(255, 255, 255, 0));
    p.fillRect(label_r, gloss);
    p.restore();
    p.end();
    m_cover_cache.insert(key, pix);
    return pix;
  }
  const QPainterPath path = CartridgePath(g, body);
  // plastic: grey (GBA, Game Boy), black (Game Boy Color only games)
  const QColor plastic = IsGB(g) ? (g.color ? QColor(40, 40, 46) : QColor(152, 150, 156)) :
                                   QColor(84, 84, 92);
  QLinearGradient pg(body.topLeft(), body.bottomLeft());
  pg.setColorAt(0, plastic.lighter(128));
  pg.setColorAt(0.5, plastic);
  pg.setColorAt(1, plastic.darker(130));
  p.fillPath(path, pg);
  p.setPen(QPen(QColor(255, 255, 255, 40), std::max<qreal>(1, r.width() * 0.006)));
  p.drawPath(path);
  // grip lines at the top
  p.setPen(QPen(plastic.darker(140), std::max<qreal>(1, r.height() * 0.012)));
  const QRectF label_r = LabelArea(g, body);
  const int lines = IsGB(g) ? 5 : 4;
  for (int i = 0; i < lines; ++i)
  {
    const qreal y = body.top() + body.height() * (IsGB(g) ? 0.08 : 0.15) +
                    i * (label_r.top() - body.height() * (IsGB(g) ? 0.1 : 0.17)) / lines;
    p.drawLine(QPointF(label_r.left() + label_r.width() * 0.25, y),
               QPointF(label_r.right() - label_r.width() * 0.25, y));
  }
  // recess and label
  QPainterPath recess;
  recess.addRoundedRect(label_r.adjusted(-r.width() * 0.012, -r.width() * 0.012, r.width() * 0.012,
                                         r.width() * 0.012),
                        r.width() * 0.02, r.width() * 0.02);
  p.fillPath(recess, plastic.darker(150));
  QPainterPath lab;
  lab.addRoundedRect(label_r, r.width() * 0.014, r.width() * 0.014);
  p.save();
  p.setClipPath(lab);
  const QImage label = LabelFor(entry);
  p.drawImage(label_r, label, CropToFill(QRectF(label.rect()), label_r));
  // gloss
  QLinearGradient gloss(label_r.topLeft(), label_r.bottomRight());
  gloss.setColorAt(0, QColor(255, 255, 255, 46));
  gloss.setColorAt(0.45, QColor(255, 255, 255, 0));
  p.fillRect(label_r, gloss);
  p.restore();
  p.end();
  m_cover_cache.insert(key, pix);
  return pix;
}

// The selected game, big: the 3D cartridge turning slowly, or the flat one
void BigPictureWindow::DrawShowcase(QPainter& painter, const Entry& sel, const QRectF& area)
{
  if (area.width() < 80 || area.height() < 80)
    return;
  const qreal k = height() / 1080.0;
  const qreal fade = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(painter.opacity() * fade);
  // glow behind
  QRadialGradient glow(area.center(), std::max(area.width(), area.height()) * 0.55);
  QColor gc = m_ambient.isValid() ? m_ambient : ACCENT;
  gc.setAlphaF(0.28f);
  glow.setColorAt(0, gc);
  gc.setAlphaF(0.0f);
  glow.setColorAt(1, gc);
  painter.fillRect(area.adjusted(-80 * k, -60 * k, 80 * k, 60 * k), glow);

  if (BigPicturePrefs::ShowBoxArt())
  {
    const QRectF slot = area.adjusted(area.width() * 0.1, area.height() * 0.04, -area.width() * 0.1,
                                      -area.height() * 0.06);
    const QPixmap box = BoxArtFor(sel, slot.size().toSize());
    if (!box.isNull())
    {
      const QSizeF bs = QSizeF(box.size()) / box.devicePixelRatio();
      const qreal bob = std::sin(m_time * 1.1) * 5 * k;
      const QRectF br(slot.center().x() - bs.width() / 2, slot.center().y() - bs.height() / 2 + bob,
                      bs.width(), bs.height());
      painter.setPen(Qt::NoPen);
      painter.setBrush(QColor(0, 0, 0, 90));
      painter.drawRoundedRect(br.translated(10 * k, 14 * k), 10 * k, 10 * k);
      QPainterPath clip;
      clip.addRoundedRect(br, 8 * k, 8 * k);
      painter.setClipPath(clip);
      painter.drawPixmap(br, box, QRectF(box.rect()));
      painter.restore();
      return;
    }
  }
  const bool use3d = BigPicturePrefs::Cartridge3D() && !IsGB(*sel.game) && m_cartridge &&
                     m_cartridge->Available();
  if (use3d)
  {
    const QImage label = LabelFor(sel);
    m_cartridge->SetLabel(label, sel.path + QString::number(label.cacheKey()));
    const qreal dpr = devicePixelRatioF();
    const QSize px = (area.size() * dpr).toSize();
    // swings gently, comes in turning after a change of game
    const float intro = float(1.0 - EaseOut(m_hero_t));
    const float yaw = float(std::sin(m_time * 0.7) * 22.0) + intro * 70.0f;
    const float pitch = float(-8.0 + std::sin(m_time * 0.45) * 5.0);
    QImage img = m_cartridge->Render(px, yaw, pitch);
    if (!img.isNull())
    {
      img.setDevicePixelRatio(dpr);
      // shadow on the floor
      QRadialGradient sh(QPointF(area.center().x(), area.bottom() - 10 * k), area.width() * 0.32);
      sh.setColorAt(0, QColor(0, 0, 0, 120));
      sh.setColorAt(1, QColor(0, 0, 0, 0));
      painter.save();
      painter.translate(area.center().x(), area.bottom() - 10 * k);
      painter.scale(1.0, 0.16);
      painter.translate(-area.center().x(), -(area.bottom() - 10 * k));
      painter.fillRect(area, sh);
      painter.restore();
      painter.drawImage(area.topLeft(), img);
      painter.restore();
      return;
    }
  }
  // flat cartridge, floating
  const qreal bob = std::sin(m_time * 1.1) * 6 * k;
  const QRectF slot = area.adjusted(area.width() * 0.08, area.height() * 0.08, -area.width() * 0.08,
                                    -area.height() * 0.12);
  const QRectF cart = CartridgeRect(*sel.game, slot).translated(0, bob);
  const QPixmap pix = CartridgeFor(sel, slot.size().toSize());
  painter.drawPixmap(cart, pix, QRectF(pix.rect()));
  painter.restore();
}

QColor BigPictureWindow::AmbientFor(const Entry& entry)
{
  const auto it = m_ambient_cache.constFind(entry.path);
  if (it != m_ambient_cache.constEnd())
    return *it;

  QColor color(91, 200, 232);
  const QImage image = LabelFor(entry);
  if (!image.isNull())
  {
    const QImage px = image.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    color = px.pixelColor(0, 0);
    int h, s, v;
    color.getHsv(&h, &s, &v);
    color = QColor::fromHsv(std::max(h, 0), std::clamp(s + 40, 90, 230), std::clamp(v, 120, 220));
  }
  m_ambient_cache.insert(entry.path, color);
  return color;
}

QString BigPictureWindow::PlayInfo(const Entry& entry) const
{
  QStringList parts;
  const qint64 last =
      ManetteQSettings().value(LastPlayedKey(entry.path), 0).toLongLong();
  if (last > 0)
  {
    const QDate day = QDateTime::fromSecsSinceEpoch(last).date();
    const qint64 days = day.daysTo(QDate::currentDate());
    if (days == 0)
      parts << tr("Dernière partie aujourd'hui");
    else if (days == 1)
      parts << tr("Dernière partie hier");
    else
      parts << tr("Dernière partie il y a %1 jours").arg(days);
  }
  else
  {
    parts << tr("Jamais lancé");
  }

  static TimePlayed s_time_played;
  static qint64 s_reloaded = -1;
  const qint64 now = QDateTime::currentSecsSinceEpoch();
  if (now - s_reloaded > 5)
  {
    s_time_played.Reload();
    s_reloaded = now;
  }
  const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(
                           s_time_played.GetTimePlayed(entry.game->GetGameID()))
                           .count();
  if (minutes >= 60)
    parts << tr("%1 h %2 de jeu").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
  else if (minutes > 0)
    parts << tr("%1 min de jeu").arg(minutes);
  if (entry.discs.size() > 1)
    parts << tr("%1 disques").arg(entry.discs.size());
  return parts.join(QStringLiteral("  ·  "));
}

QString BigPictureWindow::ControllerName() const
{
  const std::string name = ManettePad::LastUsedName();
  return QString::fromStdString(name);
}

// ================================================================== drawing helpers

QFont BigPictureWindow::Font(bool display, int px, int weight) const
{
  QFont font(display ? m_display_family : m_text_family);
  font.setPixelSize(std::max(1, px));
  font.setWeight(static_cast<QFont::Weight>(weight));
  font.setHintingPreference(QFont::PreferNoHinting);
  return font;
}

void BigPictureWindow::DrawIcon(QPainter& painter, const QString& name, const QRectF& rect)
{
  DrawIconRaw(painter, name, rect);
}

void BigPictureWindow::DrawIconRaw(QPainter& painter, const QString& name, const QRectF& rect)
{
  ManetteGlyphs::Draw(painter, name, rect, GlyphStyle());
}

ManettePad::Style BigPictureWindow::GlyphStyle() const
{
  switch (BigPicturePrefs::GetGlyphs())
  {
  case BigPicturePrefs::Glyphs::Xbox:
    return ManettePad::Style::Xbox;
  case BigPicturePrefs::Glyphs::PlayStation:
    return ManettePad::Style::PlayStation;
  case BigPicturePrefs::Glyphs::Nintendo:
    return ManettePad::Style::Nintendo;
  default:
    return ManettePad::LastUsedStyle();
  }
}

void BigPictureWindow::DrawHints(QPainter& painter,
                                 const std::vector<std::pair<QString, QString>>& left,
                                 const std::vector<std::pair<QString, QString>>& right)
{
  const qreal k = height() / 1080.0;
  const QFont font = Font(false, int(20 * k), 400);
  painter.setFont(font);
  const QFontMetricsF fm(font);
  const qreal icon = 52 * k;
  const qreal y = height() - 38 * k - icon / 2;

  // A click on a hint does what its button does
  const auto hint_action = [](const QString& name) -> std::optional<Action> {
    if (name == QStringLiteral("A"))
      return Action::Accept;
    if (name == QStringLiteral("B"))
      return Action::Back;
    if (name == QStringLiteral("X"))
      return Action::Options;
    if (name == QStringLiteral("Y"))
      return Action::Favorite;
    if (name == QStringLiteral("Z"))
      return Action::Sort;
    if (name == QStringLiteral("Start-Pause"))
      return Action::Menu;
    if (name == QStringLiteral("Select"))
      return Action::NewGame;
    if (name == QStringLiteral("L"))
      return Action::PageUp;
    if (name == QStringLiteral("R"))
      return Action::PageDown;
    if (name.endsWith(QStringLiteral("-U")))
      return Action::Up;
    if (name.endsWith(QStringLiteral("-D")))
      return Action::Down;
    if (name.endsWith(QStringLiteral("-L")))
      return Action::Left;
    if (name.endsWith(QStringLiteral("-R")))
      return Action::Right;
    return std::nullopt;
  };
  const auto hint_hit = [&](const QString& name, const QRectF& r) {
    if (const auto a = hint_action(name))
      AddHit(r, [this, a] { HandleAction(*a); });
  };

  qreal x = 80 * k;
  for (const auto& [btn, label] : left)
  {
    const qreal x0 = x;
    DrawIcon(painter, btn, QRectF(x, y - icon / 2, icon, icon));
    x += icon + 12 * k;
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(x, y - icon / 2, 600 * k, icon), Qt::AlignVCenter, label);
    x += fm.horizontalAdvance(label);
    hint_hit(btn, QRectF(x0, y - icon / 2, x - x0, icon));
    x += 36 * k;
  }

  x = width() - 80 * k;
  for (auto it = right.rbegin(); it != right.rend(); ++it)
  {
    const qreal x1 = x;
    const qreal tw = fm.horizontalAdvance(it->second);
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(x - tw, y - icon / 2, tw + 2, icon), Qt::AlignVCenter, it->second);
    x -= tw + 10 * k + icon;
    DrawIcon(painter, it->first, QRectF(x, y - icon / 2, icon, icon));
    hint_hit(it->first, QRectF(x, y - icon / 2, x1 - x, icon));
    x -= 36 * k;
  }
}

qreal BigPictureWindow::DrawPillButton(QPainter& painter, qreal x, qreal y, const QString& icon,
                                       const QString& label, bool primary, qreal alpha,
                                       qreal forced_width)
{
  const qreal k = height() / 1080.0;
  const QFont font = Font(false, int((primary ? 24 : 22) * k), primary ? 600 : 500);
  const QFontMetricsF fm(font);
  const qreal icon_size = (primary ? 40 : 36) * k;
  const qreal h = 68 * k;
  const qreal w = forced_width > 0 ?
                      forced_width :
                      16 * k + icon_size + 14 * k + fm.horizontalAdvance(label) + 32 * k;
  const QRectF r(x, y, w, h);
  painter.save();
  painter.setOpacity(painter.opacity() * alpha);
  painter.setPen(Qt::NoPen);
  if (primary)
  {
    // soft glow under the main button
    QColor glow = ACCENT;
    for (int i = 3; i >= 1; --i)
    {
      glow.setAlphaF(0.07f);
      painter.setBrush(glow);
      painter.drawRoundedRect(r.adjusted(-i * 5 * k, -i * 4 * k + 6 * k, i * 5 * k, i * 6 * k),
                              (16 + i * 5) * k, (16 + i * 5) * k);
    }
  }
  painter.setBrush(primary ? ACCENT : RAISED);
  painter.drawRoundedRect(r, 16 * k, 16 * k);
  if (!icon.isEmpty())
    DrawIcon(painter, icon, QRectF(x + 16 * k, y + (h - icon_size) / 2, icon_size, icon_size));
  painter.setFont(font);
  painter.setPen(primary ? BG : TEXT_MAIN);
  painter.drawText(QRectF(x + 16 * k + icon_size + 14 * k, y, w, h), Qt::AlignVCenter, label);
  painter.restore();
  return w;
}

void BigPictureWindow::DrawToast(QPainter& painter)
{
  if (m_toast_t <= 0 || m_toast.isEmpty())
    return;
  const qreal k = height() / 1080.0;
  const qreal a = std::min<qreal>(1, std::min(m_toast_t / 0.3, (2.6 - m_toast_t) / 0.25));
  const QFont font = Font(false, int(22 * k), 500);
  const qreal w = QFontMetricsF(font).horizontalAdvance(m_toast) + 64 * k;
  const qreal y = height() - 150 * k + (1 - EaseOut(a)) * 24 * k;
  const QRectF r((width() - w) / 2, y, w, 60 * k);
  painter.save();
  painter.setOpacity(a);
  painter.setPen(Qt::NoPen);
  painter.setBrush(TEXT_MAIN);
  painter.drawRoundedRect(r, 30 * k, 30 * k);
  painter.setFont(font);
  painter.setPen(BG);
  painter.drawText(r, Qt::AlignCenter, m_toast);
  painter.restore();
}

// ================================================================== frame composition

// Before the window is hidden, its picture is emptied: shown again, a window first displays
// what it showed last, and the old picture would flash for an instant.
void BigPictureWindow::HideClean()
{
  m_blank = true;
  repaint();
  hide();
}

void BigPictureWindow::paintEvent(QPaintEvent*)
{
  if (m_blank)
  {
    QPainter clear(this);
    clear.setCompositionMode(QPainter::CompositionMode_Source);
    clear.fillRect(rect(), Qt::transparent);
    return;
  }
  m_hits.clear();
  m_swap_menu_buttons =
      ManetteQSettings().value(QStringLiteral("swap_menu_buttons"), false).toBool();
  const qreal dpr = devicePixelRatioF();
  const QSize px_size = size() * dpr;
  if (m_frame.size() != px_size)
  {
    m_frame = QPixmap(px_size);
    m_frame.setDevicePixelRatio(dpr);
  }
  m_frame.fill(Qt::transparent);
  {
    QPainter p(&m_frame);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::TextAntialiasing);
    DrawScene(p);
  }

  QPainter painter(this);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.setCompositionMode(QPainter::CompositionMode_Source);
  painter.fillRect(rect(), Qt::transparent);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

  if (m_trans_t >= 1 || m_trans_from.isNull())
  {
    painter.drawPixmap(0, 0, m_frame);
    return;
  }

  const qreal e = EaseInOut(m_trans_t);
  const qreal w = width();
  switch (m_transition)
  {
  case Prefs::Transition::Slide:
  {
    const qreal dir = m_trans_dir == 0 ? 1 : m_trans_dir;
    painter.setOpacity(1 - e * 0.6);
    painter.drawPixmap(QPointF(-dir * w * e * 0.35, 0), m_trans_from);
    painter.setOpacity(e);
    painter.drawPixmap(QPointF(dir * w * (1 - e) * 0.35, 0), m_frame);
    break;
  }
  case Prefs::Transition::Zoom:
  {
    const QPointF c = rect().center();
    painter.save();
    painter.translate(c);
    painter.scale(1 + 0.06 * e, 1 + 0.06 * e);
    painter.translate(-c);
    painter.setOpacity(1 - e);
    painter.drawPixmap(0, 0, m_trans_from);
    painter.restore();
    painter.save();
    painter.translate(c);
    painter.scale(0.95 + 0.05 * e, 0.95 + 0.05 * e);
    painter.translate(-c);
    painter.setOpacity(e);
    painter.drawPixmap(0, 0, m_frame);
    painter.restore();
    break;
  }
  default:  // Fade
    painter.drawPixmap(0, 0, m_frame);
    painter.setOpacity(1 - e);
    painter.drawPixmap(0, 0, m_trans_from);
    break;
  }
}

void BigPictureWindow::DrawScene(QPainter& painter)
{
  if (m_mode == Mode::Intro)
  {
    painter.fillRect(rect(), BG);
    DrawIntro(painter);
    return;
  }
  if (m_mode == Mode::Pause || m_mode == Mode::Closing)
  {
    DrawPause(painter);
    DrawToast(painter);
    if (m_mode == Mode::Closing)
    {
      QColor veil = Qt::black;
      veil.setAlphaF(static_cast<float>(EaseInOut(m_close_t)));
      painter.fillRect(rect(), veil);
    }
    return;
  }

  painter.fillRect(rect(), BG);
  if (m_mode == Mode::PadTest)
  {
    DrawBackground(painter);
    DrawPadTest(painter);
    return;
  }
  if (m_mode == Mode::DeviceDiag)
  {
    DrawBackground(painter);
    DrawDeviceDiag(painter);
    DrawToast(painter);
    update();  // live
    return;
  }
  if (m_mode == Mode::Gallery)
  {
    if (m_shot_view)
      painter.fillRect(rect(), Qt::black);
    else
    {
      DrawBackground(painter);
      DrawTopBar(painter);
    }
    DrawGallery(painter);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Stats)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawStats(painter);
    return;
  }
  if (m_mode == Mode::Remap)
  {
    DrawBackground(painter);
    DrawTopBar(painter);
    DrawRemap(painter);
    DrawToast(painter);
    return;
  }
  if (m_mode == Mode::Launching || m_mode == Mode::FadingOut)
  {
    // Loading screen: the cover in the middle, a spinner, then the game fades in behind.
    const qreal k = height() / 1080.0;
    DrawBackground(painter);
    const QSizeF cs(500 * k, 360 * k);
    const QRectF cr((width() - cs.width()) / 2, height() / 2.0 - cs.height() / 2 - 60 * k,
                    cs.width(), cs.height());
    const QPixmap cover =
        m_running_entry.game ? CoverFor(m_running_entry, cs.toSize()) : QPixmap();
    QPainterPath clip;
    clip.addRoundedRect(cr, 20 * k, 20 * k);
    if (!cover.isNull())
    {
      painter.save();
      painter.setClipPath(clip, Qt::IntersectClip);
      painter.drawPixmap(cr, cover, QRectF(cover.rect()));
      painter.restore();
    }
    else
    {
      painter.fillPath(clip, RAISED);
    }
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(0, cr.bottom() + 30 * k, width(), 50 * k), Qt::AlignCenter,
                     m_running_entry.title);
    // spinner
    const QPointF sc(width() / 2.0, cr.bottom() + 130 * k);
    for (int i = 0; i < 12; ++i)
    {
      const qreal a = i * std::numbers::pi / 6 + m_time * 5;
      QColor c = TEXT_MAIN;
      c.setAlphaF(static_cast<float>(0.15 + 0.85 * (i / 11.0)));
      painter.setPen(QPen(c, 4 * k, Qt::SolidLine, Qt::RoundCap));
      painter.drawLine(QPointF(sc.x() + std::cos(a) * 12 * k, sc.y() + std::sin(a) * 12 * k),
                       QPointF(sc.x() + std::cos(a) * 22 * k, sc.y() + std::sin(a) * 22 * k));
    }
    return;
  }

  DrawBackground(painter);
  DrawTopBar(painter);
  if (m_tab == Tab::Settings)
    DrawSettings(painter, 170 * height() / 1080.0);
  else if (m_entries.empty())
    DrawEmpty(painter);
  else if (m_view == Prefs::View::List)
    DrawList(painter);
  else
    DrawCoverShelf(painter);
  if (m_mode == Mode::Library)
    DrawJumpLetter(painter);

  if (m_mode == Mode::Menu)
    DrawMenu(painter);
  else if (m_mode == Mode::ConfirmQuit)
    DrawDialog(painter, tr("Quitter mGBA ?"),
               {{QStringLiteral("A"), tr("Quitter")}, {QStringLiteral("B"), tr("Annuler")}});
  DrawToast(painter);
  if (m_fade_in < 1)
  {
    QColor veil = Qt::black;
    veil.setAlphaF(static_cast<float>(1 - EaseInOut(m_fade_in)));
    painter.fillRect(rect(), veil);
  }
}

// ================================================================== background effects

void BigPictureWindow::DrawBackground(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal t = m_time;
  QColor glow = m_ambient.isValid() ? m_ambient : ACCENT;
  if (m_tab == Tab::Settings && m_mode != Mode::Setup)
    glow = ACCENT;

  const auto halo = [&](qreal strength) {
    const qreal breathe = 1 + 0.05 * std::sin(t * 0.8);
    const QPointF c(width() - 430 * k, 290 * k);
    QRadialGradient g(c, 760 * k * breathe);
    QColor inner = glow;
    inner.setAlphaF(static_cast<float>(0.26 * strength));
    QColor mid = glow;
    mid.setAlphaF(static_cast<float>(0.10 * strength));
    QColor outer = glow;
    outer.setAlphaF(0.0f);
    g.setColorAt(0, inner);
    g.setColorAt(0.55, mid);
    g.setColorAt(1, outer);
    painter.fillRect(rect(), g);
  };

  switch (m_effect)
  {
  case Prefs::Effect::Halo:
    halo(1.0);
    break;

  case Prefs::Effect::Particles:
  {
    halo(0.55);
    painter.save();
    painter.setPen(Qt::NoPen);
    for (int i = 0; i < 90; ++i)
    {
      const qreal speed = 0.012 + Hash01(i, 1) * 0.03;
      const qreal x = std::fmod(Hash01(i, 2) + std::sin(t * 0.2 + i) * 0.01 + 1.0, 1.0) * width();
      const qreal y = (1 - std::fmod(Hash01(i, 3) + t * speed, 1.0)) * height();
      const qreal r = (1.5 + Hash01(i, 4) * 4.5) * k;
      const qreal twinkle = 0.5 + 0.5 * std::sin(t * (1 + Hash01(i, 5) * 2) + i);
      QColor c = Hash01(i, 6) > 0.5 ? glow.lighter(140) : TEXT_MAIN;
      c.setAlphaF(static_cast<float>(0.08 + 0.22 * twinkle));
      painter.setBrush(c);
      painter.drawEllipse(QPointF(x, y), r, r);
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Cubes:
  {
    halo(0.5);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    for (int i = 0; i < 11; ++i)
    {
      const qreal size = (70 + Hash01(i, 7) * 170) * k;
      const qreal x = std::fmod(Hash01(i, 8) + t * (0.004 + Hash01(i, 9) * 0.008), 1.2) *
                          (width() + size * 2) -
                      size;
      const qreal y = (0.08 + Hash01(i, 10) * 0.84) * height() + std::sin(t * 0.5 + i) * 18 * k;
      const qreal angle = t * (6 + Hash01(i, 11) * 12) * (i % 2 ? 1 : -1);
      QColor c = i % 3 == 0 ? glow : TEXT_MAIN;
      c.setAlphaF(static_cast<float>(0.05 + Hash01(i, 12) * 0.08));
      QPen pen(c, (1.5 + Hash01(i, 13)) * k);
      pen.setJoinStyle(Qt::RoundJoin);
      painter.setPen(pen);
      painter.save();
      painter.translate(x, y);
      painter.rotate(angle);
      painter.drawPath(CubePath(size));
      painter.restore();
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::Waves:
  {
    halo(0.55);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    for (int i = 0; i < 5; ++i)
    {
      QPainterPath path;
      const qreal base = height() * (0.58 + i * 0.075);
      const qreal amp = (18 + i * 9) * k;
      const qreal freq = 0.0022 / k * (1 + i * 0.25);
      const qreal phase = t * (0.35 + i * 0.12) * (i % 2 ? 1 : -1);
      for (int xi = 0; xi <= 96; ++xi)
      {
        const qreal x = width() * xi / 96.0;
        const qreal y = base + std::sin(x * freq + phase) * amp +
                        std::sin(x * freq * 2.3 - phase * 0.7) * amp * 0.35;
        if (xi == 0)
          path.moveTo(x, y);
        else
          path.lineTo(x, y);
      }
      QColor c = i % 2 ? glow : TEXT_MAIN;
      c.setAlphaF(static_cast<float>(0.07 + 0.035 * i));
      painter.setPen(QPen(c, (2 + i * 0.4) * k));
      painter.drawPath(path);
    }
    painter.restore();
    break;
  }

  case Prefs::Effect::None:
    break;

  case Prefs::Effect::Cube3D:
  {
    halo(0.5);
    // Big wireframe cube slowly turning, like the GameCube BIOS menu.
    const qreal ax = t * 0.21, ay = t * 0.33;
    const QPointF centre(width() * 0.72, height() * 0.42);
    const qreal size = 260 * k;
    const auto project = [&](qreal x, qreal y, qreal z, qreal s) {
      // rotate around Y then X
      const qreal x1 = x * std::cos(ay) + z * std::sin(ay);
      const qreal z1 = -x * std::sin(ay) + z * std::cos(ay);
      const qreal y1 = y * std::cos(ax) - z1 * std::sin(ax);
      const qreal z2 = y * std::sin(ax) + z1 * std::cos(ax);
      const qreal persp = 3.2 / (3.2 + z2);
      return QPointF(centre.x() + x1 * s * persp, centre.y() + y1 * s * persp);
    };
    static constexpr int edges[12][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7},
                                         {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int pass = 0; pass < 2; ++pass)
    {
      const qreal s = pass == 0 ? size : size * 0.42;
      QPointF pts[8];
      for (int v = 0; v < 8; ++v)
        pts[v] = project(v & 1 ? 1 : -1, v & 2 ? 1 : -1, v & 4 ? 1 : -1, s);
      QColor c = pass == 0 ? TEXT_MAIN : glow;
      c.setAlphaF(pass == 0 ? 0.10f : 0.22f);
      painter.setPen(QPen(c, (pass == 0 ? 2.0 : 3.0) * k));
      for (const auto& e : edges)
        painter.drawLine(pts[e[0]], pts[e[1]]);
    }
    break;
  }
  }
}

void BigPictureWindow::DrawIntro(QPainter& painter)
{
  if (Prefs::GetIntroStyle() == Prefs::IntroStyle::Console)
  {
    DrawIntroN64(painter);
    return;
  }
  const qreal k = height() / 1080.0;
  const qreal t = m_intro_t;
  const QPointF c(width() / 2.0, height() / 2.0 - 40 * k);

  // Soft glow growing behind the cube
  QRadialGradient g(c, 520 * k * (0.6 + 0.4 * EaseOut(t / 0.5)));
  QColor inner = ACCENT;
  inner.setAlphaF(static_cast<float>(0.30 * EaseOut(t / 0.4) * (1 - EaseInOut((t - 0.8) / 0.2))));
  QColor outer = ACCENT;
  outer.setAlphaF(0.0f);
  g.setColorAt(0, inner);
  g.setColorAt(1, outer);
  painter.fillRect(rect(), g);

  // The cube draws itself, then turns a quarter and settles.
  const qreal draw = EaseInOut(t / 0.45);
  const qreal spin = EaseOut((t - 0.25) / 0.35);
  const qreal size = 230 * k * (0.85 + 0.15 * spin);
  painter.save();
  painter.translate(c);
  painter.rotate(-90 * (1 - spin));
  QPen pen(TEXT_MAIN, 7 * k);
  pen.setJoinStyle(Qt::RoundJoin);
  pen.setCapStyle(Qt::RoundCap);
  const QPainterPath cube = CubePath(size);
  const qreal len = cube.length() / pen.widthF();
  pen.setDashPattern({len * draw + 0.001, len + 1});
  painter.setPen(pen);
  painter.setOpacity(1 - EaseInOut((t - 0.85) / 0.15));
  painter.drawPath(cube);
  painter.restore();

  // Title
  const qreal title_a = EaseOut((t - 0.42) / 0.25) * (1 - EaseInOut((t - 0.85) / 0.15));
  QFont title = Font(true, int(84 * k), 700);
  title.setLetterSpacing(QFont::AbsoluteSpacing, -2 * k);
  painter.setFont(title);
  painter.setOpacity(title_a);
  DrawWordmark(painter, title, QRectF(0, c.y() + 170 * k + (1 - title_a) * 20 * k, width(), 110 * k),
               Qt::AlignHCenter | Qt::AlignTop, TEXT_MAIN, 10 * k);
  QFont sub = Font(false, int(22 * k), 600);
  sub.setLetterSpacing(QFont::AbsoluteSpacing, 4 * k);
  painter.setFont(sub);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, c.y() + 272 * k, width(), 40 * k), Qt::AlignHCenter,
                   tr("MODE MANETTE"));
  painter.setOpacity(1);
}

// The console of the logo comes up; its screen lights up with a sweep of light, then the
// title appears.
void BigPictureWindow::DrawIntroN64(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal t = m_intro_t;
  const QPointF c(width() / 2.0, height() / 2.0 - 70 * k);
  const qreal out = 1 - EaseInOut((t - 0.86) / 0.14);

  QRadialGradient g(c, 600 * k);
  QColor inner(130, 110, 255);
  inner.setAlphaF(static_cast<float>(0.22 * EaseOut(t / 0.4) * out));
  QColor outer = inner;
  outer.setAlphaF(0.0f);
  g.setColorAt(0, inner);
  g.setColorAt(1, outer);
  painter.fillRect(rect(), g);

  const qreal rise = EaseOut(t / 0.4);
  const qreal s = 150 * k;
  const QPointF pos = c + QPointF(0, (1 - rise) * 260 * k);
  painter.save();
  painter.setOpacity(out * std::clamp(t / 0.15, 0.0, 1.0));
  DrawCubeLogo(painter, pos, s * (0.9 + 0.1 * rise));
  // the screen lights up: a white sweep from left to right
  const qreal sweep = std::clamp((t - 0.38) / 0.22, 0.0, 1.0);
  if (sweep > 0 && sweep < 1)
  {
    const qreal sz = s * (0.9 + 0.1 * rise);
    const QRectF screen(pos.x() - sz * 0.48, pos.y() - sz * 0.32, sz * 0.96, sz * 0.62);
    painter.setClipRect(screen);
    QLinearGradient band(screen.left() + screen.width() * (sweep * 1.6 - 0.3), 0,
                         screen.left() + screen.width() * (sweep * 1.6 - 0.1), 0);
    band.setColorAt(0, QColor(255, 255, 255, 0));
    band.setColorAt(0.5, QColor(255, 255, 255, 200));
    band.setColorAt(1, QColor(255, 255, 255, 0));
    painter.fillRect(screen, band);
    painter.setClipping(false);
  }
  painter.restore();

  const qreal title_a = EaseOut((t - 0.5) / 0.22) * out;
  QFont title = Font(true, int(84 * k), 700);
  title.setLetterSpacing(QFont::AbsoluteSpacing, -2 * k);
  painter.setFont(title);
  painter.setOpacity(title_a);
  DrawWordmark(painter, title, QRectF(0, c.y() + 170 * k + (1 - title_a) * 20 * k, width(), 110 * k),
               Qt::AlignHCenter | Qt::AlignTop, TEXT_MAIN, 10 * k);
  QFont sub = Font(false, int(22 * k), 600);
  sub.setLetterSpacing(QFont::AbsoluteSpacing, 4 * k);
  painter.setFont(sub);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, c.y() + 272 * k, width(), 40 * k), Qt::AlignHCenter,
                   tr("GAME BOY ADVANCE · MODE MANETTE"));
  painter.setOpacity(1);
}

// ================================================================== library screens

void BigPictureWindow::DrawTopBar(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal cy = 84 * k;

  // Logo: coloured cube + name
  DrawCubeLogo(painter, QPointF(100 * k, cy + 1 * k), 20 * k);
  DrawWordmark(painter, Font(true, int(32 * k), 900),
               QRectF(132 * k, cy - 32 * k, 400 * k, 60 * k), Qt::AlignVCenter, TEXT_MAIN, 4 * k);

  // Tabs, with a sliding highlight
  const QString tabs[] = {tr("Bibliothèque"), tr("Favoris"), tr("Réglages")};
  constexpr Tab tab_ids[] = {Tab::All, Tab::Favorites, Tab::Settings};
  constexpr int tab_count = 3;
  const QFontMetricsF fm(Font(false, int(20 * k), 600));
  qreal widths[tab_count];
  qreal pill_w = 12 * k;
  for (int i = 0; i < tab_count; ++i)
  {
    widths[i] = fm.horizontalAdvance(tabs[i]) + 56 * k;
    pill_w += widths[i] + 6 * k;
  }
  pill_w -= 6 * k;
  const qreal pill_h = 58 * k;
  const qreal pill_x = (width() - pill_w) / 2;
  const QRectF pill(pill_x, cy - pill_h / 2, pill_w, pill_h);
  painter.setPen(Qt::NoPen);
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(pill, pill_h / 2, pill_h / 2);

  static qreal s_hl_x = -1, s_hl_w = 0;
  qreal tx = pill_x + 6 * k;
  qreal target_x = tx, target_w = widths[0];
  for (int i = 0; i < tab_count; ++i)
  {
    if (m_tab == tab_ids[i])
    {
      target_x = tx;
      target_w = widths[i];
    }
    tx += widths[i] + 6 * k;
  }
  if (s_hl_x < 0)
  {
    s_hl_x = target_x;
    s_hl_w = target_w;
  }
  s_hl_x += (target_x - s_hl_x) * 0.25;
  s_hl_w += (target_w - s_hl_w) * 0.25;
  const QRectF hl(s_hl_x, cy - pill_h / 2 + 6 * k, s_hl_w, pill_h - 12 * k);
  painter.setBrush(ACCENT);
  painter.drawRoundedRect(hl, hl.height() / 2, hl.height() / 2);

  tx = pill_x + 6 * k;
  for (int i = 0; i < tab_count; ++i)
  {
    const QRectF r(tx, cy - pill_h / 2 + 6 * k, widths[i], pill_h - 12 * k);
    const bool active = m_tab == tab_ids[i];
    AddHit(r, [this, tab = tab_ids[i]] {
      if (m_tab == tab || (m_mode != Mode::Library))
        return;
      BeginTransition(static_cast<int>(tab) > static_cast<int>(m_tab) ? 1 : -1);
      m_tab = tab;
      m_audio->Play(Sound::Page);
      m_settings_in_items = false;
      m_hero_focus = false;
      ApplyTab();
    });
    painter.setFont(Font(false, int(20 * k), active ? 600 : 500));
    painter.setPen(active ? BG : TEXT_SOFT);
    painter.drawText(r, Qt::AlignCenter, tabs[i]);
    tx += widths[i] + 6 * k;
  }
  const qreal icon = 46 * k;
  const QRectF lr(pill.left() - 14 * k - icon, cy - icon / 2, icon, icon);
  const QRectF rr(pill.right() + 14 * k, cy - icon / 2, icon, icon);
  DrawIcon(painter, QStringLiteral("L"), lr);
  DrawIcon(painter, QStringLiteral("R"), rr);
  AddHit(lr, [this] { HandleAction(Action::PageUp); });
  AddHit(rr, [this] { HandleAction(Action::PageDown); });

  // Clock
  const QString clock = QTime::currentTime().toString(QStringLiteral("HH:mm"));
  const QFont clock_font = Font(true, int(26 * k), 500);
  painter.setFont(clock_font);
  painter.setPen(TEXT_MAIN);
  const qreal clock_w = QFontMetricsF(clock_font).horizontalAdvance(clock);
  const qreal clock_x = width() - 80 * k - clock_w;
  painter.drawText(QRectF(clock_x, cy - 30 * k, clock_w + 4, 60 * k), Qt::AlignVCenter, clock);

  // The controller in use
  const QString pad = ControllerName();
  if (!pad.isEmpty())
  {
    const QFont chip_font = Font(false, int(18 * k), 600);
    painter.setFont(chip_font);
    const QString text = QStringLiteral("J1  ") + pad;
    const qreal tw = std::min<qreal>(QFontMetricsF(chip_font).horizontalAdvance(text), 360 * k);
    const QRectF chip(clock_x - 28 * k - tw - 40 * k, cy - 22 * k, tw + 40 * k, 44 * k);
    painter.setPen(QPen(LINE, 1.5 * k));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(chip, 22 * k, 22 * k);
    painter.setPen(TEXT_SOFT);
    painter.drawText(chip.adjusted(20 * k, 0, -20 * k, 0), Qt::AlignVCenter,
                     QFontMetricsF(chip_font).elidedText(text, Qt::ElideRight, tw));
  }
}

void BigPictureWindow::DrawHero(QPainter& painter, const Entry& sel, qreal left, qreal top,
                                qreal max_width)
{
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  painter.translate((1 - e) * 26 * k, 0);

  qreal y = top;
  QStringList meta;
  meta << PlatformName(*sel.game).toUpper();
  const QString region = RegionName(sel.game->region).toUpper();
  if (!region.isEmpty())
    meta << region;
  if (!sel.game->internal_code.empty())
    meta << QString::fromStdString(sel.game->internal_code);
  QFont meta_font = Font(false, int(18 * k), 600);
  meta_font.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(meta_font);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(left, y, max_width, 28 * k), Qt::AlignVCenter,
                   meta.join(QStringLiteral("   ·   ")));
  y += 40 * k;

  const QString maker;
  const QString desc = GameDescription(*sel.game);
  const bool has_desc = !maker.isEmpty() || !desc.isEmpty();

  // Title: up to two lines, shrinks if needed (a bit more with the description line, so the
  // buttons stay above the shelf).
  const QRectF title_box(left, y, max_width, (has_desc ? 140 : 170) * k);
  int title_px = int(76 * k);
  QFont title_font = Font(true, title_px, 700);
  title_font.setLetterSpacing(QFont::AbsoluteSpacing, -2 * k);
  QRectF needed;
  for (;;)
  {
    needed = QFontMetricsF(title_font)
                 .boundingRect(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                               sel.title);
    if (needed.height() <= title_box.height() || title_px <= int(44 * k))
      break;
    title_px -= std::max(1, int(4 * k));
    title_font.setPixelSize(title_px);
  }
  painter.setFont(title_font);
  painter.setPen(TEXT_MAIN);
  painter.drawText(title_box, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel.title);
  y += std::min(needed.height(), title_box.height()) + 18 * k;

  painter.setFont(Font(false, int(22 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(left, y, max_width, 32 * k), Qt::AlignVCenter, PlayInfo(sel));
  y += 44 * k;

  // The game's own short description, as on the console's menu: one line
  if (has_desc)
  {
    const QFont maker_font = Font(false, int(18 * k), 700);
    const QFont desc_font = Font(false, int(20 * k), 400);
    qreal x = left;
    if (!maker.isEmpty())
    {
      const QString m = maker.toUpper();
      painter.setFont(maker_font);
      painter.setPen(TEXT_MAIN);
      painter.drawText(QRectF(x, y, max_width, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, m);
      x += QFontMetricsF(maker_font).horizontalAdvance(m) + 18 * k;
    }
    if (!desc.isEmpty() && x < left + max_width - 80 * k)
    {
      painter.setFont(desc_font);
      painter.setPen(TEXT_SOFT);
      const qreal w = left + max_width - x;
      painter.drawText(QRectF(x, y, w, 28 * k), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetricsF(desc_font).elidedText(desc, Qt::ElideRight, w));
    }
    y += 42 * k;
  }
  else
  {
    y += 8 * k;
  }

  qreal bx = left;
  const auto buttons = HeroButtons(sel);
  for (size_t i = 0; i < buttons.size(); ++i)
  {
    const int b = buttons[i];
    qreal w = 0;
    const qreal h = 68 * k;
    if (b == HERO_RESUME)
    {
      // Main button with the picture of the saved moment
      const QFont f1 = Font(false, int(22 * k), 600);
      const QFont f2 = Font(false, int(14 * k), 500);
      const QDateTime when = QFileInfo(ResumeStatePath(sel.game->GetGameID())).lastModified();
      const QString sub = tr("Sauvegarde auto · %1").arg(QLocale().toString(when, QStringLiteral("d MMM, HH:mm")));
      const qreal tw = std::max(QFontMetricsF(f1).horizontalAdvance(tr("Reprendre")),
                                QFontMetricsF(f2).horizontalAdvance(sub));
      w = 10 * k + 72 * k + 12 * k + 36 * k + 12 * k + tw + 26 * k;
      const QRectF r(bx, y, w, h);
      w = DrawPillButton(painter, bx, y, QString(), QString(), true, 1.0, w);
      // the picture at its proportions (GBA 3:2)
      const QRectF thumb(bx + 10 * k, y + 10 * k, (h - 20 * k) * 1.5, h - 20 * k);
      painter.save();
      QPainterPath clip;
      clip.addRoundedRect(thumb, 10 * k, 10 * k);
      painter.setClipPath(clip);
      const QPixmap& shot = ResumeShot(sel);
      if (!shot.isNull())
        painter.drawPixmap(thumb, shot, QRectF(shot.rect()));
      else
        painter.fillRect(thumb, SURFACE);
      painter.restore();
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(thumb.right() + 12 * k, y + (h - 36 * k) / 2, 36 * k, 36 * k));
      const qreal tx = thumb.right() + 12 * k + 36 * k + 12 * k;
      painter.setPen(BG);
      painter.setFont(f1);
      painter.drawText(QRectF(tx, y + 8 * k, tw + 4, 30 * k), Qt::AlignVCenter, tr("Reprendre"));
      painter.setFont(f2);
      QColor sub_col = BG;
      sub_col.setAlphaF(0.75f);
      painter.setPen(sub_col);
      painter.drawText(QRectF(tx, y + 36 * k, tw + 4, 22 * k), Qt::AlignVCenter, sub);
      (void)r;
    }
    else
    {
      const bool primary = b == HERO_PLAY;
      const QString icon = b == HERO_PLAY ? QStringLiteral("A") :
                           b == HERO_NEW  ? QStringLiteral("Select") :
                           b == HERO_SETTINGS ? QStringLiteral("X") :
                                                QStringLiteral("Y");
      const QString label = b == HERO_PLAY     ? tr("Jouer") :
                            b == HERO_NEW      ? tr("Nouvelle partie") :
                            b == HERO_SETTINGS ? tr("Réglages") :
                            m_favorites.contains(sel.path) ? tr("Retirer des favoris") :
                                                             tr("Favori");
      w = DrawPillButton(painter, bx, y, icon, label, primary);
    }
    AddHit(QRectF(bx, y, w, h), [this, i] {
      m_hero_focus = true;
      m_hero_button = static_cast<int>(i);
      HandleAction(Action::Accept);
    });
    if (m_hero_focus && static_cast<int>(i) == m_hero_button)
    {
      painter.setPen(QPen(ACCENT_SOFT, 3 * k));
      painter.setBrush(Qt::NoBrush);
      painter.drawRoundedRect(QRectF(bx, y, w, h).adjusted(-6 * k, -6 * k, 6 * k, 6 * k), 21 * k,
                              21 * k);
    }
    bx += w + 14 * k;
  }
  painter.restore();
}

static void DrawStar(QPainter& painter, const QPointF& c, qreal k)
{
  QPainterPath star;
  for (int p = 0; p < 10; ++p)
  {
    const qreal rad = (p % 2 ? 4.5 : 10) * k;
    const qreal ang = -std::numbers::pi / 2 + p * std::numbers::pi / 5;
    const QPointF pt(c.x() + rad * std::cos(ang), c.y() + rad * std::sin(ang));
    if (p == 0)
      star.moveTo(pt);
    else
      star.lineTo(pt);
  }
  star.closeSubpath();
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(13, 11, 26, 200));
  painter.drawEllipse(c, 16 * k, 16 * k);
  painter.setBrush(WARN);
  painter.drawPath(star);
}

void BigPictureWindow::DrawCoverShelf(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const qreal left = 80 * k;
  const Entry* sel = Selected();
  if (!sel)
    return;

  const bool resume = HasResume(*sel);
  DrawHero(painter, *sel, left, 216 * k, resume ? width() - left - 80 * k - 388 * k * 1.5 - 40 * k : 980 * k);
  if (resume)
  {
    // the card has the proportions of the picture (GBA 3:2, Game Boy 10:9): nothing cut
    const QPixmap& shot = ResumeShot(*sel);
    const qreal aspect = shot.isNull() || shot.height() == 0 ?
                             1.5 :
                             std::clamp<qreal>(qreal(shot.width()) / shot.height(), 1.0, 1.8);
    const qreal chh = 388 * k, cw = chh * aspect;
    const QRectF card(width() - 80 * k - cw, 168 * k, cw, chh);
    DrawResumeCard(painter, *sel, card);
  }
  else
  {
    DrawShowcase(painter, *sel,
                 QRectF(left + 1000 * k, 110 * k, width() - left - 1000 * k - 60 * k, 460 * k));
  }

  // ---- Shelf
  const qreal label_y = 576 * k;
  const QString tab_title = m_tab == Tab::Recent    ? tr("Récemment joués") :
                            m_tab == Tab::Favorites ? tr("Favoris") :
                                                      tr("Tous les jeux");
  const QFont label_font = Font(true, int(28 * k), 600);
  painter.setFont(label_font);
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(left, label_y, 800 * k, 40 * k), Qt::AlignVCenter, tab_title);
  const qreal lw = QFontMetricsF(label_font).horizontalAdvance(tab_title);
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_DIM);
  painter.drawText(QRectF(left + lw + 14 * k, label_y + 3 * k, 800 * k, 40 * k), Qt::AlignVCenter,
                   tr("%1 / %2").arg(m_selected + 1).arg(m_entries.size()));

  // Sort order, on the right
  if (m_tab != Tab::Recent)
  {
    const int sort = ManetteQSettings().value(QStringLiteral("sort"), 0).toInt();
    const QString names[] = {tr("Nom"), tr("Dernière partie"), tr("Temps de jeu")};
    const QString current = names[std::clamp(sort, 0, 2)];
    const QFont bold = Font(false, int(18 * k), 600);
    const qreal bw = QFontMetricsF(bold).horizontalAdvance(current) + 32 * k;
    const qreal right = width() - 80 * k;
    const QRectF chip(right - bw, label_y + 4 * k, bw, 34 * k);
    painter.setPen(QPen(LINE, 1 * k));
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(chip, 14 * k, 14 * k);
    painter.setFont(bold);
    painter.setPen(TEXT_MAIN);
    painter.drawText(chip, Qt::AlignCenter, current);
    const QFont normal = Font(false, int(18 * k), 500);
    painter.setFont(normal);
    painter.setPen(TEXT_SOFT);
    const QString label = tr("Trier :");
    const qreal lw2 = QFontMetricsF(normal).horizontalAdvance(label);
    painter.drawText(QRectF(chip.left() - 12 * k - lw2, chip.top(), lw2 + 2, chip.height()),
                     Qt::AlignVCenter, label);
    DrawIcon(painter, QStringLiteral("Z"),
             QRectF(chip.left() - 12 * k - lw2 - 46 * k, chip.center().y() - 17 * k, 36 * k,
                    34 * k));
  }

  // Game Boy Advance cartridges are wider than tall
  const bool box_mode = BigPicturePrefs::ShowBoxArt();
  const qreal cw = (box_mode ? 236 : 300) * k, ch = (box_mode ? 236 : 196) * k;
  const qreal extra_w = (box_mode ? 30 : 46) * k, extra_h = 30 * k;
  const qreal gap = 28 * k;
  const qreal step = cw + gap;
  const qreal bottom = 935 * k;
  const int count = static_cast<int>(m_entries.size());

  painter.save();
  painter.setClipRect(QRectF(0, 630 * k, width(), 345 * k));
  const int first = std::max(0, int(m_scroll * k / step) - 1);
  const int visible = int(width() / step) + 3;
  qreal offset = 0;  // extra width of focused covers before "first"
  for (int i = 0; i < first && i < count; ++i)
    offset += EaseOut(m_focus[i]) * extra_w;

  for (int i = first; i < std::min(count, first + visible); ++i)
  {
    const Entry& e = m_entries[i];
    const qreal f = EaseOut(m_focus[i]);
    const qreal w = cw + extra_w * f;
    const qreal h = ch + extra_h * f;
    const qreal x = left + i * step - m_scroll * k + offset;
    offset += f * extra_w;
    const QRectF r(x, bottom - h, w, h);
    if (r.right() < 0 || r.left() > width())
      continue;
    AddHit(r, [this, i] { ClickEntry(i); });

    // Shadow under the focused cover
    if (f > 0.01)
    {
      QRadialGradient sh(QPointF(r.center().x(), r.bottom()), r.width() * 0.8);
      QColor sc = m_ambient.isValid() ? m_ambient : ACCENT;
      sc.setAlphaF(static_cast<float>(0.35 * f));
      QColor so = sc;
      so.setAlphaF(0.0f);
      sh.setColorAt(0, sc);
      sh.setColorAt(1, so);
      painter.setPen(Qt::NoPen);
      painter.setBrush(sh);
      painter.drawEllipse(QPointF(r.center().x(), r.bottom()), r.width() * 0.8, r.width() * 0.8);
    }

    // The cartridge with its label, or the box art (at its own proportions)
    QRectF cart = CartridgeRect(*e.game, r);
    QPixmap pix;
    bool box = false;
    if (BigPicturePrefs::ShowBoxArt())
    {
      pix = BoxArtFor(e, r.size().toSize());
      if (!pix.isNull())
      {
        const QSizeF bs = QSizeF(pix.size()) / pix.devicePixelRatio();
        cart = QRectF(r.center().x() - bs.width() / 2, r.bottom() - bs.height(), bs.width(), bs.height());
        box = true;
      }
    }
    painter.setOpacity(0.72 + 0.28 * f);
    if (!box)
      pix = CartridgeFor(e, QSize(int(cw + extra_w), int(ch + extra_h)));
    painter.drawPixmap(cart, pix, QRectF(pix.rect()));
    painter.setOpacity(1.0);
    if (m_favorites.contains(e.path))
      DrawStar(painter, QPointF(cart.right() - 22 * k, cart.top() + 24 * k), k);
    if (f > 0.01)
    {
      const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
      QColor ring = TEXT_MAIN;
      ring.setAlphaF(static_cast<float>(f * pulse));
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ring, 4 * k));
      const qreal grow = 9 * k * f;
      if (box)
        painter.drawRoundedRect(cart.adjusted(-grow, -grow, grow, grow), 8 * k, 8 * k);
      else
        painter.drawPath(CartridgePath(*e.game, cart.adjusted(-grow, -grow, grow, grow)));
    }
  }
  painter.restore();

  if (m_mode == Mode::Library)
  {
    const bool can_resume = HasResume(*sel);
    DrawHints(painter, {{QStringLiteral("Control_Stick"), tr("Naviguer")}, {QStringLiteral("C-Stick"), tr("Rapide")}},
              {{QStringLiteral("A"), m_hero_focus ? tr("Valider") :
                                     can_resume   ? tr("Reprendre") :
                                                    tr("Jouer")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("Z"), tr("Trier")},
               {QStringLiteral("B"), tr("Quitter")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawList(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const Entry* sel = Selected();
  if (!sel)
    return;

  // ---- Left: list of banners
  const qreal left = 80 * k;
  const qreal top = 170 * k;
  const qreal list_w = 1000 * k;
  const qreal row_h = 112 * k;
  const qreal view_h = height() - top - 110 * k;
  const int count = static_cast<int>(m_entries.size());

  painter.save();
  painter.setClipRect(QRectF(0, top - 10 * k, left + list_w + 40 * k, view_h + 20 * k));
  const int first = std::max(0, int(m_list_scroll) - 1);
  const int last = std::min(count, first + int(view_h / row_h) + 3);
  for (int i = first; i < last; ++i)
  {
    const Entry& e = m_entries[i];
    const qreal f = EaseOut(m_focus[i]);
    const qreal y = top + (i - m_list_scroll) * row_h;
    const QRectF r(left + f * 14 * k, y + 6 * k, list_w - f * 14 * k, row_h - 12 * k);
    AddHit(r.intersected(QRectF(0, top - 10 * k, left + list_w + 40 * k, view_h + 20 * k)),
           [this, i] { ClickEntry(i); });

    painter.setPen(Qt::NoPen);
    QColor bg = RAISED;
    bg.setAlphaF(static_cast<float>(0.45 + 0.55 * f));
    painter.setBrush(bg);
    painter.drawRoundedRect(r, 16 * k, 16 * k);

    // Small cover
    const QSizeF bsize(124 * k, 88 * k);
    const QRectF br(r.left() + 10 * k, r.center().y() - bsize.height() / 2, bsize.width(),
                    bsize.height());
    const QPixmap banner = CoverFor(e, bsize.toSize());
    QPainterPath bclip;
    bclip.addRoundedRect(br, 10 * k, 10 * k);
    painter.save();
    painter.setClipPath(bclip, Qt::IntersectClip);
    if (!banner.isNull())
      painter.drawPixmap(br, banner, QRectF(banner.rect()));
    else
      painter.fillRect(br, SURFACE_DEEP);
    painter.restore();

    painter.setOpacity(0.75 + 0.25 * f);
    painter.setFont(Font(true, int(26 * k), 600));
    painter.setPen(TEXT_MAIN);
    const QFontMetricsF tfm(painter.font());
    const qreal text_x = br.right() + 26 * k;
    painter.drawText(QRectF(text_x, r.top() + 16 * k, r.right() - text_x - 70 * k, 40 * k),
                     Qt::AlignVCenter,
                     tfm.elidedText(e.title, Qt::ElideRight, r.right() - text_x - 70 * k));
    QStringList meta;
    meta << PlatformName(*e.game);
    const QString region = RegionName(e.game->region);
    if (!region.isEmpty())
      meta << region;
    if (e.discs.size() > 1)
      meta << tr("%1 disques").arg(e.discs.size());
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(text_x, r.top() + 56 * k, 600 * k, 30 * k), Qt::AlignVCenter,
                     meta.join(QStringLiteral("  ·  ")));
    painter.setOpacity(1);
    if (m_favorites.contains(e.path))
      DrawStar(painter, QPointF(r.right() - 34 * k, r.center().y()), k);

    if (f > 0.01)
    {
      const qreal pulse = 0.75 + 0.25 * std::sin(m_time * 3.2);
      QColor ring = TEXT_MAIN;
      ring.setAlphaF(static_cast<float>(f * pulse));
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ring, 3.5 * k));
      painter.drawRoundedRect(r.adjusted(-3 * k, -3 * k, 3 * k, 3 * k), 18 * k, 18 * k);
    }
  }
  painter.restore();

  // Scrollbar
  if (count > 1)
  {
    const qreal track_x = left + list_w + 22 * k;
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(QRectF(track_x, top, 6 * k, view_h), 3 * k, 3 * k);
    const qreal thumb_h = std::max<qreal>(40 * k, view_h * std::min(1.0, (view_h / row_h) / count));
    const qreal thumb_y = top + (view_h - thumb_h) * m_selected / std::max(1, count - 1);
    painter.setBrush(TEXT_DIM);
    painter.drawRoundedRect(QRectF(track_x, thumb_y, 6 * k, thumb_h), 3 * k, 3 * k);
  }

  // ---- Right: details of the selected game (no cover: the list already shows the banners)
  const qreal px = left + list_w + 80 * k;
  const qreal pw = width() - px - 80 * k;
  qreal y = top + 10 * k;
  if (HasResume(*sel))
  {
    // The resume point, like the covers view
    const QPixmap& shot = ResumeShot(*sel);
    const qreal aspect = shot.isNull() ? 16.0 / 9.0 : qreal(shot.width()) / shot.height();
    const qreal ch = std::min<qreal>(pw / aspect, 400 * k);
    const QRectF card(px, y, ch * aspect, ch);
    DrawResumeCard(painter, *sel, card);
    y = card.bottom() + 30 * k;
  }

  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  painter.translate((1 - e) * 22 * k, 0);
  QFont tf = Font(true, int(36 * k), 700);
  painter.setFont(tf);
  painter.setPen(TEXT_MAIN);
  const QRectF tbox(px, y, pw, 96 * k);
  painter.drawText(tbox, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, sel->title);
  y += std::min<qreal>(QFontMetricsF(tf)
                           .boundingRect(tbox, Qt::TextWordWrap | Qt::AlignLeft, sel->title)
                           .height(),
                       96 * k) +
       10 * k;
  painter.setFont(Font(false, int(19 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(px, y, pw, 30 * k), Qt::AlignLeft | Qt::AlignVCenter, PlayInfo(*sel));
  y += 46 * k;

  // The game's own short description, as on the console's menu
  const QString maker;
  const QString desc = GameDescription(*sel->game);
  if (!maker.isEmpty())
  {
    painter.setFont(Font(false, int(19 * k), 600));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(px, y, pw, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, maker);
    y += 34 * k;
  }
  if (!desc.isEmpty())
  {
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    const QRectF dbox(px, y, pw, std::max<qreal>(0, height() - 130 * k - y));
    painter.drawText(dbox, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, desc);
  }
  painter.restore();

  if (m_mode == Mode::Library)
  {
    DrawHints(painter,
              {{QStringLiteral("Control_Stick-U"), QString()},
               {QStringLiteral("Control_Stick-D"), tr("Naviguer")},
               {QStringLiteral("C-Stick"), tr("Rapide")}},
              {{QStringLiteral("A"), HasResume(*sel) ? tr("Reprendre") : tr("Jouer")},
               {QStringLiteral("Y"), tr("Favori")},
               {QStringLiteral("Z"), tr("Trier")},
               {QStringLiteral("B"), tr("Quitter")},
               {QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

void BigPictureWindow::DrawEmpty(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  painter.setFont(Font(true, int(44 * k), 700));
  painter.setPen(TEXT_MAIN);
  QString title, help;
  if (m_tab == Tab::Favorites)
  {
    title = tr("Aucun favori pour l'instant");
    help = tr("Dans la bibliothèque, appuie sur C-haut (Y) sur un jeu pour l'ajouter ici.");
  }
  else if (m_tab == Tab::Recent)
  {
    title = tr("Aucun jeu lancé récemment");
    help = tr("Les jeux que tu lances depuis le mode manette apparaîtront ici.");
  }
  else
  {
    title = tr("Aucun jeu");
    help = tr("Choisis le dossier de tes jeux : Réglages › Bibliothèque › Ajouter un dossier de jeux.");
  }
  painter.drawText(QRectF(0, height() / 2.0 - 80 * k, width(), 70 * k), Qt::AlignCenter, title);
  painter.setFont(Font(false, int(24 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() / 2.0, width(), 50 * k), Qt::AlignCenter, help);
  if (m_mode == Mode::Library)
  {
    DrawHints(painter, {{QStringLiteral("L"), QString()}, {QStringLiteral("R"), tr("Onglets")}},
              {{QStringLiteral("Start-Pause"), tr("Menu")}});
  }
}

// ================================================================== settings screen

void BigPictureWindow::DrawSettings(QPainter& painter, qreal top)
{
  const qreal k = height() / 1080.0;
  const qreal left = 80 * k;
  const qreal cats_w = 420 * k;
  const auto& all_cats = Cats();
  const int ncat = static_cast<int>(all_cats.size());
  m_settings_cat = std::clamp(m_settings_cat, 0, ncat - 1);

  if (m_pause_settings && m_quick)
  {
    DrawQuickSettings(painter);
    return;
  }
  if (m_pause_settings || m_mode == Mode::GameSettings)
  {
    QFont title = Font(true, int(48 * k), 700);
    painter.setFont(title);
    painter.setPen(TEXT_MAIN);
    const QString text = m_mode == Mode::GameSettings ? m_game_settings_title : tr("Réglages");
    painter.drawText(QRectF(left, top - 110 * k, width() - 2 * left, 70 * k), Qt::AlignVCenter,
                     QFontMetricsF(title).elidedText(text, Qt::ElideRight, width() - 2 * left));
    if (m_mode == Mode::GameSettings)
    {
      painter.setFont(Font(false, int(20 * k), 400));
      painter.setPen(TEXT_SOFT);
      painter.drawText(QRectF(left, top - 46 * k, width(), 30 * k), Qt::AlignVCenter,
                       tr("« Global » suit les réglages généraux de Dolphin."));
    }
  }

  // Categories
  const qreal cat_h = 62 * k;
  for (int i = 0; i < ncat; ++i)
  {
    const QRectF r(left, top + 20 * k + i * (cat_h + 6 * k), cats_w, cat_h);
    const bool active = i == m_settings_cat;
    AddHit(r, [this, i] {
      if (m_settings_cat != i || m_settings_in_items)
        m_audio->Play(Sound::Move);
      m_settings_cat = i;
      m_settings_in_items = false;
      m_settings_item = 0;
      m_settings_scroll = 0;
    });
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(m_settings_in_items ? RAISED : TEXT_MAIN);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
    }
    painter.setFont(Font(false, int(23 * k), active ? 600 : 500));
    painter.setPen(active && !m_settings_in_items ? BG : (active ? TEXT_MAIN : TEXT_SOFT));
    painter.drawText(r.adjusted(24 * k, 0, 0, 0), Qt::AlignVCenter, all_cats[i].name);
  }

  // Items
  const auto& items = all_cats[m_settings_cat].items;
  const int count = static_cast<int>(items.size());
  const qreal ix = left + cats_w + 60 * k;
  const qreal iw = width() - ix - 96 * k;
  const qreal row_h = 74 * k;
  const qreal list_top = top + 20 * k;
  const qreal view_h = height() - list_top - 230 * k;

  painter.save();
  painter.setClipRect(QRectF(ix - 20 * k, list_top - 6 * k, iw + 40 * k, view_h + 12 * k));
  const qreal scroll = m_settings_in_items ? m_settings_scroll : 0;
  for (int i = 0; i < count; ++i)
  {
    const BigPictureSettingItem& item = items[i];
    const qreal y = list_top + (i - scroll) * (row_h + 6 * k);
    if (y + row_h < list_top - 10 * k || y > list_top + view_h)
      continue;
    const QRectF r(ix, y, iw, row_h);
    const bool focused = m_settings_in_items && i == m_settings_item;
    // Value area of a choice: as wide as its text needs (the label gives way), then a
    // smaller font, so values are never cut ("Ubershaders (asynchrone)")
    const QFont label_font = Font(false, int(23 * k), focused ? 600 : 500);
    const qreal label_w = QFontMetricsF(label_font).horizontalAdvance(item.label);
    QString value_text;
    QFont value_font = Font(false, int(22 * k), 600);
    qreal vbox = 300 * k;
    if (item.kind == BigPictureSettingItem::Kind::Choice)
    {
      value_text = item.value ? item.value() : QString();
      const qreal room = std::max<qreal>(300 * k, r.width() - 28 * k - std::min(label_w, r.width() * 0.45) - 56 * k);
      int px = int(22 * k);
      qreal tw = QFontMetricsF(value_font).horizontalAdvance(value_text);
      while (tw + 70 * k > room && px > int(15 * k))
      {
        --px;
        value_font = Font(false, px, 600);
        tw = QFontMetricsF(value_font).horizontalAdvance(value_text);
      }
      vbox = std::clamp<qreal>(tw + 70 * k, 300 * k, room);
      value_text = QFontMetricsF(value_font).elidedText(value_text, Qt::ElideRight, vbox - 60 * k);
    }
    const qreal value_edge = 28 * k + vbox;
    AddHitAt(r.intersected(QRectF(ix - 20 * k, list_top - 6 * k, iw + 40 * k, view_h + 12 * k)),
             [this, i, r, value_edge](QPointF pos) {
               const bool was = m_settings_in_items && m_settings_item == i;
               m_settings_in_items = true;
               m_settings_item = i;
               // The value area on the right: its left half goes back, its right half forward
               if (pos.x() > r.right() - value_edge)
                 HandleAction(pos.x() < r.right() - value_edge / 2 ? Action::Left : Action::Right);
               else if (was)
                 HandleAction(Action::Accept);
               else
                 m_audio->Play(Sound::Move);
             });
    painter.setPen(Qt::NoPen);
    painter.setBrush(focused ? TEXT_MAIN : SURFACE);
    painter.drawRoundedRect(r, 16 * k, 16 * k);
    const QColor fg = focused ? BG : TEXT_MAIN;
    painter.setFont(label_font);
    painter.setPen(fg);
    {
      const qreal right_room = item.kind == BigPictureSettingItem::Kind::Choice ?
                                   value_edge + 16 * k :
                                   item.kind == BigPictureSettingItem::Kind::Toggle ? 120 * k :
                                                                                      200 * k;
      const QRectF lr = r.adjusted(28 * k, 0, -right_room, 0);
      painter.drawText(lr, Qt::AlignVCenter,
                       QFontMetricsF(label_font).elidedText(item.label, Qt::ElideRight, lr.width()));
    }

    switch (item.kind)
    {
    case BigPictureSettingItem::Kind::Toggle:
    {
      const bool on = item.is_on && item.is_on();
      const QRectF sw(r.right() - 28 * k - 64 * k, r.center().y() - 18 * k, 64 * k, 36 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(on ? ACCENT : (focused ? QColor(200, 196, 220) : LINE));
      painter.drawRoundedRect(sw, 18 * k, 18 * k);
      painter.setBrush(Qt::white);
      const qreal kx = on ? sw.right() - 32 * k : sw.left() + 4 * k;
      painter.drawEllipse(QRectF(kx, sw.top() + 4 * k, 28 * k, 28 * k));
      break;
    }
    case BigPictureSettingItem::Kind::Choice:
    {
      const QRectF vr(r.right() - 28 * k - vbox, r.top(), vbox, r.height());
      painter.setFont(value_font);
      painter.setPen(fg);
      painter.drawText(vr.adjusted(30 * k, 0, -30 * k, 0), Qt::AlignCenter, value_text);
      QPen arrow(fg, 2.5 * k);
      arrow.setCapStyle(Qt::RoundCap);
      arrow.setJoinStyle(Qt::RoundJoin);
      painter.setPen(arrow);
      painter.setBrush(Qt::NoBrush);
      const qreal cy = r.center().y();
      QPolygonF l, rr;
      l << QPointF(vr.left() + 12 * k, cy - 8 * k) << QPointF(vr.left() + 4 * k, cy)
        << QPointF(vr.left() + 12 * k, cy + 8 * k);
      rr << QPointF(vr.right() - 12 * k, cy - 8 * k) << QPointF(vr.right() - 4 * k, cy)
         << QPointF(vr.right() - 12 * k, cy + 8 * k);
      painter.drawPolyline(l);
      painter.drawPolyline(rr);
      // colour swatches (Game Boy palettes)
      if (item.colors)
      {
        const std::vector<QColor> colors = item.colors();
        const qreal sz = 26 * k, gap = 6 * k;
        qreal x = vr.left() - 16 * k - colors.size() * (sz + gap);
        painter.setPen(QPen(QColor(255, 255, 255, 60), 1 * k));
        for (const QColor& c : colors)
        {
          painter.setBrush(c);
          painter.drawRoundedRect(QRectF(x, r.center().y() - sz / 2, sz, sz), 6 * k, 6 * k);
          x += sz + gap;
        }
      }
      break;
    }
    case BigPictureSettingItem::Kind::Action:
    {
      if (item.value)
      {
        painter.setFont(Font(false, int(21 * k), 500));
        painter.setPen(focused ? BG : TEXT_SOFT);
        painter.drawText(QRectF(r.right() - 400 * k, r.top(), 340 * k, r.height()),
                         Qt::AlignVCenter | Qt::AlignRight, item.value());
      }
      QPen arrow(fg, 2.5 * k);
      arrow.setCapStyle(Qt::RoundCap);
      painter.setPen(arrow);
      const qreal cx = r.right() - 36 * k, cy = r.center().y();
      QPolygonF chev;
      chev << QPointF(cx - 6 * k, cy - 10 * k) << QPointF(cx + 4 * k, cy)
           << QPointF(cx - 6 * k, cy + 10 * k);
      painter.drawPolyline(chev);
      break;
    }
    }
  }
  painter.restore();

  // Help for the focused option
  QString help;
  if (m_settings_in_items && m_settings_item < count)
    help = items[m_settings_item].help;
  if (!help.isEmpty())
  {
    painter.setFont(Font(false, int(21 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(ix, height() - 190 * k, iw, 70 * k),
                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter, help);
  }

  if (m_mode == Mode::Library || m_mode == Mode::Pause || m_mode == Mode::GameSettings)
  {
    if (m_settings_in_items)
    {
      std::vector<std::pair<QString, QString>> right = {
          {QStringLiteral("D-Pad-LR"), tr("Modifier")},
          {QStringLiteral("A"), tr("Valider")}};
      if (m_settings_item < count && items[m_settings_item].clear)
        right.push_back({QStringLiteral("X"), tr("Effacer")});
      right.push_back({QStringLiteral("B"), tr("Catégories")});
      std::vector<std::pair<QString, QString>> left = {
          {QStringLiteral("D-Pad-UD"), tr("Choisir")}};
      if (m_mode != Mode::Library && Cats().size() > 1)
      {
        left.push_back({QStringLiteral("L"), QString()});
        left.push_back({QStringLiteral("R"), tr("Catégorie")});
      }
      DrawHints(painter, left, right);
    }
    else
    {
      DrawHints(painter,
                {{QStringLiteral("D-Pad-UD"), tr("Catégorie")}},
                {{QStringLiteral("A"), tr("Ouvrir")}, {QStringLiteral("B"), tr("Retour")}});
    }
  }
}

// ================================================================== overlays

void BigPictureWindow::DrawMenu(QPainter& painter)
{
  m_hits.clear();  // the menu covers the screen under it
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.72 * e));
  painter.fillRect(rect(), shade);

  painter.save();
  painter.translate(-(1 - e) * 120 * k, 0);
  painter.setOpacity(e);
  const QRectF panel(0, 0, 700 * k, height());
  QColor panel_color = SURFACE;
  panel_color.setAlpha(245);
  painter.fillRect(panel, panel_color);

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(64 * k, 80 * k, 600 * k, 30 * k), Qt::AlignVCenter, tr("MENU"));
  DrawCubeLogo(painter, QPointF(92 * k, 148 * k), 28 * k);
  DrawWordmark(painter, Font(true, int(48 * k), 900), QRectF(136 * k, 116 * k, 500 * k, 64 * k),
               Qt::AlignVCenter, TEXT_MAIN, 5 * k);

  const QString items[] = {tr("Retour à la bibliothèque"), tr("Réglages"),
                           tr("Galerie de captures"),      tr("Statistiques"),
                           tr("Configurer les manettes"),  tr("Interface classique"),
                           tr("Quitter mGBA")};
  constexpr int COUNT = 7;
  qreal y = 205 * k;
  for (int i = 0; i < COUNT; ++i)
  {
    if (i == COUNT - 1)
    {
      painter.fillRect(QRectF(64 * k, y + 2 * k, 572 * k, 1 * k), LINE);
      y += 12 * k;
    }
    // items slide in one after the other
    const qreal ie = EaseOut((m_overlay_t - i * 0.05) / 0.7);
    const QRectF r(64 * k - (1 - ie) * 40 * k, y, 572 * k, 62 * k);
    const bool active = i == m_menu_index;
    AddHit(r, [this, i] {
      m_menu_index = i;
      HandleAction(Action::Accept);
    });
    painter.setOpacity(e * ie);
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(ACCENT);
      painter.drawRoundedRect(r, 16 * k, 16 * k);
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(r.right() - 24 * k - 36 * k, r.center().y() - 18 * k, 36 * k, 36 * k));
    }
    painter.setFont(Font(false, int(24 * k), active ? 600 : 500));
    painter.setPen(active ? BG : (i == COUNT - 1 ? DANGER : TEXT_MAIN));
    painter.drawText(r.adjusted(28 * k, 0, -80 * k, 0), Qt::AlignVCenter, items[i]);
    y += 68 * k;
  }
  painter.setOpacity(e);

  const qreal icon = 36 * k;
  const qreal hy = height() - 80 * k - icon;
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  DrawIcon(painter, QStringLiteral("D-Pad-U"), QRectF(64 * k, hy, icon, icon));
  DrawIcon(painter, QStringLiteral("D-Pad-D"), QRectF(64 * k + icon + 4 * k, hy, icon, icon));
  painter.drawText(QRectF(64 * k + 2 * icon + 16 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Choisir"));
  DrawIcon(painter, QStringLiteral("A"), QRectF(300 * k, hy, icon, icon));
  painter.drawText(QRectF(300 * k + icon + 10 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Valider"));
  DrawIcon(painter, QStringLiteral("B"), QRectF(470 * k, hy, icon, icon));
  painter.drawText(QRectF(470 * k + icon + 10 * k, hy, 200 * k, icon), Qt::AlignVCenter,
                   tr("Retour"));
  painter.restore();
}

void BigPictureWindow::DrawDialog(QPainter& painter, const QString& title,
                                  const std::vector<std::pair<QString, QString>>& hints)
{
  m_hits.clear();
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.75 * e));
  painter.fillRect(rect(), shade);

  painter.save();
  const QPointF c = rect().center();
  painter.translate(c);
  const qreal s = 0.92 + 0.08 * e;
  painter.scale(s, s);
  painter.translate(-c);
  painter.setOpacity(e);
  const QRectF box((width() - 760 * k) / 2, (height() - 280 * k) / 2, 760 * k, 280 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(SURFACE);
  painter.drawRoundedRect(box, 28 * k, 28 * k);

  painter.setFont(Font(true, int(40 * k), 700));
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(box.left(), box.top() + 50 * k, box.width(), 70 * k), Qt::AlignCenter,
                   title);

  qreal total = 0;
  for (const auto& [btn, label] : hints)
    total += QFontMetricsF(Font(false, int(22 * k), 500)).horizontalAdvance(label) + 120 * k;
  qreal x = box.center().x() - (total - 16 * k) / 2;
  for (size_t i = 0; i < hints.size(); ++i)
  {
    x += DrawPillButton(painter, x, box.bottom() - 110 * k, hints[i].first, hints[i].second,
                        i == 0) +
         16 * k;
  }
  painter.restore();
}

void BigPictureWindow::DrawPause(QPainter& painter)
{
  m_hits.clear();  // the menu covers the screen under it
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_overlay_t);

  // The game stays visible behind a dark veil. Windows: the window is translucent over the
  // real game. Elsewhere there may be no compositor (gamescope, bare X11): the paused
  // picture is drawn here.
#ifndef _WIN32
  if (!m_pause_bg.isNull())
  {
    painter.fillRect(rect(), Qt::black);
    const QSizeF fit = QSizeF(m_pause_bg.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
    painter.drawPixmap(QRectF((width() - fit.width()) / 2, (height() - fit.height()) / 2,
                              fit.width(), fit.height()),
                       m_pause_bg, QRectF(m_pause_bg.rect()));
  }
#endif
  QColor shade(9, 7, 20);
  shade.setAlphaF(static_cast<float>(0.72 * e));
  painter.fillRect(rect(), shade);

  if (m_pause_settings && m_quick)
  {
    // quick settings: a panel on the right, the game stays visible
    const QRectF panel(width() - 900 * k, 0, 900 * k, height());
    painter.fillRect(panel, QColor(19, 17, 36, 245));
    DrawSettings(painter, 190 * k);
    return;
  }
  if (m_pause_settings)
  {
    QColor deep(13, 11, 26);
    deep.setAlphaF(0.94f);
    painter.fillRect(rect(), deep);
    DrawSettings(painter, 190 * k);
    return;
  }

  painter.save();
  painter.translate(-(1 - e) * 120 * k, 0);
  painter.setOpacity(e);
  painter.fillRect(QRectF(0, 0, 700 * k, height()), QColor(23, 20, 43, 240));

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(64 * k, 80 * k, 600 * k, 30 * k), Qt::AlignVCenter,
                   tr("JEU EN PAUSE"));
  QFont title = Font(true, int(44 * k), 700);
  title.setLetterSpacing(QFont::AbsoluteSpacing, -1 * k);
  painter.setFont(title);
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(64 * k, 116 * k, 572 * k, 120 * k),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                   m_running_entry.title.isEmpty() ? tr("Jeu en cours") : m_running_entry.title);

  const std::vector<int> items = PauseItems();
  qreal y = 280 * k;
  for (int i = 0; i < static_cast<int>(items.size()); ++i)
  {
    QString text;
    switch (items[i])
    {
    case PAUSE_RESUME:
      text = tr("Reprendre");
      break;
    case PAUSE_SAVE:
      text = tr("Sauvegarder l'état");
      break;
    case PAUSE_LOAD:
      text = tr("Charger un état");
      break;
    case PAUSE_SETTINGS:
      text = tr("Tous les réglages");
      break;
    case PAUSE_QUICK:
      text = tr("Réglages rapides");
      break;
    case PAUSE_RESET:
      text = tr("Redémarrer le jeu");
      break;
    case PAUSE_SCREENSHOT:
      text = tr("Capture d'écran");
      break;
    case PAUSE_QUIT:
      text = tr("Quitter le jeu");
      break;
    default:
      break;
    }
    if (items[i] == PAUSE_QUIT)
    {
      painter.fillRect(QRectF(64 * k, y + 2 * k, 572 * k, 1 * k), LINE);
      y += 16 * k;
    }
    const qreal ie = EaseOut((m_overlay_t - i * 0.05) / 0.7);
    const QRectF r(64 * k - (1 - ie) * 40 * k, y, 572 * k, 74 * k);
    const bool active = i == m_pause_index;
    AddHit(r, [this, i] {
      m_pause_index = i;
      HandleAction(Action::Accept);
    });
    painter.setOpacity(e * ie);
    if (active)
    {
      painter.setPen(Qt::NoPen);
      painter.setBrush(TEXT_MAIN);
      painter.drawRoundedRect(r, 16 * k, 16 * k);
    }
    painter.setFont(Font(false, int(25 * k), active ? 600 : 500));
    painter.setPen(active ? BG : (items[i] == PAUSE_QUIT ? DANGER : TEXT_MAIN));
    painter.drawText(r.adjusted(28 * k, 0, 0, 0), Qt::AlignVCenter, text);
    if (active && (items[i] == PAUSE_SAVE || items[i] == PAUSE_LOAD))
    {
      DrawIcon(painter, QStringLiteral("D-Pad-L"),
               QRectF(r.right() - 150 * k, r.center().y() - 17 * k, 34 * k, 34 * k));
      painter.drawText(QRectF(r.right() - 114 * k, r.top(), 50 * k, r.height()), Qt::AlignCenter,
                       QString::number(m_slot));
      DrawIcon(painter, QStringLiteral("D-Pad-R"),
               QRectF(r.right() - 62 * k, r.center().y() - 17 * k, 34 * k, 34 * k));
    }
    else if (active)
    {
      DrawIcon(painter, QStringLiteral("A"),
               QRectF(r.right() - 24 * k - 36 * k, r.center().y() - 18 * k, 36 * k, 36 * k));
    }
    y += 80 * k;
  }
  painter.setOpacity(e);
  painter.restore();

  // Save slots
  painter.save();
  painter.setOpacity(e);
  const qreal sx = 780 * k;
  const qreal sw = width() - sx - 80 * k;
  painter.setFont(Font(true, int(30 * k), 600));
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(sx, 80 * k, sw, 44 * k), Qt::AlignVCenter, tr("États sauvegardés"));
  const qreal gap = 22 * k;
  const qreal cw = (sw - gap) / 2;
  const qreal ch = 150 * k;
  for (int s = 1; s <= SLOT_COUNT; ++s)
  {
    const int col = (s - 1) % 2, row = (s - 1) / 2;
    const qreal ce = EaseOut((m_overlay_t - 0.1 - s * 0.03) / 0.6);
    const QRectF r(sx + col * (cw + gap), 150 * k + row * (ch + gap) + (1 - ce) * 20 * k, cw, ch);
    const bool current = s == m_slot;
    AddHit(r, [this, s] {
      if (m_slot != s)
        m_audio->Play(Sound::Move);
      m_slot = s;
    });
    painter.setOpacity(e * ce);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(23, 20, 43, 235));
    painter.drawRoundedRect(r, 18 * k, 18 * k);
    if (current)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(TEXT_MAIN, 3.5 * k));
      painter.drawRoundedRect(r.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 20 * k, 20 * k);
    }
    u64 when = 0;
    {
      std::filesystem::path state_path;
      if (CoreGetSaveStatePath(s, state_path))
      {
        const QFileInfo info(QString::fromStdWString(state_path.wstring()));
        if (info.exists())
          when = static_cast<u64>(info.lastModified().toSecsSinceEpoch());
      }
    }
    // Thumbnail on the left of the card, with the game's proportions (4:3 or 16:9)
    const QRectF tr_(r.left() + 12 * k, r.top() + 12 * k, (ch - 24 * k) * m_game_aspect,
                     ch - 24 * k);
    QPainterPath tclip;
    tclip.addRoundedRect(tr_, 10 * k, 10 * k);
    painter.save();
    painter.setClipPath(tclip, Qt::IntersectClip);
    if (when != 0 && !m_slot_thumbs[s].isNull())
    {
      // The capture is the game's picture: shown at the game's proportions
      painter.drawPixmap(tr_, m_slot_thumbs[s], CropToFill(QRectF(m_slot_thumbs[s].rect()), tr_));
    }
    else
    {
      painter.fillRect(tr_, SURFACE_DEEP);
      painter.setFont(Font(true, int(40 * k), 700));
      painter.setPen(current ? TEXT_MAIN : TEXT_DIM);
      painter.drawText(tr_, Qt::AlignCenter, QString::number(s));
    }
    painter.restore();
    const qreal text_x = tr_.right() + 18 * k;
    painter.setFont(Font(false, int(22 * k), 600));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(text_x, r.top() + 26 * k, r.right() - text_x - 10 * k, 34 * k),
                     Qt::AlignVCenter, tr("Emplacement %1").arg(s));
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(text_x, r.top() + 64 * k, r.right() - text_x - 10 * k, 34 * k),
                     Qt::AlignVCenter,
                     when == 0 ? tr("Libre") :
                                 QDateTime::fromSecsSinceEpoch(static_cast<qint64>(when))
                                     .toString(QStringLiteral("dd/MM/yyyy  HH:mm")));
  }
  painter.restore();

  DrawHints(painter, {}, {{QStringLiteral("A"), tr("Valider")},
                          {QStringLiteral("B"), tr("Reprendre")}});
}

// ================================================================== controller setup









// ================================================================== settings sources

std::vector<BigPictureSettingCategory>& BigPictureWindow::Cats()
{
  if (m_mode == Mode::GameSettings)
    return m_game_settings;
  if (m_pause_settings && m_quick)
    return m_quick_settings;
  return m_settings;
}



// ================================================================== remap one control






// ================================================================== stick calibration





// ================================================================== memory card manager





// ================================================================== controllers






void BigPictureWindow::Notify(const QString& text)
{
  const bool over_game = m_mode == Mode::InGame || !isVisible();
  if (!over_game)
  {
    Toast(text);
    return;
  }
  // Over the game: a small click-through window, top right.
  QScreen* screen = windowHandle() ? windowHandle()->screen() : QGuiApplication::primaryScreen();
  if (!screen)
    return;
  const QRect g = screen->geometry();
  const qreal k = g.height() / 1080.0;
  m_notify_text = text;
  m_notify_t = 0;
  QFont font(m_text_family);
  font.setPixelSize(int(64 * k * 0.34));
  font.setWeight(QFont::DemiBold);
  const int w = int(QFontMetricsF(font).horizontalAdvance(text) + 140 * k);
  const int h = int(80 * k);
  m_notifier->setGeometry(g.right() - w - int(40 * k), g.top() + int(40 * k), w, h);
  m_notifier->show();
  m_notifier->raise();
  if (!m_notify_timer)
  {
    m_notify_timer = new QTimer(this);
    m_notify_timer->setInterval(16);
    connect(m_notify_timer, &QTimer::timeout, this, [this] {
      m_notify_t += 0.016;
      if (m_notify_t >= 3.0)
      {
        m_notify_timer->stop();
        m_notifier->hide();
        return;
      }
      m_notifier->update();
    });
  }
  m_notify_timer->start();
}



// ================================================================== updates


// ================================================================== GameCube intro


// ================================================================== USB driver (no Zadig)



// ================================================================== launch, resume, sorting

std::vector<int> BigPictureWindow::HeroButtons(const Entry& entry) const
{
  if (HasResume(entry))
    return {HERO_RESUME, HERO_NEW, HERO_SETTINGS, HERO_FAVORITE};
  return {HERO_PLAY, HERO_SETTINGS, HERO_FAVORITE};
}

void BigPictureWindow::ActivateHero(int button)
{
  const Entry* sel = Selected();
  if (!sel)
    return;
  switch (button)
  {
  case HERO_RESUME:
    Launch(*sel, 0, true);
    break;
  case HERO_PLAY:
  case HERO_NEW:
    StartNewGame(*sel);
    break;
  case HERO_SETTINGS:
    m_audio->Play(Sound::Confirm);
    BeginTransition(1);
    m_tab = Tab::Settings;
    m_settings_cat = 0;
    for (size_t i = 0; i < m_settings.size(); ++i)
    {
      if (m_settings[i].name == tr("Graphismes"))
        m_settings_cat = static_cast<int>(i);
    }
    m_settings_in_items = false;
    break;
  case HERO_FAVORITE:
    ToggleFavorite();
    break;
  default:
    break;
  }
}

void BigPictureWindow::StartNewGame(const Entry& entry)
{
  // Multi-disc games start on disc 1: the game asks for the next one and Dolphin swaps it.
  Launch(entry, 0, false);
}

void BigPictureWindow::Launch(const Entry& entry, int disc, bool resume)
{
  const std::string id = entry.game->GetGameID();
  if (resume)
  {
    disc = ManetteQSettings()
               .value(QStringLiteral("resume_disc/") + QString::fromStdString(id), 0)
               .toInt();
  }
  disc = std::clamp(disc, 0, std::max(0, static_cast<int>(entry.discs.size()) - 1));
  const QString path = entry.discs.isEmpty() ? entry.path : entry.discs[disc];
  const QString state = resume ? ResumeStatePath(id) : QString();

  m_audio->Play(Sound::Launch);
  m_pending_state = state;
  ManetteQSettings().setValue(LastPlayedKey(entry.path), QDateTime::currentSecsSinceEpoch());
  m_running_entry = entry;
  m_disc = disc;
  m_hero_focus = false;
  setCursor(Qt::BlankCursor);
  m_audio->StopMusic();
  BeginTransition(0);
  m_mode = Mode::Launching;
  m_fade_in = 1;
  // Let the select sound play before the game takes over.
  QTimer::singleShot(350, this, [this, path, state] { emit LaunchRequested(path, state); });
}

QString BigPictureWindow::ResumeStatePath(const std::string& game_id) const
{
  return ManetteDataDir(QStringLiteral("Reprise")) + QStringLiteral("/") +
         QString::fromStdString(game_id) + QStringLiteral(".st");
}

QString BigPictureWindow::ResumeShotPath(const std::string& game_id) const
{
  return ManetteDataDir(QStringLiteral("Reprise")) + QStringLiteral("/") +
         QString::fromStdString(game_id) + QStringLiteral(".png");
}

bool BigPictureWindow::HasResume(const Entry& entry) const
{
  if (!entry.game ||
      !ManetteQSettings().value(QStringLiteral("resume"), true).toBool())
    return false;
  const QString id = QString::fromStdString(entry.game->GetGameID());
  if (id.isEmpty())
    return false;
  auto it = m_resume_known.find(id);
  if (it == m_resume_known.end())
  {
    // the resume point must have been made with this very file
    bool ok = QFileInfo::exists(ResumeStatePath(id.toStdString()));
    if (ok)
    {
      QFile owner(ResumeStatePath(id.toStdString()) + QStringLiteral(".rom"));
      ok = owner.open(QIODevice::ReadOnly) &&
           QString::fromUtf8(owner.readAll()).trimmed() == entry.path;
    }
    it = m_resume_known.insert(id, ok);
  }
  return it.value();
}

const QPixmap& BigPictureWindow::ResumeShot(const Entry& entry)
{
  const QString path = ResumeShotPath(entry.game->GetGameID());
  if (path != m_resume_shot_path)
  {
    m_resume_shot_path = path;
    m_resume_shot = QPixmap(path);
  }
  return m_resume_shot;
}

void BigPictureWindow::SaveResume()
{
  if (!m_running_entry.game || !(CoreIsEmulationRunning() || CoreIsEmulationPaused()) ||
      !ManetteQSettings().value(QStringLiteral("resume"), true).toBool())
    return;
  const std::string id = m_running_entry.game->GetGameID();
  if (id.empty())
    return;
  // Written by the emulation thread at its next frame: let it run behind the black veil.
  QFile::remove(ResumeStatePath(id));
  // Asked while the game is paused, written by the emulation thread at its next frame.
  if (CoreSaveState(std::filesystem::path(ResumeStatePath(id).toStdWString())))
  {
    // the game is only stopped once the file is fully written
    m_resume_wait_path = ResumeStatePath(id);
    m_resume_wait_since = m_clock.elapsed();
    m_resume_wait_size = -1;
  }
  if (CoreIsEmulationPaused())
    CoreResumeEmulation();
  {
    QFile owner(ResumeStatePath(id) + QStringLiteral(".rom"));
    if (owner.open(QIODevice::WriteOnly | QIODevice::Truncate))
      owner.write(m_running_entry.path.toUtf8());
  }
  const QString shot = ResumeShotPath(id);
  QFile::remove(shot);
  QFile::copy(PauseShotPath(), shot);
  m_resume_known.clear();
  m_resume_shot_path.clear();
}

void BigPictureWindow::CycleSort()
{
  if (m_tab == Tab::Recent || m_tab == Tab::Settings)
  {
    m_audio->Play(Sound::Error);
    return;
  }
  auto& settings = ManetteQSettings();
  const int sort = (settings.value(QStringLiteral("sort"), 0).toInt() + 1) % 3;
  settings.setValue(QStringLiteral("sort"), sort);
  m_audio->Play(Sound::Toggle);
  BeginTransition(0);
  ApplyTab();
}

void BigPictureWindow::DrawResumeCard(QPainter& painter, const Entry& sel, const QRectF& r)
{
  const qreal k = height() / 1080.0;
  const qreal e = EaseOut(m_hero_t);
  painter.save();
  painter.setOpacity(e);
  QPainterPath clip;
  clip.addRoundedRect(r, 26 * k, 26 * k);

  // shadow
  painter.setPen(Qt::NoPen);
  for (int i = 1; i <= 4; ++i)
  {
    painter.setBrush(QColor(0, 0, 0, 22));
    painter.drawRoundedRect(r.adjusted(-i * 4 * k, -i * 2 * k + 10 * k, i * 4 * k, i * 6 * k),
                            (26 + i * 4) * k, (26 + i * 4) * k);
  }

  painter.setClipPath(clip);
  const QPixmap& shot = ResumeShot(sel);
  if (!shot.isNull())
  {
    // The card has the proportions of the picture: the whole screen of the game
    painter.drawPixmap(r, shot, QRectF(shot.rect()));
  }
  else
  {
    painter.fillRect(r, SURFACE);
  }
  QLinearGradient shade(r.left(), r.bottom() - 180 * k, r.left(), r.bottom());
  shade.setColorAt(0, QColor(0, 0, 0, 0));
  shade.setColorAt(1, QColor(8, 4, 2, 235));
  painter.fillRect(r, shade);
  painter.setClipping(false);
  painter.setPen(QPen(LINE, 1.5 * k));
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(clip);

  const auto tag = [&](const QString& text, bool left, QColor color) {
    const QFont f = Font(false, int(14 * k), 700);
    QFont spaced = f;
    spaced.setLetterSpacing(QFont::AbsoluteSpacing, 1 * k);
    const qreal tw = QFontMetricsF(spaced).horizontalAdvance(text) + 28 * k;
    const QRectF t(left ? r.left() + 20 * k : r.right() - 20 * k - tw, r.top() + 20 * k, tw,
                   34 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(10, 5, 2, 190));
    painter.drawRoundedRect(t, 11 * k, 11 * k);
    painter.setFont(spaced);
    painter.setPen(color);
    painter.drawText(t, Qt::AlignCenter, text);
  };
  tag(tr("●  REPRISE AUTOMATIQUE"), true, QColor(255, 246, 236));

  painter.setFont(Font(true, int(28 * k), 700));
  painter.setPen(QColor(255, 246, 236));
  painter.drawText(QRectF(r.left() + 28 * k, r.bottom() - 92 * k, r.width() - 56 * k, 40 * k),
                   Qt::AlignVCenter, tr("Reprends là où tu t'étais arrêté"));
  const QDateTime when = QFileInfo(ResumeStatePath(sel.game->GetGameID())).lastModified();
  const qint64 days = when.date().daysTo(QDate::currentDate());
  const QString day = days == 0 ? tr("Aujourd'hui") :
                      days == 1 ? tr("Hier") :
                                  QLocale().toString(when.date(), QStringLiteral("d MMMM"));
  painter.setFont(Font(false, int(17 * k), 500));
  painter.setPen(QColor(232, 200, 168));
  painter.drawText(QRectF(r.left() + 28 * k, r.bottom() - 52 * k, r.width() - 56 * k, 28 * k),
                   Qt::AlignVCenter,
                   tr("%1 à %2 · Sauvegarde automatique").arg(day, when.toString(QStringLiteral("HH:mm"))));
  painter.restore();
}










void BigPictureWindow::DrawDpadDot(QPainter& painter, QPointF p, qreal r)
{
  // Bright yellow with a soft glow: readable on the white cross and on the accent colour
  QRadialGradient glow(p, r * 2.4);
  glow.setColorAt(0, QColor(255, 214, 40, 200));
  glow.setColorAt(1, QColor(255, 214, 40, 0));
  painter.setPen(Qt::NoPen);
  painter.setBrush(glow);
  painter.drawEllipse(p, r * 2.4, r * 2.4);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(255, 214, 40));
  painter.drawEllipse(p, r, r);
  painter.setBrush(QColor(255, 250, 220));
  painter.drawEllipse(p, r * 0.45, r * 0.45);
}


// ================================================================== sleep





// ================================================================== mouse

void BigPictureWindow::AddHit(const QRectF& rect, std::function<void()> click)
{
  m_hits.push_back({rect, [click = std::move(click)](QPointF) { click(); }});
}

void BigPictureWindow::AddHitAt(const QRectF& rect, std::function<void(QPointF)> click)
{
  m_hits.push_back({rect, std::move(click)});
}

void BigPictureWindow::ClickEntry(int index)
{
  if (m_mode != Mode::Library || index < 0 || index >= static_cast<int>(m_entries.size()))
    return;
  m_hero_focus = false;
  if (index == m_selected)
    HandleAction(Action::Accept);
  else
    SetSelected(index);
}

void BigPictureWindow::mouseMoveEvent(QMouseEvent* event)
{
  QWidget::mouseMoveEvent(event);
  if (m_mode == Mode::InGame || m_mode == Mode::Launching)
    return;  // never over a game
  if (cursor().shape() != Qt::ArrowCursor)
    setCursor(Qt::ArrowCursor);
  m_cursor_timer->start();
}

void BigPictureWindow::mousePressEvent(QMouseEvent* event)
{
  if (m_mode == Mode::InGame || m_mode == Mode::Launching || m_mode == Mode::Intro)
    return;
  setCursor(Qt::ArrowCursor);
  m_cursor_timer->start();
  if (event->button() == Qt::RightButton || event->button() == Qt::BackButton)
  {
    // Like Esc (and B): back, cancel, leave a tester
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    keyPressEvent(&esc);
    return;
  }
  if (event->button() == Qt::MiddleButton)
  {
    HandleAction(Action::Menu);
    return;
  }
  if (event->button() != Qt::LeftButton)
    return;
  const QPointF pos = event->position();
  for (auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
  {
    if (it->rect.contains(pos))
    {
      const auto click = it->click;  // the list may be rebuilt by the click
      click(pos);
      update();
      return;
    }
  }
}

void BigPictureWindow::wheelEvent(QWheelEvent* event)
{
  if (m_mode == Mode::InGame || m_mode == Mode::Launching)
    return;
  const QPoint d = event->angleDelta();
  const int delta = std::abs(d.y()) >= std::abs(d.x()) ? d.y() : -d.x();
  m_wheel_accum += delta;
  // The covers shelf scrolls sideways; everything else up and down
  const bool sideways = m_mode == Mode::Library && m_tab != Tab::Settings &&
                        m_view != Prefs::View::List && !m_settings_in_items;
  while (std::abs(m_wheel_accum) >= 120)
  {
    const bool back = m_wheel_accum > 0;
    m_wheel_accum += back ? -120 : 120;
    HandleAction(sideways ? (back ? Action::Left : Action::Right) :
                            (back ? Action::Up : Action::Down));
  }
  event->accept();
}

// ================================================================== fast scrolling

QChar BigPictureWindow::InitialOf(const Entry& e) const
{
  for (const QChar ch : e.title)
  {
    if (ch.isLetter())
      return ch.toUpper().decompositionTag() == QChar::NoDecomposition ?
                 ch.toUpper() :
                 ch.toUpper().decomposition().at(0);
    if (ch.isDigit())
      return QLatin1Char('#');
  }
  return QLatin1Char('#');
}

void BigPictureWindow::JumpLetter(int dir)
{
  const int count = static_cast<int>(m_entries.size());
  const int sort = ManetteQSettings().value(QStringLiteral("sort"), 0).toInt();
  int target = m_selected;
  if (sort == 0)
  {
    // Sorted by name: the first game of the next (or previous) letter
    const QChar cur = InitialOf(m_entries[m_selected]);
    if (dir > 0)
    {
      target = m_selected;
      while (target < count - 1 && InitialOf(m_entries[target]) == cur)
        ++target;
    }
    else
    {
      // Start of this letter; if already there, start of the previous one
      int start = m_selected;
      while (start > 0 && InitialOf(m_entries[start - 1]) == cur)
        --start;
      if (start == m_selected && start > 0)
      {
        const QChar prev = InitialOf(m_entries[start - 1]);
        start -= 1;
        while (start > 0 && InitialOf(m_entries[start - 1]) == prev)
          --start;
      }
      target = start;
    }
  }
  else
  {
    target = std::clamp(m_selected + dir * 10, 0, count - 1);
  }
  if (target == m_selected)
    return;
  m_hero_focus = false;
  SetSelected(target);
  m_jump_letter = sort == 0 ? QString(InitialOf(m_entries[target])) :
                              QStringLiteral("%1").arg(target + 1);
  m_jump_shown = m_clock.elapsed();
}

void BigPictureWindow::DrawJumpLetter(QPainter& painter)
{
  if (m_jump_letter.isEmpty())
    return;
  const qint64 age = m_clock.elapsed() - m_jump_shown;
  if (age > 900)
    return;
  const qreal k = height() / 1080.0;
  const qreal a = age < 600 ? 1.0 : 1.0 - (age - 600) / 300.0;
  painter.save();
  painter.setOpacity(a);
  const QRectF r(width() / 2.0 - 90 * k, height() / 2.0 - 90 * k, 180 * k, 180 * k);
  painter.setPen(Qt::NoPen);
  painter.setBrush(QColor(10, 8, 20, 210));
  painter.drawRoundedRect(r, 36 * k, 36 * k);
  painter.setFont(Font(true, int(96 * k), 700));
  painter.setPen(TEXT_MAIN);
  painter.drawText(r, Qt::AlignCenter, m_jump_letter);
  painter.restore();
  update();
}

// ================================================================== controller diagnostic


// ================================================================== screenshot gallery

void BigPictureWindow::OpenGallery()
{
  m_shots.clear();
  m_shot_thumbs.clear();
  m_shot_full_path.clear();
  m_shot_full = {};
  std::vector<std::pair<qint64, QString>> found;
  QDirIterator it(QString::fromStdWString(CoreGetScreenshotDirectory().wstring()),
                  {QStringLiteral("*.png"), QStringLiteral("*.jpg")}, QDir::Files,
                  QDirIterator::Subdirectories);
  while (it.hasNext())
  {
    it.next();
    const QFileInfo info = it.fileInfo();
    if (info.fileName().startsWith(QStringLiteral("bigpicture_")))
      continue;  // the pause menu's background
    found.emplace_back(info.lastModified().toSecsSinceEpoch(), info.filePath());
  }
  std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (auto& [when, path] : found)
    m_shots.push_back(std::move(path));
  m_shot_index = 0;
  m_shot_view = false;
  m_shot_delete_armed = false;
  BeginTransition(0);
  m_mode = Mode::Gallery;
}

QString BigPictureWindow::ShotGameTitle(const QString& path) const
{
  // "<game> 2026-11-23 10-00-00.png" (pause menu) or "<game>-12.png" (mGBA)
  QString name = QFileInfo(path).completeBaseName();
  name.remove(QRegularExpression(QStringLiteral("\\s\\d{4}-\\d\\d-\\d\\d.*$")));
  name.remove(QRegularExpression(QStringLiteral("-\\d+$")));
  return CleanTitle(name);
}

void BigPictureWindow::HandleGallery(Action action)
{
  const int count = static_cast<int>(m_shots.size());
  constexpr int COLS = 4;
  const auto move = [&](int delta) {
    if (count == 0)
      return;
    const int next = std::clamp(m_shot_index + delta, 0, count - 1);
    if (next != m_shot_index)
    {
      m_shot_index = next;
      m_shot_delete_armed = false;
      m_audio->Play(Sound::Move);
    }
  };
  switch (action)
  {
  case Action::Left:
    move(-1);
    break;
  case Action::Right:
    move(1);
    break;
  case Action::Up:
    move(m_shot_view ? -1 : -COLS);
    break;
  case Action::Down:
    move(m_shot_view ? 1 : COLS);
    break;
  case Action::Accept:
    if (count > 0 && !m_shot_view)
    {
      m_shot_view = true;
      m_audio->Play(Sound::Confirm);
    }
    break;
  case Action::Options:
  {
    if (count == 0)
      break;
    if (!m_shot_delete_armed)
    {
      m_shot_delete_armed = true;
      m_audio->Play(Sound::MenuOpen);
      Toast(tr("Appuie encore sur X pour supprimer cette capture"));
      break;
    }
    const QString path = m_shots[m_shot_index];
    if (QFile::remove(path))
    {
      m_audio->Play(Sound::Erase);
      Toast(tr("Capture supprimée"));
      m_shots.erase(m_shots.begin() + m_shot_index);
      m_shot_thumbs.erase(path);
      m_shot_index = std::clamp(m_shot_index, 0, std::max(0, int(m_shots.size()) - 1));
      if (m_shots.empty())
        m_shot_view = false;
    }
    else
    {
      m_audio->Play(Sound::Error);
      Toast(tr("Suppression impossible"));
    }
    m_shot_delete_armed = false;
    break;
  }
  case Action::Favorite:
    if (count > 0)
    {
      QDesktopServices::openUrl(
          QUrl::fromLocalFile(QFileInfo(m_shots[m_shot_index]).absolutePath()));
    }
    break;
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    m_shot_delete_armed = false;
    if (m_shot_view)
    {
      m_shot_view = false;
      break;
    }
    BeginTransition(0);
    m_mode = Mode::Library;
    break;
  default:
    break;
  }
}

void BigPictureWindow::DrawGallery(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const int count = static_cast<int>(m_shots.size());
  if (m_shot_view && count > 0)
  {
    const QString& path = m_shots[m_shot_index];
    if (path != m_shot_full_path)
    {
      m_shot_full_path = path;
      m_shot_full = QPixmap(path);
    }
    if (!m_shot_full.isNull())
    {
      const QSize sz = m_shot_full.size().scaled(size(), Qt::KeepAspectRatio);
      const QRectF r((width() - sz.width()) / 2.0, (height() - sz.height()) / 2.0, sz.width(),
                     sz.height());
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.drawPixmap(r, m_shot_full, m_shot_full.rect());
    }
    // Caption on a shade at the top
    QLinearGradient shade(0, 0, 0, 150 * k);
    shade.setColorAt(0, QColor(0, 0, 0, 200));
    shade.setColorAt(1, QColor(0, 0, 0, 0));
    painter.fillRect(QRectF(0, 0, width(), 150 * k), shade);
    painter.setFont(Font(true, int(32 * k), 700));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(80 * k, 30 * k, width() - 160 * k, 48 * k), Qt::AlignVCenter,
                     ShotGameTitle(path));
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(80 * k, 78 * k, width() - 160 * k, 30 * k), Qt::AlignVCenter,
                     tr("%1   ·   %2 / %3")
                         .arg(QLocale().toString(QFileInfo(path).lastModified(),
                                                 QStringLiteral("d MMMM yyyy, HH:mm")))
                         .arg(m_shot_index + 1)
                         .arg(count));
    QLinearGradient bottom(0, height() - 130 * k, 0, height());
    bottom.setColorAt(0, QColor(0, 0, 0, 0));
    bottom.setColorAt(1, QColor(0, 0, 0, 200));
    painter.fillRect(QRectF(0, height() - 130 * k, width(), 130 * k), bottom);
    DrawHints(painter, {{QStringLiteral("D-Pad-L"), tr("Précédente")},
                        {QStringLiteral("D-Pad-R"), tr("Suivante")}},
              {{QStringLiteral("X"), m_shot_delete_armed ? tr("Confirmer") : tr("Supprimer")},
               {QStringLiteral("B"), tr("Retour")}});
    return;
  }

  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("GALERIE DE CAPTURES · %1").arg(count));
  if (count == 0)
  {
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(0, 400 * k, width(), 60 * k), Qt::AlignCenter,
                     tr("Aucune capture pour l'instant"));
    painter.setFont(Font(false, int(22 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(0, 470 * k, width(), 40 * k), Qt::AlignCenter,
                     tr("En jeu : menu › Capture d'écran"));
    DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
    return;
  }

  constexpr int COLS = 4;
  const qreal gx = 80 * k, gy = 220 * k, gap = 24 * k;
  const qreal cw = (width() - 2 * gx - (COLS - 1) * gap) / COLS;
  const qreal ch = cw * 9 / 16;
  const qreal row_h = ch + 56 * k;
  const int rows = std::max(1, int((height() - gy - 120 * k) / row_h));
  const int sel_row = m_shot_index / COLS;
  const int total_rows = (count + COLS - 1) / COLS;
  const int first_row = std::clamp(sel_row - rows / 2, 0, std::max(0, total_rows - rows));
  int loaded = 0;
  for (int i = first_row * COLS; i < std::min(count, (first_row + rows) * COLS); ++i)
  {
    const int col = i % COLS, row = i / COLS - first_row;
    const QRectF r(gx + col * (cw + gap), gy + row * row_h, cw, ch);
    const QString& path = m_shots[i];
    auto it = m_shot_thumbs.find(path);
    if (it == m_shot_thumbs.end() && loaded < 2)
    {
      // A few thumbnails per frame, the next ones on the following frames
      QImageReader reader(path);
      const QSize full = reader.size();
      if (full.isValid())
        reader.setScaledSize(full.scaled(int(cw), int(ch), Qt::KeepAspectRatioByExpanding));
      it = m_shot_thumbs.emplace(path, QPixmap::fromImage(reader.read())).first;
      ++loaded;
    }
    QPainterPath clip;
    clip.addRoundedRect(r, 14 * k, 14 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawPath(clip);
    if (it != m_shot_thumbs.end() && !it->second.isNull())
    {
      painter.save();
      painter.setClipPath(clip);
      const QPixmap& pm = it->second;
      const QSizeF s = QSizeF(pm.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
      painter.drawPixmap(QRectF(r.center().x() - s.width() / 2, r.center().y() - s.height() / 2,
                                s.width(), s.height()),
                         pm, pm.rect());
      painter.restore();
    }
    const bool active = i == m_shot_index;
    if (active)
    {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(ACCENT, 5 * k));
      painter.drawRoundedRect(r.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 17 * k, 17 * k);
    }
    painter.setFont(Font(false, int(18 * k), active ? 600 : 400));
    painter.setPen(active ? TEXT_MAIN : TEXT_SOFT);
    painter.drawText(QRectF(r.left(), r.bottom() + 8 * k, r.width(), 30 * k), Qt::AlignVCenter,
                     QFontMetricsF(painter.font())
                         .elidedText(ShotGameTitle(path), Qt::ElideRight, r.width()));
    AddHit(r, [this, i] {
      if (m_shot_index == i)
        HandleGallery(Action::Accept);
      else
      {
        m_shot_index = i;
        m_shot_delete_armed = false;
        m_audio->Play(Sound::Move);
      }
    });
  }
  if (loaded > 0)
    update();
  DrawHints(painter, {{QStringLiteral("A"), tr("Voir")}, {QStringLiteral("Y"), tr("Ouvrir le dossier")}},
            {{QStringLiteral("X"), m_shot_delete_armed ? tr("Confirmer") : tr("Supprimer")},
             {QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== statistics

void BigPictureWindow::OpenStats()
{
  TimePlayed played;
  played.Reload();
  const QSettings& settings = ManetteQSettings();
  m_stats_top.clear();
  m_stats_recent.clear();
  m_stats_total_min = 0;
  m_stats_played = 0;
  std::set<std::string> seen;  // multi-disc games share one ID
  for (const Entry& e : m_all)
  {
    if (!e.game)
      continue;
    const std::string id = e.game->GetGameID();
    const qint64 minutes =
        std::chrono::duration_cast<std::chrono::minutes>(played.GetTimePlayed(id)).count();
    const qint64 last = settings.value(LastPlayedKey(e.path), 0).toLongLong();
    if (!seen.insert(id).second)
      continue;
    if (minutes > 0)
      m_stats_top.emplace_back(e, minutes);
    if (last > 0)
      m_stats_recent.emplace_back(e, last);
    if (minutes > 0 || last > 0)
      ++m_stats_played;
    m_stats_total_min += minutes;
  }
  const auto by_value = [](const auto& a, const auto& b) { return a.second > b.second; };
  std::sort(m_stats_top.begin(), m_stats_top.end(), by_value);
  std::sort(m_stats_recent.begin(), m_stats_recent.end(), by_value);
  if (m_stats_top.size() > 7)
    m_stats_top.resize(7);
  if (m_stats_recent.size() > 7)
    m_stats_recent.resize(7);
  BeginTransition(0);
  m_mode = Mode::Stats;
}

void BigPictureWindow::HandleStats(Action action)
{
  if (action == Action::Back || action == Action::Menu || action == Action::Accept)
  {
    m_audio->Play(Sound::Back);
    BeginTransition(0);
    m_mode = Mode::Library;
  }
}

void BigPictureWindow::DrawStats(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const auto duration = [this](qint64 minutes) {
    if (minutes >= 60)
      return tr("%1 h %2").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
    return tr("%1 min").arg(minutes);
  };
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 170 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("STATISTIQUES"));

  // Three big numbers
  const QString big[][2] = {
      {duration(m_stats_total_min), tr("de jeu au total")},
      {QString::number(m_stats_played), tr("jeux lancés")},
      {QString::number(m_all.size()), tr("jeux dans la bibliothèque")},
  };
  const qreal bw = (width() - 160 * k - 2 * 24 * k) / 3;
  for (int i = 0; i < 3; ++i)
  {
    const QRectF r(80 * k + i * (bw + 24 * k), 215 * k, bw, 130 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(SURFACE);
    painter.drawRoundedRect(r, 18 * k, 18 * k);
    painter.setFont(Font(true, int(46 * k), 700));
    painter.setPen(i == 0 ? ACCENT : TEXT_MAIN);
    painter.drawText(r.adjusted(28 * k, 14 * k, -28 * k, -56 * k), Qt::AlignLeft | Qt::AlignVCenter,
                     big[i][0]);
    painter.setFont(Font(false, int(20 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(r.adjusted(28 * k, 74 * k, -28 * k, -16 * k), Qt::AlignLeft | Qt::AlignVCenter,
                     big[i][1]);
  }

  const qreal col_w = (width() - 160 * k - 48 * k) / 2;
  const qreal top = 385 * k, row_h = 74 * k;
  for (int side = 0; side < 2; ++side)
  {
    const qreal x = 80 * k + side * (col_w + 48 * k);
    painter.setFont(label);
    painter.setPen(ACCENT_SOFT);
    painter.drawText(QRectF(x, top, col_w, 30 * k), Qt::AlignVCenter,
                     side == 0 ? tr("LES PLUS JOUÉS") : tr("DERNIÈRES PARTIES"));
    const auto& list = side == 0 ? m_stats_top : m_stats_recent;
    if (list.empty())
    {
      painter.setFont(Font(false, int(22 * k), 400));
      painter.setPen(TEXT_DIM);
      painter.drawText(QRectF(x, top + 44 * k, col_w, 40 * k), Qt::AlignVCenter,
                       tr("Rien pour l'instant"));
      continue;
    }
    const qint64 most = m_stats_top.empty() ? 1 : std::max<qint64>(1, m_stats_top.front().second);
    for (size_t i = 0; i < list.size(); ++i)
    {
      const auto& [entry, value] = list[i];
      const QRectF r(x, top + 44 * k + i * row_h, col_w, row_h - 10 * k);
      if (r.bottom() > height() - 110 * k)
        break;
      painter.setPen(Qt::NoPen);
      painter.setBrush(SURFACE);
      painter.drawRoundedRect(r, 14 * k, 14 * k);
      if (side == 0)
      {
        // Bar: share of the most played game
        QColor bar = ACCENT;
        bar.setAlpha(60);
        painter.setBrush(bar);
        painter.drawRoundedRect(QRectF(r.left(), r.top(), r.width() * value / most, r.height()),
                                14 * k, 14 * k);
      }
      const qreal cover_h = r.height() - 12 * k;
      const QPixmap cover = CoverFor(entry, QSize(int(cover_h * 0.72), int(cover_h)));
      qreal tx = r.left() + 18 * k;
      if (!cover.isNull())
      {
        painter.drawPixmap(QRectF(r.left() + 8 * k, r.top() + 6 * k, cover_h * 0.72, cover_h), cover,
                           cover.rect());
        tx = r.left() + 8 * k + cover_h * 0.72 + 14 * k;
      }
      const QString right = side == 0 ?
                                duration(value) :
                                QLocale().toString(QDateTime::fromSecsSinceEpoch(value),
                                                   QStringLiteral("d MMM, HH:mm"));
      painter.setFont(Font(false, int(20 * k), 500));
      const qreal rw = QFontMetricsF(painter.font()).horizontalAdvance(right) + 24 * k;
      painter.setPen(TEXT_SOFT);
      painter.drawText(QRectF(r.right() - rw, r.top(), rw - 18 * k, r.height()),
                       Qt::AlignVCenter | Qt::AlignRight, right);
      painter.setFont(Font(false, int(21 * k), 600));
      painter.setPen(TEXT_MAIN);
      painter.drawText(QRectF(tx, r.top(), r.right() - rw - tx, r.height()), Qt::AlignVCenter,
                       QFontMetricsF(painter.font())
                           .elidedText(entry.title, Qt::ElideRight, r.right() - rw - tx));
    }
  }
  DrawHints(painter, {}, {{QStringLiteral("B"), tr("Retour")}});
}

// ================================================================== real Wii Remote pairing




// ================================================================== controller tester

void BigPictureWindow::DrawPadTest(QPainter& painter)
{
  using namespace ManettePad;
  const qreal k = height() / 1080.0;
  const Status st = Read();
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 70 * k, width(), 30 * k), Qt::AlignCenter, tr("TEST DE LA MANETTE"));
  painter.setFont(Font(true, int(36 * k), 700));
  painter.setPen(TEXT_MAIN);
  const QString name = ControllerName();
  painter.drawText(QRectF(0, 105 * k, width(), 56 * k), Qt::AlignCenter,
                   name.isEmpty() ? tr("Aucune manette") : name);

  // Buttons: their icon, lit when pressed (as the menus read them)
  struct B
  {
    const char* icon;
    u32 bit;
    QPointF pos;  // at 1080p, around the centre
  };
  const B buttons[] = {
      {"Z", BTN_Z, {-420, -250}},     {"ZR", BTN_ZR, {420, -250}},  {"L", BTN_L, {-420, -150}},
      {"R", BTN_R, {420, -150}},      {"Select", BTN_BACK, {-90, -40}}, {"Start", BTN_START, {90, -40}},
      {"Guide", BTN_GUIDE, {0, -150}}, {"A", BTN_A, {420, 120}},     {"B", BTN_B, {500, 40}},
      {"X", BTN_X, {340, 40}},        {"Y", BTN_Y, {420, -40}},     {"L3", BTN_L3, {-170, 330}},
      {"R3", BTN_R3, {170, 330}},
  };
  const QPointF c(width() / 2.0, height() / 2.0 + 40 * k);
  const qreal size = 110 * k;
  for (const B& b : buttons)
  {
    const bool on = st.buttons & b.bit;
    const QRectF r(c.x() + b.pos.x() * k - size / 2, c.y() + b.pos.y() * k - size / 2, size, size);
    if (on)
    {
      QRadialGradient glow(r.center(), size * 0.8);
      QColor g = ACCENT;
      g.setAlphaF(0.6f);
      glow.setColorAt(0, g);
      g.setAlphaF(0.0f);
      glow.setColorAt(1, g);
      painter.fillRect(r.adjusted(-size * 0.4, -size * 0.4, size * 0.4, size * 0.4), glow);
    }
    painter.setOpacity(on ? 1.0 : 0.45);
    DrawIcon(painter, QString::fromLatin1(b.icon), r);
    painter.setOpacity(1.0);
  }
  // D-pad with the pressed direction
  {
    QString dir;
    if (st.buttons & BTN_UP)
      dir += QLatin1Char('U');
    if (st.buttons & BTN_DOWN)
      dir += QLatin1Char('D');
    if (st.buttons & BTN_LEFT)
      dir += QLatin1Char('L');
    if (st.buttons & BTN_RIGHT)
      dir += QLatin1Char('R');
    const QString icon = dir.isEmpty() ? QStringLiteral("D-Pad") : QStringLiteral("D-Pad-") + dir;
    DrawIcon(painter, icon, QRectF(c.x() - 420 * k - 70 * k, c.y() - 30 * k, 140 * k, 140 * k));
  }
  // Stick: its circle and the live position
  const auto stick = [&](qreal cx, qreal x, qreal y, const QString& text) {
    const qreal rad = 110 * k;
    const QPointF sc(c.x() + cx * k, c.y() + 120 * k);
    painter.setPen(QPen(LINE, 3 * k));
    painter.setBrush(SURFACE);
    painter.drawEllipse(sc, rad, rad);
    painter.setPen(QPen(RAISED, 1.5 * k));
    painter.drawLine(QPointF(sc.x() - rad, sc.y()), QPointF(sc.x() + rad, sc.y()));
    painter.drawLine(QPointF(sc.x(), sc.y() - rad), QPointF(sc.x(), sc.y() + rad));
    painter.setPen(Qt::NoPen);
    painter.setBrush(ACCENT);
    painter.drawEllipse(QPointF(sc.x() + x * rad, sc.y() - y * rad), 16 * k, 16 * k);
    painter.setFont(Font(false, int(18 * k), 500));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(sc.x() - 150 * k, sc.y() + rad + 12 * k, 300 * k, 30 * k),
                     Qt::AlignCenter,
                     tr("%1  ·  X %2 %  Y %3 %").arg(text).arg(int(x * 100)).arg(int(y * 100)));
  };
  stick(-170, st.x, st.y, tr("Stick gauche"));

  stick(170, st.cx, st.cy, tr("Stick droit"));

  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() - 70 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("Les boutons tels que les menus les lisent   ·   Maintiens START ou Échap "
                      "pour quitter"));
  update();  // live
}

void BigPictureWindow::DrawDeviceDiag(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const auto devices = ManettePad::Devices();
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(0, 70 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("DIAGNOSTIC DES MANETTES"));
  if (devices.empty())
  {
    painter.setFont(Font(true, int(36 * k), 700));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(0, 400 * k, width(), 60 * k), Qt::AlignCenter, tr("Aucune manette"));
    return;
  }
  const int n = static_cast<int>(devices.size());
  m_diag_index = ((m_diag_index % n) + n) % n;
  painter.setFont(Font(true, int(36 * k), 700));
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(200 * k, 105 * k, width() - 400 * k, 56 * k), Qt::AlignCenter,
                   QString::fromStdString(devices[m_diag_index].name));
  painter.setFont(Font(false, int(18 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, 162 * k, width(), 28 * k), Qt::AlignCenter,
                   tr("%1 / %2%3")
                       .arg(m_diag_index + 1)
                       .arg(n)
                       .arg(devices[m_diag_index].style == ManettePad::Style::PlayStation ?
                                tr("   ·   PlayStation") :
                            devices[m_diag_index].style == ManettePad::Style::Nintendo ?
                                tr("   ·   Nintendo") :
                                tr("   ·   Xbox")));
  for (int side = 0; side < 2; ++side)
  {
    const QRectF r(side == 0 ? 120 * k : width() - 200 * k, 100 * k, 80 * k, 80 * k);
    painter.setPen(Qt::NoPen);
    painter.setBrush(RAISED);
    painter.drawEllipse(r);
    painter.setPen(QPen(TEXT_MAIN, 5 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = r.center().x(), cy = r.center().y(), d = side == 0 ? -1 : 1;
    painter.drawLine(QPointF(cx - d * 8 * k, cy - 14 * k), QPointF(cx + d * 8 * k, cy));
    painter.drawLine(QPointF(cx + d * 8 * k, cy), QPointF(cx - d * 8 * k, cy + 14 * k));
    AddHit(r, [this, side] {
      m_diag_index += side == 0 ? -1 : 1;
      m_audio->Play(Sound::Move);
    });
  }
  const auto inputs = ManettePad::RawInputs(m_diag_index);
  const int cols = 6;
  const qreal gx = 80 * k, gy = 210 * k, gw = width() - 160 * k;
  const qreal cw = (gw - (cols - 1) * 12 * k) / cols, ch = 54 * k;
  int i = 0;
  for (const auto& [name, value] : inputs)
  {
    const qreal v = std::clamp<qreal>(value, 0, 1);
    const QRectF r(gx + (i % cols) * (cw + 12 * k), gy + (i / cols) * (ch + 10 * k), cw, ch);
    const bool on = v > 0.5;
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? ACCENT : SURFACE);
    painter.drawRoundedRect(r, 12 * k, 12 * k);
    if (!on && v > 0.02)
    {
      painter.setBrush(RAISED);
      painter.drawRoundedRect(QRectF(r.left(), r.top(), r.width() * v, r.height()), 12 * k, 12 * k);
    }
    painter.setFont(Font(false, int(17 * k), on ? 700 : 500));
    painter.setPen(on ? BG : TEXT_MAIN);
    painter.drawText(r.adjusted(14 * k, 0, -60 * k, 0), Qt::AlignVCenter,
                     QFontMetricsF(painter.font())
                         .elidedText(QString::fromStdString(name), Qt::ElideRight, r.width() - 74 * k));
    painter.setPen(on ? BG : TEXT_DIM);
    painter.drawText(r.adjusted(0, 0, -14 * k, 0), Qt::AlignVCenter | Qt::AlignRight,
                     QString::number(int(v * 100)));
    ++i;
  }
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  painter.drawText(QRectF(0, height() - 70 * k, width(), 30 * k), Qt::AlignCenter,
                   tr("Sans toucher la manette, rien ne devrait s'allumer   ·   ← → : autre manette   ·   "
                      "Maintiens START ou Échap pour quitter"));
}

// ================================================================== button mapping

void BigPictureWindow::OpenRemap(int port)
{
  (void)port;
  m_remap_port = 0;
  m_remap_index = 0;
  m_remap_scroll = 0;
  m_remap_wait = 0;
  if (m_mode != Mode::Remap)
    m_mode_before_remap = m_mode == Mode::Menu ? Mode::Library : m_mode;
  BeginTransition(1);
  m_mode = Mode::Remap;
}

void BigPictureWindow::HandleRemap(Action action)
{
  const auto& inputs = ManetteRemap::Inputs();
  const int n = static_cast<int>(inputs.size());
  const auto start_wait = [this](int how) {
    if (ManettePad::Devices().empty())
    {
      m_audio->Play(Sound::Error);
      Toast(tr("Branche d'abord une manette"));
      return;
    }
    ManetteRemap::DetectBegin();
    m_remap_wait = how;
    m_remap_started = m_clock.elapsed();
    m_audio->Play(Sound::Confirm);
  };
  switch (action)
  {
  case Action::Up:
    m_remap_index = (m_remap_index + n - 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Down:
    m_remap_index = (m_remap_index + 1) % n;
    m_audio->Play(Sound::Move);
    break;
  case Action::Accept:
    start_wait(1);
    break;
  case Action::Options:
    start_wait(2);
    break;
  case Action::Favorite:
    ManetteRemap::Set(inputs[m_remap_index].key, {});
    ManetteRemap::Save();
    m_audio->Play(Sound::Erase);
    break;
  case Action::Sort:
  {
    const bool nintendo = ManettePad::LastUsedStyle() == ManettePad::Style::Nintendo;
    ManetteRemap::ApplyDefault(nintendo);
    ManetteRemap::Save();
    m_audio->Play(Sound::Confirm);
    Toast(nintendo ? tr("Touches appliquées selon les lettres de la manette") :
                     tr("Touches habituelles appliquées"));
    break;
  }
  case Action::Back:
  case Action::Menu:
    m_audio->Play(Sound::Back);
    ManetteRemap::Save();
    BeginTransition(-1);
    m_mode = m_mode_before_remap;
    break;
  default:
    break;
  }
}

// Waiting for the button of the selected console key
void BigPictureWindow::PollRemap()
{
  const auto& inputs = ManetteRemap::Inputs();
  if (m_clock.elapsed() - m_remap_started > 6000)
  {
    m_remap_wait = 0;
    m_prev_held = ~0u;
    m_audio->Play(Sound::Cancel);
    Toast(tr("Aucun bouton : rien n'a changé"));
    return;
  }
  const auto found = ManetteRemap::DetectPoll();
  if (!found)
    return;
  const int key = inputs[m_remap_index].key;
  std::vector<ManetteRemap::Binding> list;
  if (m_remap_wait == 2)
  {
    // add: keep the others, one button at most (mGBA's map), stick directions in addition
    for (const auto& b : ManetteRemap::Get(key))
    {
      if (found->type == 0 && b.type == 0)
        continue;
      list.push_back(b);
    }
  }
  else
  {
    // replace: a button replaces the button, a direction replaces the directions
    for (const auto& b : ManetteRemap::Get(key))
    {
      if (b.type != found->type)
        list.push_back(b);
    }
  }
  list.push_back(*found);
  ManetteRemap::Set(key, list);
  ManetteRemap::Save();
  m_audio->Play(Sound::Toggle);
  m_remap_wait = 0;
  // the button used is still held: no menu action from it
  m_prev_held = ~0u;
  if (m_remap_index + 1 < static_cast<int>(inputs.size()))
    ++m_remap_index;
}

void BigPictureWindow::DrawRemap(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  const auto& inputs = ManetteRemap::Inputs();
  const auto devices = ManettePad::Devices();
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(80 * k, 150 * k, 1200 * k, 30 * k), Qt::AlignVCenter,
                   tr("CONFIGURER LES TOUCHES"));
  painter.setFont(Font(true, int(40 * k), 700));
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(80 * k, 182 * k, 900 * k, 56 * k), Qt::AlignVCenter,
                   tr("Touches de la console"));
  painter.setFont(Font(false, int(20 * k), 400));
  painter.setPen(TEXT_SOFT);
  const QString dev = !devices.empty() ? QString::fromStdString(devices.front().name) :
                                         tr("aucune manette branchée");
  painter.drawText(QRectF(80 * k, 238 * k, 1400 * k, 32 * k), Qt::AlignVCenter,
                   tr("%1   ·   un bouton par touche, plus un stick ou une gâchette").arg(dev));

  // Rows: icon, console key, the buttons that do it
  const int n = static_cast<int>(inputs.size());
  const qreal top = 290 * k, row_h = 62 * k;
  const int visible = std::max(1, int((height() - top - 130 * k) / row_h));
  if (m_remap_index < m_remap_scroll)
    m_remap_scroll = m_remap_index;
  if (m_remap_index >= m_remap_scroll + visible)
    m_remap_scroll = m_remap_index - visible + 1;
  for (int i = m_remap_scroll; i < std::min(n, m_remap_scroll + visible); ++i)
  {
    const QRectF r(80 * k, top + (i - m_remap_scroll) * row_h, width() - 160 * k, row_h - 8 * k);
    const bool active = i == m_remap_index;
    painter.setPen(Qt::NoPen);
    painter.setBrush(active ? RAISED : SURFACE);
    painter.drawRoundedRect(r, 14 * k, 14 * k);
    if (active)
    {
      painter.setBrush(ACCENT);
      painter.drawRoundedRect(QRectF(r.left(), r.top() + 10 * k, 5 * k, r.height() - 20 * k),
                              2.5 * k, 2.5 * k);
    }
    const qreal is = r.height() - 12 * k;
    DrawConsoleKey(painter, QString::fromLatin1(inputs[i].icon),
                   QRectF(r.left() + 20 * k, r.top() + 6 * k, is, is));
    painter.setFont(Font(false, int(22 * k), active ? 600 : 500));
    painter.setPen(TEXT_MAIN);
    painter.drawText(QRectF(r.left() + 40 * k + is, r.top(), 300 * k, r.height()), Qt::AlignVCenter,
                     QString::fromUtf8(inputs[i].label));
    QStringList names;
    for (const auto& b : ManetteRemap::Get(inputs[i].key))
      names << QString::fromStdString(b.name);
    QString value = names.isEmpty() ? tr("—") : names.join(QStringLiteral("  +  "));
    if (active && m_remap_wait != 0)
    {
      const int left = int(6 - (m_clock.elapsed() - m_remap_started) / 1000);
      value = (m_remap_wait == 2 ? tr("Appuie sur le bouton à ajouter… (%1 s)") :
                                   tr("Appuie sur le bouton… (%1 s)"))
                  .arg(std::max(0, left));
    }
    painter.setFont(Font(false, int(20 * k), active && m_remap_wait ? 700 : 500));
    painter.setPen(active && m_remap_wait ? ACCENT : TEXT_SOFT);
    const QRectF vr(r.left() + 380 * k, r.top(), r.width() - 400 * k, r.height());
    painter.drawText(vr, Qt::AlignVCenter | Qt::AlignRight,
                     QFontMetricsF(painter.font()).elidedText(value, Qt::ElideRight, vr.width()));
    AddHit(r, [this, i] {
      if (m_remap_index == i)
        HandleRemap(Action::Accept);
      else
      {
        m_remap_index = i;
        m_audio->Play(Sound::Move);
      }
    });
  }
  if (m_remap_wait != 0)
  {
    DrawHints(painter, {}, {{QStringLiteral("Start-Pause"), tr("Échap : annuler")}});
    update();
    return;
  }
  DrawHints(painter, {{QStringLiteral("A"), tr("Remplacer")}, {QStringLiteral("X"), tr("Ajouter un bouton")}},
            {{QStringLiteral("Y"), tr("Effacer")},
             {QStringLiteral("Z"), tr("Réglage auto")},
             {QStringLiteral("B"), tr("Retour")}});
}

// Keys of the console itself (remap screen): as printed on the Game Boy Advance
void BigPictureWindow::DrawConsoleKey(QPainter& painter, const QString& name, const QRectF& rect)
{
  if (name == QLatin1String("Start") || name == QLatin1String("Select"))
  {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF r(rect.left(), rect.center().y() - rect.height() * 0.16, rect.width(),
                   rect.height() * 0.32);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(44, 44, 52));
    painter.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    painter.setFont(Font(false, int(rect.height() * 0.2), 800));
    painter.setPen(TEXT_MAIN);
    painter.drawText(r, Qt::AlignCenter, name.toUpper());
    painter.restore();
    return;
  }
  ManetteGlyphs::Draw(painter, name, rect, ManettePad::Style::Nintendo);
}

// Quick settings of the pause menu: one list in a panel on the right, the game stays visible
// on the left. B goes back to the pause menu, START goes back to the game.
void BigPictureWindow::DrawQuickSettings(QPainter& painter)
{
  const qreal k = height() / 1080.0;
  auto& cats = Cats();
  if (cats.empty())
    return;
  m_settings_cat = 0;
  m_settings_in_items = true;
  const auto& items = cats[0].items;
  const int count = static_cast<int>(items.size());
  m_settings_item = std::clamp(m_settings_item, 0, std::max(0, count - 1));

  const qreal px = width() - 860 * k, pw = 780 * k;
  QFont label = Font(false, int(18 * k), 600);
  label.setLetterSpacing(QFont::AbsoluteSpacing, 1.5 * k);
  painter.setFont(label);
  painter.setPen(ACCENT_SOFT);
  painter.drawText(QRectF(px, 80 * k, pw, 30 * k), Qt::AlignVCenter, tr("JEU EN PAUSE"));
  painter.setFont(Font(true, int(44 * k), 700));
  painter.setPen(TEXT_MAIN);
  painter.drawText(QRectF(px, 110 * k, pw, 64 * k), Qt::AlignVCenter, tr("Réglages rapides"));

  const qreal top = 200 * k, row_h = 62 * k, gap = 6 * k;
  const qreal view_h = height() - top - 260 * k;
  const int visible = std::max(1, int(view_h / (row_h + gap)));
  int first = std::clamp(m_settings_item - visible / 2, 0, std::max(0, count - visible));
  for (int i = first; i < std::min(count, first + visible); ++i)
  {
    const BigPictureSettingItem& item = items[i];
    const QRectF r(px, top + (i - first) * (row_h + gap), pw, row_h);
    const bool focused = i == m_settings_item;
    AddHitAt(r, [this, i, r](QPointF pos) {
      if (m_settings_item != i)
      {
        m_settings_item = i;
        m_audio->Play(Sound::Move);
        return;
      }
      HandleAction(pos.x() > r.right() - 320 * height() / 1080.0 ?
                       (pos.x() < r.right() - 160 * height() / 1080.0 ? Action::Left : Action::Right) :
                       Action::Accept);
    });
    painter.setPen(Qt::NoPen);
    painter.setBrush(focused ? TEXT_MAIN : SURFACE);
    painter.drawRoundedRect(r, 14 * k, 14 * k);
    const QColor fg = focused ? BG : TEXT_MAIN;
    painter.setFont(Font(false, int(21 * k), focused ? 600 : 500));
    painter.setPen(fg);
    const qreal right_room = item.kind == BigPictureSettingItem::Kind::Toggle ? 110 * k : 330 * k;
    const QRectF lr = r.adjusted(24 * k, 0, -right_room, 0);
    painter.drawText(lr, Qt::AlignVCenter,
                     QFontMetricsF(painter.font()).elidedText(item.label, Qt::ElideRight, lr.width()));
    if (item.kind == BigPictureSettingItem::Kind::Toggle)
    {
      const bool on = item.is_on && item.is_on();
      const QRectF sw(r.right() - 24 * k - 60 * k, r.center().y() - 17 * k, 60 * k, 34 * k);
      painter.setPen(Qt::NoPen);
      painter.setBrush(on ? ACCENT : (focused ? QColor(200, 196, 220) : LINE));
      painter.drawRoundedRect(sw, 17 * k, 17 * k);
      painter.setBrush(Qt::white);
      painter.drawEllipse(QRectF(on ? sw.right() - 30 * k : sw.left() + 4 * k, sw.top() + 4 * k,
                                 26 * k, 26 * k));
    }
    else if (item.kind == BigPictureSettingItem::Kind::Choice)
    {
      const QRectF vr(r.right() - 24 * k - 300 * k, r.top(), 300 * k, r.height());
      QFont vf = Font(false, int(20 * k), 600);
      const QString v = item.value ? item.value() : QString();
      painter.setFont(vf);
      painter.setPen(fg);
      painter.drawText(vr.adjusted(28 * k, 0, -28 * k, 0), Qt::AlignCenter,
                       QFontMetricsF(vf).elidedText(v, Qt::ElideRight, vr.width() - 56 * k));
      QPen arrow(fg, 2.5 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
      painter.setPen(arrow);
      const qreal cy = r.center().y();
      painter.drawPolyline(QPolygonF({QPointF(vr.left() + 12 * k, cy - 8 * k),
                                      QPointF(vr.left() + 4 * k, cy),
                                      QPointF(vr.left() + 12 * k, cy + 8 * k)}));
      painter.drawPolyline(QPolygonF({QPointF(vr.right() - 12 * k, cy - 8 * k),
                                      QPointF(vr.right() - 4 * k, cy),
                                      QPointF(vr.right() - 12 * k, cy + 8 * k)}));
      if (item.colors)
      {
        const std::vector<QColor> colors = item.colors();
        const qreal sz = 22 * k;
        qreal x = vr.left() - 10 * k - colors.size() * (sz + 5 * k);
        painter.setPen(QPen(QColor(255, 255, 255, 60), 1 * k));
        for (const QColor& c : colors)
        {
          painter.setBrush(c);
          painter.drawRoundedRect(QRectF(x, cy - sz / 2, sz, sz), 5 * k, 5 * k);
          x += sz + 5 * k;
        }
      }
    }
    else
    {
      QPen arrow(fg, 2.5 * k, Qt::SolidLine, Qt::RoundCap);
      painter.setPen(arrow);
      const qreal cx = r.right() - 30 * k, cy = r.center().y();
      painter.drawPolyline(QPolygonF({QPointF(cx - 6 * k, cy - 10 * k), QPointF(cx + 4 * k, cy),
                                      QPointF(cx - 6 * k, cy + 10 * k)}));
    }
  }
  if (m_settings_item < count && !items[m_settings_item].help.isEmpty())
  {
    painter.setFont(Font(false, int(19 * k), 400));
    painter.setPen(TEXT_SOFT);
    painter.drawText(QRectF(px, height() - 230 * k, pw, 90 * k),
                     Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter, items[m_settings_item].help);
  }
  DrawHints(painter, {{QStringLiteral("D-Pad-UD"), tr("Choisir")}, {QStringLiteral("D-Pad-LR"), tr("Modifier")}},
            {{QStringLiteral("B"), tr("Retour")}, {QStringLiteral("Start-Pause"), tr("Reprendre le jeu")}});
}

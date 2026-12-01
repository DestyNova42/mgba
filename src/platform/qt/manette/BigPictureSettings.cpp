/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "BigPictureSettings.h"
#include "ManetteCore.h"
#include "ManettePad.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <type_traits>
#include <utility>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSettings>

#include "ConfigController.h"
#include "GBAApp.h"

#ifdef M_CORE_GB
#include <mgba/gb/interface.h>
#endif

using Item = BigPictureSettingItem;
using QGBA::ConfigController;

namespace
{
QString Tr(const char* text)
{
  return QCoreApplication::translate("BigPictureSettings", text);
}

QSettings& Q()
{
  return ManetteQSettings();
}

ConfigController* Cfg()
{
  return ManetteCore::Config();
}

QString Opt(const char* key, const QString& def = {})
{
  ConfigController* c = Cfg();
  if (!c)
    return def;
  const QString v = c->getOption(key);
  return v.isNull() || v.isEmpty() ? def : v;
}

int OptInt(const char* key, int def)
{
  bool ok = false;
  const int v = Opt(key).toInt(&ok);
  return ok ? v : def;
}

double OptReal(const char* key, double def)
{
  bool ok = false;
  const double v = Opt(key).toDouble(&ok);
  return ok ? v : def;
}

bool OptBool(const char* key, bool def)
{
  const QString v = Opt(key);
  if (v.isEmpty())
    return def;
  return v != QStringLiteral("0") && v.compare(QStringLiteral("false"), Qt::CaseInsensitive) != 0;
}

Item Toggle(const QString& label, const QString& help, std::function<bool()> get,
            std::function<void(bool)> set)
{
  Item item;
  item.label = label;
  item.help = help;
  item.kind = Item::Kind::Toggle;
  item.is_on = get;
  item.change = [get, set](int) { set(!get()); };
  item.activate = [get, set] { set(!get()); };
  return item;
}

Item Choice(const QString& label, const QString& help, std::vector<QString> options,
            std::function<int()> get, std::function<void(int)> set, bool wrap = true)
{
  Item item;
  item.label = label;
  item.help = help;
  item.kind = Item::Kind::Choice;
  auto opts = std::make_shared<std::vector<QString>>(std::move(options));
  item.value = [opts, get] {
    const int i = std::clamp(get(), 0, static_cast<int>(opts->size()) - 1);
    return (*opts)[i];
  };
  item.change = [opts, get, set, wrap](int dir) {
    const int n = static_cast<int>(opts->size());
    const int cur = std::clamp(get(), 0, n - 1);
    // numbers stop at their ends (100 % then 0 % would be a nasty surprise)
    const int next = wrap ? (cur + dir + n) % n : std::clamp(cur + dir, 0, n - 1);
    if (next != cur)
      set(next);
  };
  item.activate = [change = item.change] { change(1); };
  return item;
}

// A choice among values (the index is found from the current value)
template <typename T>
Item ValueChoice(const QString& label, const QString& help,
                 std::vector<std::pair<T, QString>> options, std::function<T()> get,
                 std::function<void(T)> set, bool wrap = true)
{
  std::vector<QString> names;
  for (const auto& o : options)
    names.push_back(o.second);
  auto opts = std::make_shared<std::vector<std::pair<T, QString>>>(std::move(options));
  return Choice(
      label, help, names,
      [opts, get] {
        const T v = get();
        for (size_t i = 0; i < opts->size(); ++i)
        {
          if ((*opts)[i].first == v)
            return static_cast<int>(i);
        }
        return 0;
      },
      [opts, set](int i) { set((*opts)[i].first); }, wrap);
}

Item Action(const QString& label, const QString& help, std::function<void()> fn)
{
  Item item;
  item.label = label;
  item.help = help;
  item.kind = Item::Kind::Action;
  item.activate = std::move(fn);
  item.change = [](int) {};
  return item;
}

Item PrefToggle(const QString& label, const QString& help, const QString& key, bool def,
                std::function<void()> changed)
{
  return Toggle(
      label, help, [key, def] { return Q().value(key, def).toBool(); },
      [key, changed](bool v) {
        Q().setValue(key, v);
        if (changed)
          changed();
      });
}

Item PrefChoice(const QString& label, const QString& help, const QString& key,
                std::vector<QString> options, int def, std::function<void()> changed)
{
  return Choice(
      label, help, std::move(options), [key, def] { return Q().value(key, def).toInt(); },
      [key, changed](int v) {
        Q().setValue(key, v);
        if (changed)
          changed();
      });
}

// ---- mGBA options: written to the configuration, then applied to the running game

struct Apply
{
  std::function<void()> fn;
  void operator()() const
  {
    if (fn)
      fn();
  }
};

Item OptToggle(const QString& label, const QString& help, const char* key, bool def,
               const Apply& apply)
{
  return Toggle(
      label, help, [key, def] { return OptBool(key, def); },
      [key, apply](bool v) {
        if (ConfigController* c = Cfg())
          c->setOption(key, v);
        apply();
      });
}

template <typename T>
Item OptChoice(const QString& label, const QString& help, const char* key, T def,
               std::vector<std::pair<T, QString>> options, const Apply& apply)
{
  return ValueChoice<T>(
      label, help, std::move(options),
      [key, def]() -> T {
        if constexpr (std::is_same_v<T, int>)
          return OptInt(key, def);
        else if constexpr (std::is_same_v<T, double>)
          return OptReal(key, def);
        else
          return Opt(key, def);
      },
      [key, apply](T v) {
        if (ConfigController* c = Cfg())
          c->setOption(key, QVariant(v));
        apply();
      },
      !std::is_arithmetic_v<T>);
}

std::vector<std::pair<int, QString>> Percent(int from, int to, int step, int scale)
{
  std::vector<std::pair<int, QString>> out;
  for (int p = from; p <= to; p += step)
    out.emplace_back(p * scale / 100, QStringLiteral("%1 %").arg(p));
  return out;
}

QString PathHelp(const char* key, const QString& fallback)
{
  const QString v = Opt(key);
  return v.isEmpty() ? fallback : Tr("Actuel : %1").arg(v);
}

// Shaders shipped with mGBA (<data>/shaders/*.shader) and their names
std::vector<std::pair<QString, QString>> Shaders()
{
  std::vector<std::pair<QString, QString>> out;
  out.emplace_back(QString(), Tr("Aucun"));
  QStringList roots{QGBA::GBAApp::dataDir() + QStringLiteral("/shaders")};
#if !defined(_WIN32) && !defined(__APPLE__)
  roots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/mgba/shaders");
#endif
  for (const QString& root : roots)
  {
    const QDir dir(root);
    for (const QString& name :
         dir.entryList({QStringLiteral("*.shader")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
      const QString path = dir.filePath(name);
      QSettings manifest(path + QStringLiteral("/manifest.ini"), QSettings::IniFormat);
      QString title = manifest.value(QStringLiteral("shader/name")).toString();
      if (title.isEmpty())
        title = QFileInfo(name).completeBaseName();
      if (std::none_of(out.begin(), out.end(), [&](const auto& o) { return o.second == title; }))
        out.emplace_back(QDir::cleanPath(path), title);
    }
  }
  return out;
}
}  // namespace

// ---------------------------------------------------------------- preferences

namespace BigPicturePrefs
{
static int Pref(const char* key, int def)
{
  return Q().value(QString::fromLatin1(key), def).toInt();
}
View GetView()
{
  return static_cast<View>(std::clamp(Pref("view", 0), 0, 1));
}
Effect GetEffect()
{
  return static_cast<Effect>(std::clamp(Pref("effect", 0), 0, 5));
}
Theme GetTheme()
{
  return static_cast<Theme>(std::clamp(Pref("theme", 0), 0, 9));
}
IntroStyle GetIntroStyle()
{
  return static_cast<IntroStyle>(std::clamp(Pref("intro_style", 0), 0, 1));
}
bool CheckUpdatesOnStart()
{
  return Q().value(QStringLiteral("check_updates"), true).toBool();
}
Transition GetTransition()
{
  return static_cast<Transition>(std::clamp(Pref("transition", 0), 0, 3));
}
bool IntroEnabled()
{
  return Q().value(QStringLiteral("intro"), true).toBool();
}
bool MusicEnabled()
{
  return Q().value(QStringLiteral("music"), true).toBool();
}
int MusicVolume()
{
  return std::clamp(Pref("music_volume", 60), 0, 100);
}
int SfxVolume()
{
  return std::clamp(Pref("sfx_volume", 90), 0, 100);
}
bool SwapMenuButtons()
{
  return Q().value(QStringLiteral("swap_menu_buttons"), false).toBool();
}
int MenuButton()
{
  return std::clamp(Pref("menu_button", 0), 0, 4);
}
bool ResumeEnabled()
{
  return Q().value(QStringLiteral("resume"), true).toBool();
}
bool StartInControllerMode()
{
  return Q().value(QStringLiteral("onstart"), true).toBool();
}
Glyphs GetGlyphs()
{
  return static_cast<Glyphs>(std::clamp(Pref("glyphs", 0), 0, 3));
}
bool ShowBoxArt()
{
  return Q().value(QStringLiteral("art"), 0).toInt() == 1;
}
bool Cartridge3D()
{
  return Q().value(QStringLiteral("cartridge_3d"), true).toBool();
}
QStringList RomDirectories()
{
  return Q().value(QStringLiteral("rom_dirs")).toStringList();
}
void SetRomDirectories(const QStringList& dirs)
{
  Q().setValue(QStringLiteral("rom_dirs"), dirs);
}
bool RecursiveScan()
{
  return Q().value(QStringLiteral("recursive"), true).toBool();
}
}  // namespace BigPicturePrefs

void SaveBigPictureSettings()
{
  if (ConfigController* c = Cfg())
    c->write();
  Q().sync();
}

// ---------------------------------------------------------------- shared groups

static void AddVideo(std::vector<Item>& items, const BigPictureSettingsHost& host, bool quick)
{
  const Apply apply{host.apply_config};
  items.push_back(OptToggle(Tr("Mise à l'échelle entière"),
                            Tr("L'image est agrandie d'un nombre entier de fois : chaque pixel de la "
                               "console a la même taille, sans flou ni déformation."),
                            "lockIntegerScaling", false, apply));
  items.push_back(OptToggle(Tr("Garder le format de la console"),
                            Tr("3:2 pour la Game Boy Advance, 10:9 pour la Game Boy. Désactivé : "
                               "l'image remplit l'écran."),
                            "lockAspectRatio", true, apply));
  items.push_back(OptToggle(Tr("Lissage (bilinéaire)"),
                            Tr("Désactivé : pixels nets."), "resampleVideo", false, apply));
  {
    const auto shaders = std::make_shared<std::vector<std::pair<QString, QString>>>(Shaders());
    const auto set_shader = host.set_shader;
    items.push_back(ValueChoice<QString>(
        Tr("Effet d'écran (shader)"),
        Tr("Écran LCD, télévision, lissage… Nécessite le pilote d'affichage OpenGL."), *shaders,
        [] { return QDir::cleanPath(Opt("shader")); },
        [set_shader](QString path) {
          if (set_shader)
            set_shader(path);
        }));
  }
  items.push_back(OptToggle(Tr("Mélange des images"),
                            Tr("Imite la rémanence de l'écran d'origine : certains jeux s'en "
                               "servent pour la transparence."),
                            "interframeBlending", false, apply));
  if (quick)
    return;
  items.push_back(OptChoice<int>(Tr("Rendu"),
                                 Tr("OpenGL : permet la haute résolution des jeux 3D GBA. ") +
                                     Tr("Prend effet au prochain lancement d'un jeu."),
                                 "hwaccelVideo", 0, {{0, Tr("Logiciel")}, {1, Tr("OpenGL")}}, apply));
  items.push_back(OptChoice<int>(Tr("Résolution interne (OpenGL)"),
                                 Tr("Pour les rares jeux GBA en 3D. ") +
                                     Tr("Prend effet au prochain lancement d'un jeu."),
                                 "videoScale", 1,
                                 {{1, Tr("×1")}, {2, Tr("×2")}, {3, Tr("×3")}, {4, Tr("×4")},
                                  {5, Tr("×5")}, {6, Tr("×6")}},
                                 apply));
  items.push_back(OptToggle(Tr("Synchronisation vidéo"), Tr("Évite les déchirures de l'image."),
                            "videoSync", false, apply));
  items.push_back(OptToggle(Tr("Synchronisation audio"),
                            Tr("La vitesse suit le son : jeu régulier, sans craquements."),
                            "audioSync", true, apply));
  items.push_back(OptChoice<int>(Tr("Saut d'images"), Tr("Pour les machines lentes."), "frameskip", 0,
                                 {{0, Tr("Aucun")}, {1, Tr("1")}, {2, Tr("2")}, {3, Tr("3")}},
                                 apply));
  items.push_back(OptChoice<double>(Tr("Images par seconde visées"),
                                    Tr("59,73 : la vitesse de la console."), "fpsTarget",
                                    59.7275,
                                    {{59.7275, Tr("59,73 (console)")}, {60.0, Tr("60")},
                                     {50.0, Tr("50")}, {30.0, Tr("30")}},
                                    apply));
  items.push_back(OptToggle(Tr("Afficher les images par seconde"), {}, "showFps", false, apply));
  items.push_back(OptToggle(Tr("Messages à l'écran"),
                            Tr("Sauvegardes, avance rapide… affichés par-dessus le jeu."),
                            "showOSD", true, apply));
}

static void AddSound(std::vector<Item>& items, const BigPictureSettingsHost& host, bool quick)
{
  const Apply apply{host.apply_config};
  items.push_back(OptChoice<int>(Tr("Volume du jeu"), {}, "volume", 0x100,
                                 Percent(0, 100, 10, 0x100), apply));
  items.push_back(OptToggle(Tr("Couper le son du jeu"), {}, "mute", false, apply));
  if (quick)
    return;
  items.push_back(OptChoice<int>(Tr("Volume en avance rapide"), {}, "fastForwardVolume", 0x100,
                                 Percent(0, 100, 10, 0x100), apply));
  items.push_back(OptToggle(Tr("Couper le son en avance rapide"), {}, "fastForwardMute", false,
                            apply));
  items.push_back(OptChoice<int>(Tr("Fréquence"), Tr("Prend effet au prochain lancement d'un jeu."),
                                 "sampleRate", 48000,
                                 {{22050, Tr("22 050 Hz")}, {32000, Tr("32 000 Hz")},
                                  {44100, Tr("44 100 Hz")}, {48000, Tr("48 000 Hz")},
                                  {96000, Tr("96 000 Hz")}},
                                 apply));
  items.push_back(OptChoice<int>(Tr("Taille du tampon audio"),
                                 Tr("Plus petit : moins de latence. Plus grand : moins de "
                                    "craquements."),
                                 "audioBuffers", 1024,
                                 {{256, Tr("256")}, {512, Tr("512")}, {768, Tr("768")},
                                  {1024, Tr("1024")}, {1536, Tr("1536")}, {2048, Tr("2048")},
                                  {4096, Tr("4096")}},
                                 apply));
  items.push_back(OptToggle(Tr("Couper le son quand la fenêtre est en arrière-plan"), {},
                            "muteOnFocusLost", false, apply));
}

static void AddSpeed(std::vector<Item>& items, const BigPictureSettingsHost& host)
{
  const Apply apply{host.apply_config};
  items.push_back(OptChoice<double>(Tr("Avance rapide (bouton bascule)"), {}, "fastForwardRatio",
                                    -1.0,
                                    {{-1.0, Tr("Illimitée")}, {1.5, Tr("×1,5")}, {2.0, Tr("×2")},
                                     {3.0, Tr("×3")}, {4.0, Tr("×4")}, {6.0, Tr("×6")},
                                     {8.0, Tr("×8")}},
                                    apply));
  items.push_back(OptChoice<double>(Tr("Avance rapide (bouton maintenu)"), {},
                                    "fastForwardHeldRatio", -1.0,
                                    {{-1.0, Tr("Illimitée")}, {1.5, Tr("×1,5")}, {2.0, Tr("×2")},
                                     {3.0, Tr("×3")}, {4.0, Tr("×4")}, {6.0, Tr("×6")},
                                     {8.0, Tr("×8")}},
                                    apply));
  items.push_back(OptToggle(Tr("Retour en arrière"),
                            Tr("Revenir quelques secondes en arrière en jeu."), "rewindEnable", true,
                            apply));
  items.push_back(OptChoice<int>(Tr("Durée gardée en mémoire"),
                                 Tr("Nombre de retours possibles (un par intervalle)."),
                                 "rewindBufferCapacity", 300,
                                 {{100, Tr("100")}, {300, Tr("300")}, {600, Tr("600")},
                                  {1200, Tr("1200")}, {3600, Tr("3600")}},
                                 apply));
  items.push_back(OptChoice<int>(Tr("Intervalle"), Tr("Images entre deux points de retour."),
                                 "rewindBufferInterval", 1,
                                 {{1, Tr("1 image")}, {2, Tr("2 images")}, {4, Tr("4 images")},
                                  {8, Tr("8 images")}, {15, Tr("15 images")}, {30, Tr("30 images")}},
                                 apply));
}

// ---------------------------------------------------------------- the list

std::vector<BigPictureSettingCategory> BuildBigPictureSettings(const BigPictureSettingsHost& host)
{
  std::vector<BigPictureSettingCategory> cats;
  const auto changed = host.interface_changed;
  const auto notify = host.notify;
  const Apply apply{host.apply_config};

  // ---- Interface
  {
    BigPictureSettingCategory c{Tr("Interface"), {}};
    c.items.push_back(PrefChoice(Tr("Affichage des jeux"),
                                 Tr("Cartouches en rangée, ou liste."),
                                 QStringLiteral("view"), {Tr("Cartouches"), Tr("Liste")}, 0,
                                 changed));
    c.items.push_back(PrefChoice(Tr("Illustration des jeux"),
                                 Tr("Cartouches avec leur étiquette, ou jaquettes comme dans les "
                                    "autres émulateurs (boîtes occidentales ou japonaises, à leur "
                                    "format)."),
                                 QStringLiteral("art"), {Tr("Cartouches"), Tr("Jaquettes")}, 0,
                                 changed));
    c.items.push_back(PrefToggle(Tr("Cartouche en 3D"),
                                 Tr("La cartouche du jeu sélectionné tourne en 3D, avec son "
                                    "étiquette."),
                                 QStringLiteral("cartridge_3d"), true, changed));
    c.items.push_back(PrefChoice(Tr("Trier les jeux"), Tr("Aussi avec la gâchette gauche."),
                                 QStringLiteral("sort"),
                                 {Tr("Nom"), Tr("Dernière partie"), Tr("Temps de jeu")}, 0,
                                 changed));
    c.items.push_back(PrefChoice(
        Tr("Thème de couleur"), Tr("Les couleurs des modèles de Game Boy Advance."),
        QStringLiteral("theme"),
        {Tr("Nuit"), Tr("Indigo"), Tr("Glacier"), Tr("Fuchsia"), Tr("Orange"), Tr("Noir"),
         Tr("Platine (SP)"), Tr("Épice"), Tr("Or"), Tr("Couleur du jeu")},
        0, changed));
    c.items.push_back(PrefChoice(Tr("Icônes des boutons"),
                                 Tr("Automatique : celles de la manette utilisée."),
                                 QStringLiteral("glyphs"),
                                 {Tr("Automatique"), Tr("Xbox"), Tr("PlayStation"), Tr("Nintendo")},
                                 0, changed));
    c.items.push_back(PrefChoice(Tr("Effet d'arrière-plan"), {}, QStringLiteral("effect"),
                                 {Tr("Halo"), Tr("Particules"), Tr("Pixels"), Tr("Vagues"),
                                  Tr("Aucun"), Tr("Cartouches")},
                                 0, changed));
    c.items.push_back(PrefToggle(Tr("Inverser A/B et X/Y dans les menus"),
                                 Tr("Uniquement dans les menus, jamais en jeu."),
                                 QStringLiteral("swap_menu_buttons"), false, changed));
    c.items.push_back(PrefChoice(Tr("Transitions"), {}, QStringLiteral("transition"),
                                 {Tr("Fondu"), Tr("Glissement"), Tr("Zoom"), Tr("Aucune")}, 0,
                                 changed));
    c.items.push_back(PrefToggle(Tr("Animation de démarrage"), {}, QStringLiteral("intro"), true,
                                 changed));
    c.items.push_back(PrefChoice(Tr("Style de l'animation"), {}, QStringLiteral("intro_style"),
                                 {Tr("Console"), Tr("Minimal")}, 0, changed));
    c.items.push_back(PrefToggle(
        Tr("Musique du menu"),
        Tr("Mets tes fichiers .flac dans le dossier Manette/Sons (nom contenant « main menu »)."),
        QStringLiteral("music"), true, changed));
    c.items.push_back(Choice(
        Tr("Volume de la musique"), {},
        {Tr("0 %"), Tr("10 %"), Tr("20 %"), Tr("30 %"), Tr("40 %"), Tr("50 %"), Tr("60 %"),
         Tr("70 %"), Tr("80 %"), Tr("90 %"), Tr("100 %")},
        [] { return BigPicturePrefs::MusicVolume() / 10; },
        [changed](int v) {
          Q().setValue(QStringLiteral("music_volume"), v * 10);
          if (changed)
            changed();
        },
        false));
    c.items.push_back(Choice(
        Tr("Volume des effets sonores"), {},
        {Tr("0 %"), Tr("10 %"), Tr("20 %"), Tr("30 %"), Tr("40 %"), Tr("50 %"), Tr("60 %"),
         Tr("70 %"), Tr("80 %"), Tr("90 %"), Tr("100 %")},
        [] { return (BigPicturePrefs::SfxVolume() + 5) / 10; },
        [changed](int v) {
          Q().setValue(QStringLiteral("sfx_volume"), v * 10);
          if (changed)
            changed();
        },
        false));
    c.items.push_back(PrefToggle(Tr("Démarrer mGBA en mode manette"), {},
                                 QStringLiteral("onstart"), true, nullptr));
    cats.push_back(std::move(c));
  }

  // ---- Library
  {
    BigPictureSettingCategory c{Tr("Bibliothèque"), {}};
    const auto choose = host.choose_rom_directory;
    const QStringList dirs = BigPicturePrefs::RomDirectories();
    c.items.push_back(Action(Tr("Ajouter un dossier de jeux"),
                             dirs.isEmpty() ? Tr("Aucun dossier choisi.") :
                                              Tr("Dossiers : %1").arg(dirs.join(QStringLiteral(" · "))),
                             [choose] {
                               if (choose)
                                 choose();
                             }));
    const auto refresh = host.refresh_library;
    c.items.push_back(Action(Tr("Oublier les dossiers"),
                             Tr("La bibliothèque est vidée ; les jeux et les sauvegardes restent "
                                "sur le disque."),
                             [refresh, notify] {
                               BigPicturePrefs::SetRomDirectories({});
                               if (refresh)
                                 refresh();
                               if (notify)
                                 notify(Tr("Dossiers oubliés"));
                             }));
    c.items.push_back(Toggle(Tr("Chercher aussi dans les sous-dossiers"), {},
                             [] { return BigPicturePrefs::RecursiveScan(); },
                             [refresh](bool v) {
                               Q().setValue(QStringLiteral("recursive"), v);
                               if (refresh)
                                 refresh();
                             }));
    c.items.push_back(Action(Tr("Rafraîchir la bibliothèque"), {}, [refresh] {
      if (refresh)
        refresh();
    }));
    c.items.push_back(PrefToggle(Tr("Reprendre"),
                                 Tr("En quittant un jeu, une sauvegarde automatique permet de "
                                    "reprendre exactement où tu en étais."),
                                 QStringLiteral("resume"), true, nullptr));
    c.items.push_back(PrefToggle(Tr("Télécharger les jaquettes et les logos"),
                                 Tr("Depuis libretro-thumbnails : les jaquettes, et les logos des "
                                    "étiquettes faites automatiquement quand il n'y a pas la vraie."),
                                 QStringLiteral("download_covers"), true, refresh));
    c.items.push_back(Action(Tr("Dossier des étiquettes"),
                             Tr("Mets les images d'étiquettes dans Manette/Etiquettes, au nom du "
                                "jeu (No-Intro) ou du fichier : %1")
                                 .arg(ManetteDataDir(QStringLiteral("Etiquettes"))),
                             [notify] {
                               if (notify)
                                 notify(ManetteDataDir(QStringLiteral("Etiquettes")));
                             }));
    cats.push_back(std::move(c));
  }

  // ---- Video
  {
    BigPictureSettingCategory c{Tr("Vidéo"), {}};
    AddVideo(c.items, host, false);
    cats.push_back(std::move(c));
  }

  // ---- Sound
  {
    BigPictureSettingCategory c{Tr("Son"), {}};
    AddSound(c.items, host, false);
    cats.push_back(std::move(c));
  }

  // ---- Fast forward and rewind
  {
    BigPictureSettingCategory c{Tr("Avance rapide et retour"), {}};
    AddSpeed(c.items, host);
    cats.push_back(std::move(c));
  }

  // ---- Emulation
  {
    BigPictureSettingCategory c{Tr("Émulation"), {}};
    c.items.push_back(OptToggle(Tr("Passer l'intro du BIOS"),
                                Tr("Démarre directement le jeu (avec un BIOS)."), "skipBios", false,
                                apply));
    c.items.push_back(OptChoice<QString>(
        Tr("Boucles d'attente"),
        Tr("Supprimer : moins de calcul quand le jeu attend. Détecter : plus sûr."),
        "idleOptimization", QStringLiteral("remove"),
        {{QStringLiteral("ignore"), Tr("Ignorer")}, {QStringLiteral("remove"), Tr("Supprimer")},
         {QStringLiteral("detect"), Tr("Détecter")}},
        apply));
    c.items.push_back(OptToggle(Tr("Charger tout le jeu en mémoire"),
                                Tr("Évite les lectures sur le disque pendant la partie."), "preload",
                                false, apply));
    c.items.push_back(OptToggle(Tr("Pause quand la fenêtre est en arrière-plan"), {},
                                "pauseOnFocusLost", false, apply));
    c.items.push_back(OptToggle(Tr("Charger les codes de triche automatiquement"), {},
                                "cheatAutoload", true, apply));
    c.items.push_back(OptToggle(Tr("Enregistrer les codes de triche automatiquement"), {},
                                "cheatAutosave", true, apply));
    c.items.push_back(OptToggle(Tr("Forcer le Game Boy Player"),
                                Tr("Vibrations dans les jeux compatibles (Pokémon Pinball…)."),
                                "gba.forceGbp", false, apply));
    c.items.push_back(OptToggle(Tr("Compatibilité VBA"),
                                Tr("Pour certains rom hacks prévus pour VisualBoyAdvance."),
                                "vbaBugCompat", false, apply));
    cats.push_back(std::move(c));
  }

  // ---- Saves
  {
    BigPictureSettingCategory c{Tr("Sauvegardes"), {}};
    c.items.push_back(OptToggle(Tr("Enregistrer l'état en quittant"),
                                Tr("Celui de mGBA, en plus du point de reprise du mode manette."),
                                "autosave", false, apply));
    c.items.push_back(OptToggle(Tr("Recharger cet état au lancement"), {}, "autoload", false,
                                apply));
    const auto flag = [apply](const QString& label, const char* key, int bit, bool def) {
      return Toggle(
          label, {},
          [key, bit, def] {
            return (OptInt(key, def ? 0x1F : 0) & bit) != 0;
          },
          [key, bit, def, apply](bool v) {
            int f = OptInt(key, def ? 0x1F : 0);
            f = v ? (f | bit) : (f & ~bit);
            if (ConfigController* c = Cfg())
              c->setOption(key, f);
            apply();
          });
    };
    c.items.push_back(flag(Tr("États : garder une capture"), "saveStateExtdata", 1, true));
    c.items.push_back(flag(Tr("États : garder la sauvegarde de la cartouche"), "saveStateExtdata", 2,
                           true));
    c.items.push_back(flag(Tr("États : garder les codes de triche"), "saveStateExtdata", 4, true));
    c.items.push_back(flag(Tr("États : garder l'horloge"), "saveStateExtdata", 8, true));
    c.items.push_back(flag(Tr("Charger un état : remplacer la sauvegarde de la cartouche"),
                           "loadStateExtdata", 2, false));
    c.items.push_back(flag(Tr("Charger un état : remplacer les codes de triche"), "loadStateExtdata",
                           4, false));
    cats.push_back(std::move(c));
  }

#ifdef M_CORE_GB
  // ---- Game Boy
  {
    BigPictureSettingCategory c{Tr("Game Boy / Color"), {}};
    const std::vector<std::pair<QString, QString>> gb_models{
        {QString(), Tr("Automatique")},
        {QStringLiteral("DMG"), Tr("Game Boy")},
        {QStringLiteral("MGB"), Tr("Game Boy Pocket")},
        {QStringLiteral("CGB"), Tr("Game Boy Color")},
        {QStringLiteral("AGB"), Tr("Game Boy Advance")},
        {QStringLiteral("SGB"), Tr("Super Game Boy")},
        {QStringLiteral("SGB2"), Tr("Super Game Boy 2")}};
    c.items.push_back(OptChoice<QString>(Tr("Jeux Game Boy"), Tr("Console émulée."), "gb.model",
                                         QString(), gb_models, apply));
    c.items.push_back(OptChoice<QString>(Tr("Jeux Super Game Boy"), {}, "sgb.model", QString(),
                                         gb_models, apply));
    c.items.push_back(OptChoice<QString>(Tr("Jeux Game Boy Color"), {}, "cgb.model", QString(),
                                         gb_models, apply));
    c.items.push_back(OptToggle(Tr("Bordures Super Game Boy"), {}, "sgb.borders", true, apply));
    c.items.push_back(OptChoice<int>(Tr("Couleurs des jeux Game Boy"),
                                     Tr("Palette ci-dessous, ou couleurs du Game Boy Color / du "
                                        "Super Game Boy."),
                                     "gb.colors", GB_COLORS_CGB,
                                     {{GB_COLORS_NONE, Tr("Palette choisie")},
                                      {GB_COLORS_CGB, Tr("Game Boy Color")},
                                      {GB_COLORS_SGB, Tr("Super Game Boy")},
                                      {GB_COLORS_SGB_CGB_FALLBACK, Tr("Super Game Boy, sinon Color")}},
                                     apply));
    {
      const GBColorPreset* presets = nullptr;
      const size_t count = GBColorPresetList(&presets);
      std::vector<QString> names;
      for (size_t i = 0; i < count; ++i)
        names.push_back(QString::fromUtf8(presets[i].name));
      Item item = Choice(
          Tr("Palette"), Tr("Les 4 teintes de l'écran monochrome."), names,
          [presets, count] {
            if (!Cfg())
              return 0;
            const QString used = Cfg()->getQtOption(QStringLiteral("gb.pal")).toString();
            for (size_t i = 0; i < count; ++i)
            {
              if (used == QString::fromUtf8(presets[i].name))
                return static_cast<int>(i);
            }
            return 0;
          },
          [presets, apply](int i) {
            ConfigController* c = Cfg();
            if (!c)
              return;
            for (int id = 0; id < 12; ++id)
            {
              const QString key = QStringLiteral("gb.pal[%1]").arg(id);
              c->setOption(key.toUtf8().constData(), presets[i].colors[id] & 0xFFFFFF);
            }
            c->setQtOption(QStringLiteral("gb.pal"), QString::fromUtf8(presets[i].name));
            apply();
          });
      item.colors = [presets, count] {
        std::vector<QColor> out;
        int index = 0;
        if (ConfigController* c = Cfg())
        {
          const QString used = c->getQtOption(QStringLiteral("gb.pal")).toString();
          for (size_t i = 0; i < count; ++i)
          {
            if (used == QString::fromUtf8(presets[i].name))
              index = static_cast<int>(i);
          }
        }
        for (int id = 0; id < 4; ++id)
          out.push_back(QColor::fromRgb(presets[index].colors[id] & 0xFFFFFF));
        return out;
      };
      c.items.push_back(std::move(item));
    }
    cats.push_back(std::move(c));
  }
#endif

  // ---- BIOS
  {
    BigPictureSettingCategory c{Tr("BIOS"), {}};
    c.items.push_back(OptToggle(Tr("Utiliser un BIOS"),
                                Tr("Sans BIOS, mGBA en imite un : presque tous les jeux marchent."),
                                "useBios", true, apply));
    const auto bios = [notify](const QString& label, const char* key) {
      return Action(label, PathHelp(key, Tr("Aucun : mets le fichier dans le dossier de mGBA, ou "
                                            "choisis-le dans l'interface classique.")),
                    [notify, key] {
                      if (notify)
                        notify(Opt(key, Tr("Aucun BIOS choisi")));
                    });
    };
    c.items.push_back(bios(Tr("BIOS Game Boy Advance"), "gba.bios"));
    c.items.push_back(bios(Tr("BIOS Game Boy"), "gb.bios"));
    c.items.push_back(bios(Tr("BIOS Game Boy Color"), "gbc.bios"));
    c.items.push_back(bios(Tr("BIOS Super Game Boy"), "sgb.bios"));
    cats.push_back(std::move(c));
  }

  // ---- Controllers
  {
    BigPictureSettingCategory c{Tr("Manettes"), {}};
    const auto remap = host.remap;
    c.items.push_back(Action(Tr("Configurer les touches"),
                             Tr("Chaque touche de la console, une par une. Une gâchette ou un stick "
                                "peut s'ajouter à un bouton pour la même touche."),
                             [remap] {
                               if (remap)
                                 remap(0);
                             }));
    c.items.push_back(OptChoice<int>(Tr("Turbo"), Tr("Vitesse des boutons turbo."),
                                     "autofireThreshold", 1,
                                     {{1, Tr("30 par seconde")}, {2, Tr("20 par seconde")},
                                      {3, Tr("15 par seconde")}, {5, Tr("10 par seconde")}},
                                     apply));
    c.items.push_back(OptToggle(Tr("Directions opposées en même temps"),
                                Tr("Gauche + droite ensemble : utile pour quelques astuces."),
                                "allowOpposingDirections", false, apply));
    c.items.push_back(PrefChoice(
        Tr("Bouton du menu en jeu"),
        Tr("Automatique : Guide / Home, ou les deux sticks enfoncés (sur SteamOS / Bazzite, "
           "Guide ouvre le menu Steam). Select seul est aussi une touche de la console."),
        QStringLiteral("menu_button"),
        {Tr("Automatique"), Tr("Guide / Home"), Tr("Select"), Tr("Les deux sticks (L3 + R3)"),
         Tr("START + SELECT")},
        0, nullptr));
    const auto test = host.test_controller;
    c.items.push_back(Action(Tr("Tester la manette"),
                             Tr("Vue en direct des boutons et des sticks. Maintiens START pour "
                                "quitter."),
                             [test] {
                               if (test)
                                 test();
                             }));
    const auto diag = host.device_diagnostic;
    c.items.push_back(Action(Tr("Diagnostic des manettes"),
                             Tr("Toutes les entrées de chaque manette, en direct."), [diag] {
                               if (diag)
                                 diag();
                             }));
    cats.push_back(std::move(c));
  }

  // ---- Folders
  {
    BigPictureSettingCategory c{Tr("Dossiers"), {}};
    const auto folder = [notify](const QString& label, const char* key, const QString& def) {
      return Action(label, PathHelp(key, def), [notify, key, def] {
        if (notify)
          notify(Opt(key, def));
      });
    };
    c.items.push_back(folder(Tr("Sauvegardes"), "savegamePath", Tr("À côté de chaque jeu.")));
    c.items.push_back(folder(Tr("États"), "savestatePath", Tr("À côté de chaque jeu.")));
    c.items.push_back(folder(Tr("Captures d'écran"), "screenshotPath",
                             QString::fromStdString(CoreGetScreenshotDirectory().string())));
    c.items.push_back(folder(Tr("Patchs"), "patchPath",
                             Tr("À côté de chaque jeu (.ips, .ups, .bps au même nom).")));
    c.items.push_back(folder(Tr("Codes de triche"), "cheatsPath", Tr("À côté de chaque jeu.")));
    cats.push_back(std::move(c));
  }

  // ---- System
  {
    BigPictureSettingCategory c{Tr("Système"), {}};
    c.items.push_back(OptToggle(Tr("Empêcher la mise en veille de l'écran"), {}, "suspendScreensaver",
                                true, apply));
    c.items.push_back(OptToggle(Tr("Chercher les mises à jour de mGBA"), {}, "updateAutoCheck",
                                false, apply));
    const auto open_classic = host.open_classic;
    c.items.push_back(Action(Tr("Interface classique"),
                             Tr("L'interface d'origine de mGBA, à la souris (débogueur, outils, "
                                "liaison…)."),
                             [open_classic] {
                               if (open_classic)
                                 open_classic();
                             }));
    {
      auto armed = std::make_shared<qint64>(0);
      c.items.push_back(Action(
          Tr("Remettre les réglages du mode manette par défaut"),
          Tr("Appuie deux fois sur A. Les favoris, le temps de jeu et les reprises sont "
             "conservés."),
          [armed, notify, changed] {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - *armed > 4000)
            {
              *armed = now;
              if (notify)
                notify(Tr("Appuie encore sur A pour tout réinitialiser"));
              return;
            }
            *armed = 0;
            for (const char* key :
                 {"view", "sort", "theme", "effect", "swap_menu_buttons", "transition", "intro",
                  "intro_style", "music", "music_volume", "sfx_volume", "onstart", "resume",
                  "download_covers", "menu_button", "glyphs", "cartridge_3d", "art"})
            {
              Q().remove(QString::fromLatin1(key));
            }
            if (changed)
              changed();
            if (notify)
              notify(Tr("Réglages par défaut rétablis"));
          }));
    }
    c.items.push_back(Action(Tr("À propos"),
                             Tr("mGBA par endrift et ses contributeurs (MPL 2.0). Mode manette : "
                                "fork DestyNova42/mgba. Cartouche 3D « Gameboy Advance "
                                "Cartridge » par Vxcl (Sketchfab, CC BY 4.0). Polices Inter et "
                                "Space Grotesk (OFL)."),
                             [] {}));
    const auto quit = host.quit;
    c.items.push_back(Action(Tr("Quitter mGBA"), {}, [quit] {
      if (quit)
        quit();
    }));
    cats.push_back(std::move(c));
  }
  return cats;
}

std::vector<BigPictureSettingCategory> BuildBigPictureQuickSettings(const BigPictureSettingsHost& host)
{
  // One list with what is changed most often during a game
  BigPictureSettingCategory q{Tr("Réglages rapides"), {}};
  AddSound(q.items, host, true);
  AddVideo(q.items, host, true);
  {
    std::vector<Item> speed;
    AddSpeed(speed, host);
    q.items.push_back(speed[1]);  // fast forward, held button
    q.items.push_back(speed[2]);  // rewind
  }
  const Apply apply{host.apply_config};
  q.items.push_back(OptToggle(Tr("Afficher les images par seconde"), {}, "showFps", false, apply));
#ifdef M_CORE_GB
  {
    BigPictureSettingCategory all{QString(), {}};
    // the palette of Game Boy games, if it is used
    for (const auto& cat : BuildBigPictureSettings(host))
    {
      for (const auto& item : cat.items)
      {
        if (item.colors)
          q.items.push_back(item);
      }
    }
  }
#endif
  return {q};
}

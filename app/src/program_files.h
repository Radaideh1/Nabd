// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QFileSystemWatcher>
#include <QTimer>

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace app {

// Keeps the programs of boards the same as their files, which are written in
// Visual Studio Code or another editor.
class ProgramFiles : public QObject {
  Q_OBJECT

public:
  // Both must outlive this, and `simulation` must learn of changes first.
  ProgramFiles(Editor &editor, Simulation &simulation, QObject *parent = nullptr);

  static QString filter(); // for file dialogs
  // Only programs are read or opened, whatever a project file says.
  static bool usable(const QString &path);
  // Empty and `why` is set if it cannot be a program. The text is valid UTF-8.
  static std::optional<std::string> read(const QString &path, QString *why = nullptr);

  // The other files that the program at `path` consists of: what it includes in
  // quotes, the .cpp file beside each of those headers, and further tabs of the
  // Arduino IDE. Only files below its own folder.
  static mcu::Files readMore(const QString &path, const std::string &text);

  // For saving: a file below the folder of the project is written without that
  // folder, so that both can move together. For loading: the other way round.
  static void makeRelative(io::Document &doc, const QString &projectFile);
  static void makeAbsolute(io::Document &doc, const QString &projectFile);

  void forget() { known_.clear(); } // before another project

  // The file is gone or cannot be read; the last version goes on.
  bool missing(io::ItemId board) const { return missing_.contains(board); }

  // Opens a file at a line, or at the last place if it is 0. False if that is
  // not possible.
  bool openInEditor(const QString &path, int line = 0);
  // Empty if Visual Studio Code is not installed.
  static QString findVisualStudioCode();
  // Tests put a function here that starts nothing.
  std::function<bool(const QString &program, const QStringList &arguments)> start;

public slots:
  void readAll(); // takes over what changed

signals:
  void reloaded(io::ItemId board);

private:
  void documentChanged();
  void watch();

  Editor &editor_;
  Simulation &simulation_;
  QFileSystemWatcher watcher_;
  QTimer soon_; // an editor writes a file in several parts
  struct Known {
    std::string file, text;
    mcu::Files more;
    bool operator==(const Known &) const = default;
  };
  std::map<io::ItemId, Known> known_; // of each board in the document
  std::set<io::ItemId> missing_;
};

} // namespace app

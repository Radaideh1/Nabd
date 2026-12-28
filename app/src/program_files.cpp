// SPDX-License-Identifier: GPL-3.0-or-later
#include "program_files.h"

#include "io/project_file.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#include <utility>

namespace app {
namespace {

constexpr int kWaitMs = 120; // after the last change of a file

bool startProgram(const QString &program, const QStringList &arguments) {
  QProcess process;
  // Set when this program was itself started from an editor; it would make
  // Visual Studio Code run as something else.
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  environment.remove("ELECTRON_RUN_AS_NODE");
  process.setProcessEnvironment(environment);
  process.setProgram(program);
  process.setArguments(arguments);
  return process.startDetached();
}

// A project from someone else must not make this computer sign in to another one.
bool onNetwork(const QString &path) { return path.startsWith("//") || path.startsWith("\\\\"); }

} // namespace

ProgramFiles::ProgramFiles(Editor &editor, Simulation &simulation, QObject *parent) : QObject(parent), start(startProgram), editor_(editor), simulation_(simulation) {
  soon_.setSingleShot(true);
  soon_.setInterval(kWaitMs);
  connect(&soon_, &QTimer::timeout, this, &ProgramFiles::readAll);
  // The folder too: many editors write a new file and rename it.
  connect(&watcher_, &QFileSystemWatcher::fileChanged, &soon_, qOverload<>(&QTimer::start));
  connect(&watcher_, &QFileSystemWatcher::directoryChanged, &soon_, qOverload<>(&QTimer::start));
  connect(&editor_, &Editor::documentChanged, this, &ProgramFiles::documentChanged);
}

QString ProgramFiles::filter() { return tr("Arduino programs (*.ino *.cpp *.c *.h)"); }

bool ProgramFiles::usable(const QString &path) {
  static const QStringList kEndings{"ino", "cpp", "c", "h"};
  return !onNetwork(path) && QDir::isAbsolutePath(path) && kEndings.contains(QFileInfo(path).suffix().toLower());
}

std::optional<std::string> ProgramFiles::read(const QString &path, QString *why) {
  const auto fail = [why](const QString &text) {
    if (why) *why = text;
    return std::nullopt;
  };
  if (onNetwork(path)) return fail(tr("Programs on a network address cannot be used. Copy the file to this computer first."));
  if (!usable(path)) return fail(tr("This is not a program. Choose an .ino file."));
  QFile file(path);
  if (!QFileInfo(path).isFile()) return fail(tr("The file does not exist."));
  if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
  if (file.size() > static_cast<qint64>(io::kMaxCodeBytes)) return fail(tr("The file is too large to be a program."));
  QByteArray bytes = file.readAll();
  if (file.error() != QFile::NoError) return fail(file.errorString());
  if (bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0, 3);
  std::string text = QString::fromUtf8(bytes).toStdString();
  if (text.size() > io::kMaxCodeBytes) return fail(tr("The file is too large to be a program."));
  return text;
}

void ProgramFiles::makeRelative(io::Document &doc, const QString &projectFile) {
  const QDir folder = QFileInfo(projectFile).absoluteDir();
  for (auto &[id, component] : doc.components) {
    if (component.codeFile.empty()) continue;
    const QString relative = folder.relativeFilePath(QString::fromStdString(component.codeFile));
    if (!relative.startsWith("..") && QDir::isRelativePath(relative)) component.codeFile = relative.toStdString();
  }
}

void ProgramFiles::makeAbsolute(io::Document &doc, const QString &projectFile) {
  const QDir folder = QFileInfo(projectFile).absoluteDir();
  for (auto &[id, component] : doc.components) {
    if (component.codeFile.empty()) continue;
    const QString written = QString::fromStdString(component.codeFile);
    const QString path = onNetwork(written) ? QString() : QDir::cleanPath(folder.absoluteFilePath(written));
    component.codeFile = usable(path) ? path.toStdString() : std::string(); // else the text in the project runs
  }
}

void ProgramFiles::documentChanged() {
  decltype(known_) files;
  for (const auto &[id, component] : editor_.document().components)
    if (!component.codeFile.empty()) files[id] = {component.codeFile, component.code};
  if (files == known_) return;
  known_ = std::move(files);
  watch();
  readAll();
}

void ProgramFiles::watch() {
  QStringList wanted;
  for (const auto &[id, known] : known_) {
    const QString path = QString::fromStdString(known.first);
    if (!usable(path)) continue;
    if (QFileInfo::exists(path)) wanted << path;
    if (const QString folder = QFileInfo(path).absolutePath(); QFileInfo::exists(folder)) wanted << folder;
  }
  wanted.removeDuplicates();
  const QStringList now = watcher_.files() + watcher_.directories();
  QStringList old, added;
  for (const QString &path : now)
    if (!wanted.contains(path)) old << path;
  for (const QString &path : wanted)
    if (!now.contains(path)) added << path;
  if (!old.isEmpty()) watcher_.removePaths(old);
  if (!added.isEmpty()) watcher_.addPaths(added);
}

void ProgramFiles::readAll() {
  watch(); // a file that was replaced is not watched any more
  missing_.clear();
  for (const auto &[id, known] : std::map(known_)) {
    const auto text = read(QString::fromStdString(known.first));
    if (!text) {
      missing_.insert(id);
      continue;
    }
    const Simulation::Program *program = simulation_.program(id);
    if (!program || program->text == *text) continue;
    simulation_.setProgramText(id, *text);
    emit reloaded(id);
  }
}

QString ProgramFiles::findVisualStudioCode() {
#ifdef Q_OS_WIN
  // Not the script "code.cmd": the command line would read the path once more.
  for (const char *folder : {"LOCALAPPDATA", "ProgramFiles", "ProgramFiles(x86)"}) {
    const QString root = qEnvironmentVariable(folder);
    if (root.isEmpty()) continue;
    for (const char *place : {"/Programs/Microsoft VS Code/Code.exe", "/Microsoft VS Code/Code.exe"})
      if (const QString path = QDir::fromNativeSeparators(root) + place; QFileInfo(path).isFile()) return path;
  }
  return {};
#else
  for (const char *name : {"code", "codium", "code-oss"})
    if (const QString path = QStandardPaths::findExecutable(name); !path.isEmpty()) return path;
  return {};
#endif
}

bool ProgramFiles::openInEditor(const QString &path, int line) {
  if (!usable(path) || !QFileInfo(path).isFile()) return false;
  const QString native = QDir::toNativeSeparators(path);
  if (const QString code = findVisualStudioCode(); !code.isEmpty()) return start(code, line > 0 ? QStringList{"--goto", QString("%1:%2").arg(native).arg(line)} : QStringList{native});
  return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

} // namespace app

// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor.h"

#include <optional>
#include <utility>
#include <vector>

namespace app {
namespace {

// The entries that differ between two maps, with their old and new values.
template <typename T> class MapDiff {
public:
  MapDiff(const std::map<io::ItemId, T> &before, const std::map<io::ItemId, T> &after) {
    for (const auto &[id, value] : before) {
      const auto it = after.find(id);
      if (it == after.end()) entries_.push_back({id, value, std::nullopt});
      else if (!(it->second == value)) entries_.push_back({id, value, it->second});
    }
    for (const auto &[id, value] : after)
      if (!before.contains(id)) entries_.push_back({id, std::nullopt, value});
  }

  void apply(std::map<io::ItemId, T> &map, bool forward) const {
    for (const Entry &e : entries_) {
      const std::optional<T> &value = forward ? e.after : e.before;
      if (value) map.insert_or_assign(e.id, *value);
      else map.erase(e.id);
    }
  }

private:
  struct Entry {
    io::ItemId id;
    std::optional<T> before = {}, after = {};
  };
  std::vector<Entry> entries_;
};

} // namespace

class Editor::Change : public QUndoCommand {
public:
  Change(Editor &editor, const QString &text, const io::Document &before, const io::Document &after)
      : QUndoCommand(text), editor_(editor), components_(before.components, after.components),
        junctions_(before.junctions, after.junctions), wires_(before.wires, after.wires),
        nextIdBefore_(before.nextId), nextIdAfter_(after.nextId) {}

  void undo() override { run(false); }
  void redo() override { run(true); }

private:
  void run(bool forward) {
    io::Document &doc = editor_.document_;
    components_.apply(doc.components, forward);
    junctions_.apply(doc.junctions, forward);
    wires_.apply(doc.wires, forward);
    doc.nextId = forward ? nextIdAfter_ : nextIdBefore_;
    emit editor_.documentChanged();
  }

  Editor &editor_;
  MapDiff<io::Component> components_;
  MapDiff<io::Junction> junctions_;
  MapDiff<io::Wire> wires_;
  io::ItemId nextIdBefore_, nextIdAfter_;
};

Editor::Editor(QObject *parent) : QObject(parent) {}

void Editor::apply(const QString &description, const io::Document &next) {
  if (next.components == document_.components && next.junctions == document_.junctions &&
      next.wires == document_.wires)
    return;
  undoStack_.push(new Change(*this, description, document_, next));
}

void Editor::load(io::Document doc) {
  document_ = std::move(doc);
  undoStack_.clear();
  emit documentChanged();
}

} // namespace app

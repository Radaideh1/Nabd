// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <QObject>
#include <QUndoStack>

namespace app {

// Holds the document. Every change goes through apply() and can be undone.
class Editor : public QObject {
  Q_OBJECT

public:
  explicit Editor(QObject *parent = nullptr);

  const io::Document &document() const { return document_; }
  QUndoStack &undoStack() { return undoStack_; }

  // Makes `next` the current document. Nothing happens if it is unchanged.
  void apply(const QString &description, const io::Document &next);

signals:
  void documentChanged();

private:
  class Change;
  io::Document document_;
  QUndoStack undoStack_;
};

} // namespace app

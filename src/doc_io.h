#pragma once

#include "page_layout.h"
#include "style_manager.h"

#include <QString>

class QTextDocument;

namespace katsuji {

enum class DocFormat {
    KatsujiHtml,    // .katsuji, .html, .htm
    Markdown,       // .md, .markdown
    Odt,            // .odt
    Docx,           // .docx
    Pdf             // .pdf (export only)
};

DocFormat detectFormatFromPath(const QString& filePath);

// Load a document from disk into doc. Returns true on success.
bool loadDocument(const QString& filePath,
                  QTextDocument* doc,
                  const StyleManager& styles,
                  QString* errorOut = nullptr);

// Save a document to disk in the format implied by filePath.
bool saveDocument(const QString& filePath,
                  const QTextDocument* doc,
                  const PageLayoutConfig& layout,
                  const StyleManager& styles,
                  QString* errorOut = nullptr);

// Dedicated ink-on-paper PDF exporter with 1:1 font embedding and painted
// running headers/footers + {page}/{pages} numbering.
bool exportPdf(const QString& filePath,
               const QTextDocument* doc,
               const PageLayoutConfig& layout,
               QString* errorOut = nullptr);

} // namespace katsuji

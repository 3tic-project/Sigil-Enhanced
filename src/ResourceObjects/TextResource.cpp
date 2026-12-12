/************************************************************************
**
**  Copyright (C) 2019-2025 Kevin B. Hendricks, Stratford, Ontario Canada
**  Copyright (C) 2009-2011 Strahinja Markovic  <strahinja.markovic@gmail.com>
**
**  This file is part of Sigil.
**
**  Sigil is free software: you can redistribute it and/or modify
**  it under the terms of the GNU General Public License as published by
**  the Free Software Foundation, either version 3 of the License, or
**  (at your option) any later version.
**
**  Sigil is distributed in the hope that it will be useful,
**  but WITHOUT ANY WARRANTY; without even the implied warranty of
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**  GNU General Public License for more details.
**
**  You should have received a copy of the GNU General Public License
**  along with Sigil.  If not, see <http://www.gnu.org/licenses/>.
**
*************************************************************************/

#include <QtCore/QFile>
#include <QtCore/QSignalBlocker>
#include <QtCore/QString>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>
#include <QtWidgets/QPlainTextDocumentLayout>

#include "Misc/Utility.h"
#include "ResourceObjects/TextResource.h"
#include "sigil_exception.h"

TextResource::TextResource(const QString &mainfolder, const QString &fullfilepath, QObject *parent)
    :
    Resource(mainfolder, fullfilepath, parent),
    m_CacheInUse(false),
    m_TextDocument(nullptr),
    m_IsLoaded(false),
    m_BookSaveBaselineSet(false)
{
}


QString TextResource::GetText() const
{
    QMutexLocker locker(&m_CacheAccessMutex);

    if (!m_TextDocument || m_CacheInUse) {
        return m_Cache;
    }

    return m_TextDocument->toText();
}


void TextResource::SetText(const QString &text)
{
    //   We need to delay updating the QTextDocument if SetText has
    // been called from something other than the main GUI thread. Why?
    // Because a CodeView is probably connected to the text document,
    // and if we update it from a non-GUI thread, it will notify the
    // CodeView base class to update as well and that will crash us since
    // the base class derives from QWidget (and those can only be updated
    // in the GUI thread).
    //   So we cache the text update into m_Cache and update the QTextDocument
    // when we return to the GUI thread. The single-shot timer makes sure
    // of that.
    if (QThread::currentThread() == QApplication::instance()->thread()) {
        QMutexLocker locker(&m_CacheAccessMutex);
        SetTextInternal(text);
    } else {
        QMutexLocker locker(&m_CacheAccessMutex);
        m_Cache = text;

        // We want to make sure we schedule only one delayed update
        if (!m_CacheInUse) {
            m_CacheInUse = true;
            QTimer::singleShot(0, this, SLOT(DelayedUpdateToTextDocument()));
        }
    }
}

void TextResource::SetTextAsUndoableEdit(const QString &text)
{
    Q_ASSERT(QThread::currentThread() == QApplication::instance()->thread());
    QMutexLocker locker(&m_CacheAccessMutex);
    GetTextDocumentForWriting();

    if (!m_BookSaveBaselineSet) {
        m_BookSaveBaseline = m_TextDocument->toText();
        m_BookSaveBaselineSet = true;
    }
    m_TextDocument->replaceTextAsSingleUndoStep(text);
    m_IsLoaded = true;
    m_CacheInUse = false;
}


TextDocument& TextResource::GetTextDocumentForWriting()
{
    Q_ASSERT(QThread::currentThread() == thread());
    QMutexLocker locker(&m_CacheAccessMutex);
    // An editor can open before the queued import/update callback runs.
    // Drain it first so it cannot subsequently erase an edit or its undo stack.
    if (m_CacheInUse) DelayedUpdateToTextDocument();

    if (!m_TextDocument) {
        m_TextDocument = new TextDocument(this);
        m_TextDocument->setDocumentLayout(new QPlainTextDocumentLayout(m_TextDocument));
        m_TextDocument->setPlainText(m_Cache);
        m_TextDocument->setModified(false);
        m_Cache.clear();
        connect(m_TextDocument, &QTextDocument::contentsChanged, this, &Resource::Modified);
    }
    return *m_TextDocument;
}


void TextResource::SaveToDisk(bool book_wide_save)
{
    {
        QWriteLocker locker(&GetLock());

        QMutexLocker cache_locker(&m_CacheAccessMutex);
        if (!m_CacheInUse && !m_IsLoaded) {
            return;
        }

        // Keep imported bytes (including line endings) when the loaded text
        // still matches the last book-save baseline. New resources have no
        // saved ZIP CRC, so their on-disk placeholder must still be written.
        if (m_BookSaveBaselineSet && !HasChangesSinceBookSave()
            && !GetSavedCRC32().isEmpty() && QFile::exists(GetFullPath())
            && Utility::FileCRC32(GetFullPath()) == GetSavedCRC32()) {
            return;
        }

        Utility::WriteUnicodeTextFile(GetText(), GetFullPath());
    }

    FinishSaveToDisk(book_wide_save);
}

void TextResource::FinishSaveToDisk(bool book_wide_save)
{
    if (!book_wide_save) {
        emit ResourceUpdatedOnDisk();
    }

    if (m_TextDocument && QThread::currentThread() == thread()) {
        m_TextDocument->setModified(false);
    }
    Resource::SaveToDisk(book_wide_save);
}


void TextResource::InitialLoad()
{
    /**
      * Stuff to know about resource loading...
      *
      * Currently Sigil when opening an ePub creates Resource objects *prior*
      * to actually copying the resources from the zip into the Sigil folders.
      * So in 99% of cases the resource will not exist, so a call to InitialLoad()
      * from the constructor would fail (which it used to do).
      *
      * For some resource types there is a call made afterwards which will result
      * in the resource being loaded such as for HTML files, CSS, NCX and OPF
      * (see UniversalUpdates.cpp and code setting default text for new html pages etc).
      *
      * For other text resource types, they will only get loaded on demand, when
      * the tab is actually opened, TextTab.cpp will call this InitialLoad() function.
      *
      * If you were to write some code to iterate over resources that do not fall
      * into the special cases above, you *must* call InitialLoad() first to ensure
      * the data is loaded, or else it will be blank or have data depending on whether
      * it had been opened in a tab first.
      */
    QWriteLocker locker(&GetLock());
    QMutexLocker cache_locker(&m_CacheAccessMutex);
    // A loaded empty string is intentional. Never resurrect old disk text.
    if (!m_CacheInUse && !m_IsLoaded && QFile::exists(GetFullPath())) {
        // Loading an existing file is not an edit. In particular, do not notify
        // an attached editor while its document and preview state are being
        // initialized.
        const QSignalBlocker blocker(m_TextDocument);
        SetText(Utility::ReadUnicodeTextFile(GetFullPath()));
    }
}


Resource::ResourceType TextResource::Type() const
{
    return Resource::TextResourceType;
}

bool TextResource::LoadFromDisk()
{
    try {
        const QString &text = Utility::ReadUnicodeTextFile(GetFullPath());
        QMutexLocker locker(&m_CacheAccessMutex);
        m_Cache = text;

        // We want to make sure we schedule only one delayed update
        if (!m_CacheInUse) {
            m_CacheInUse = true;
            QTimer::singleShot(0, this, SLOT(DelayedUpdateToTextDocument()));
        }

        return true;
    } catch (CannotOpenFile&) {
        // ?
    }

    return false;
}


void TextResource::DelayedUpdateToTextDocument()
{
    QMutexLocker locker(&m_CacheAccessMutex);

    if (!m_CacheInUse) {
        return;
    }

    const QString pending = m_Cache;
    SetTextInternal(pending);
}


void TextResource::SetTextInternal(const QString &text)
{
    const bool wasLoaded = m_IsLoaded;
    m_IsLoaded = true;
    m_CacheInUse = false;
    if (!m_TextDocument) {
        // Match QTextDocument::setPlainText + TextDocument::toText, including
        // its line separators but preserving NBSP. The baseline shares storage.
        m_Cache = text;
        if (m_Cache.contains('\r')) {
            m_Cache.replace("\r\n", "\n").replace('\r', '\n');
        }
        for (const auto separator : {0x2028, 0x2029, 0xfdd0, 0xfdd1}) {
            if (m_Cache.contains(QChar(separator))) m_Cache.replace(QChar(separator), '\n');
        }
        if (!m_BookSaveBaselineSet) {
            m_BookSaveBaseline = m_Cache;
            m_BookSaveBaselineSet = true;
        }
        if (wasLoaded) emit Modified();
        return;
    }
    m_Cache.clear();
    if (!m_BookSaveBaselineSet) {
        m_BookSaveBaseline = text;
        m_BookSaveBaselineSet = true;
    }
    m_TextDocument->setPlainText(text);
    m_TextDocument->setModified(false);
}

bool TextResource::IsLoaded()
{
    QMutexLocker locker(&m_CacheAccessMutex);
    return m_IsLoaded || m_CacheInUse;
}

bool TextResource::HasChangesSinceBookSave() const
{
    QMutexLocker locker(&m_CacheAccessMutex);
    if (!m_BookSaveBaselineSet) {
        return m_TextDocument && m_TextDocument->isModified();
    }
    return GetText() != m_BookSaveBaseline;
}

void TextResource::ResetBookSaveBaseline()
{
    QMutexLocker locker(&m_CacheAccessMutex);
    if (!m_IsLoaded && !m_CacheInUse) {
        m_BookSaveBaseline.clear();
        m_BookSaveBaselineSet = false;
        return;
    }
    m_BookSaveBaseline = GetText();
    m_BookSaveBaselineSet = true;
}

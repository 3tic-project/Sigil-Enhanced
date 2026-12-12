/************************************************************************
**
**  Copyright (C) 2026 3TIC-Project
**
**  This file is part of Sigil-Enhanced.
**
**  Sigil-Enhanced is free software: you can redistribute it and/or modify
**  it under the terms of the GNU General Public License as published by
**  the Free Software Foundation, either version 3 of the License, or
**  (at your option) any later version.
**
*************************************************************************/

#pragma once
#ifndef EPUBSTRUCTURENORMALIZER_H
#define EPUBSTRUCTURENORMALIZER_H

#include <QList>

#include "Misc/ValidationResult.h"
#include "BuiltinPlugins/BookTask.h"

class Book;

namespace BuiltinPlugins
{

class EpubStructureNormalizer
{
public:
    struct Options {
        bool repairOpfManifest = true;
        bool repairLinkCase = true;
        bool dryRun = false;
    };

    struct Result {
        QList<ValidationResult> validationResults;
        bool bookBrowserRefreshRequired = false;
        bool modified = false;
        bool cancelled = false;
    };

    explicit EpubStructureNormalizer(Book* book, BookTask::Dispatcher dispatch = {});

    Result normalize();
    Result normalize(const Options& options);
    Result normalizeOpfManifest();
    Result normalizeOpfManifest(const Options& options);
    Result normalizeLinkCase();
    Result normalizeLinkCase(const Options& options);

private:
    void appendResult(Result& target, const Result& source) const;
    void addResult(Result& result,
                   ValidationResult::ResType type,
                   const QString& bookpath,
                   const QString& message) const;
    void addResult(Result& result,
                   ValidationResult::ResType type,
                   const QString& bookpath,
                   int line,
                   int charoffset,
                   const QString& message) const;
    struct Plan;
    Result execute(const Options &options, bool diagnostics);
    Result planManifest(Plan &plan, const Options &options, const BookTask::Progress &progress) const;
    Result planLinks(Plan &plan, const BookTask::Progress &progress);
    Result applyLinks(const Plan &plan);
    Result validateResourceDiagnostics(const Plan &plan, const BookTask::Progress &progress) const;

    Book* m_Book;
    BookTask::Dispatcher m_dispatch;
};

}

#endif

#!/usr/bin/env python3

import re
import sys
from pathlib import Path


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


repo = Path(sys.argv[1]).resolve()
operations = (repo / "src/Misc/SearchOperations.cpp").read_text(encoding="utf-8")

require("processEvents(" not in operations,
        "search loops must not pump events manually")
require("QtConcurrent::mapped(inputs, transform)" in operations
        and "loop.exec(QEventLoop::ExcludeUserInputEvents)" in operations,
        "whole-book workers must finish without dispatching recursive UI input")
require(operations.count("return RunSnapshotSearch(") == 3
        and operations.count("return ReplaceSnapshots(") == 2,
        "standard and Plus searches must share the snapshot boundary")
require(operations.index("target->GetText() != inputs.at(i).text")
        < operations.index("target->SetTextAsUndoableEdit(new_text)"),
        "check the snapshot before committing any worker result")

for source_name, class_name in (
    ("FindReplace.cpp", "FindReplace"),
    ("FindReplacePlus.cpp", "FindReplacePlus"),
):
    source = (repo / "src/MainUI" / source_name).read_text(encoding="utf-8-sig")
    for slot_name in ("FindClicked", "ReplaceClicked", "ReplaceAllClicked", "CountClicked"):
        match = re.search(
            rf"void {class_name}::{slot_name}\(\)\s*\{{(?P<body>.*?)\n\}}",
            source,
            re.DOTALL,
        )
        require(match is not None, f"could not inspect {class_name}::{slot_name}")
        body = match.group("body")
        require(
            "if (m_SearchRunning) return;" in body
            and "m_SearchRunning = true;" in body
            and "m_SearchRunning = false;" in body,
            f"{class_name}::{slot_name} must reject recursive activation",
        )

print("search operation reentrancy contract passed")

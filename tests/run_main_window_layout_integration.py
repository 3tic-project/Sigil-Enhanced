"""Exercise window and panel persistence across real MainWindow processes."""

import argparse
from functools import partial
import json
import pathlib
import shutil

from run_opf_resource_integration import epub_fixture, run


def layout_fixture(scratch, epub=None):
    (scratch / "offscreen.json").write_text(json.dumps({
        "screens": [{"name": "WindowLayoutTest", "width": 1800, "height": 1200}]
    }), encoding="utf-8")
    if epub:
        fixture = scratch / epub.name
        shutil.copy2(epub, fixture)
        return fixture, None, None
    return epub_fixture(scratch)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("--epub", type=pathlib.Path, help="Use a copy of this book for the F7 layout scenarios")
    args = parser.parse_args()
    scenarios = ("f7-layout-original", "f7-layout-plus")
    if not args.epub:
        scenarios = (
            "fresh", "write-normal", "read-normal", "legacy", "write-maximized", "read-maximized",
            "write-fullscreen", "read-fullscreen", "write-minimized", "read-normal",
            "disabled", "reenabled", "corrupt", "offscreen",
            "search-compact-original", "search-compact-plus",
            "search-write-original", "search-read-original", "search-write-plus", "search-read-plus",
            "dock-paint", "wide-write", "wide-read",
        ) + scenarios
    run(
        args.build.resolve(),
        "main_window_layout_integration_test.cpp",
        partial(layout_fixture, epub=args.epub),
        lambda *unused: None,
        direct_app_executable=True,
        run_arguments=[(scenario,) for scenario in scenarios],
        run_timeout=120 if args.epub else 30,
    )

"""Exercise XHTML double-click selection through the real CodeViewEditor."""
import argparse
import pathlib

from run_opf_resource_integration import epub_fixture, run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    parser.add_argument('--benchmark', action='store_true',
                        help='Time highlighting and caret operations in a synthetic chapter')
    args = parser.parse_args()
    entry = ('code_view_scroll_benchmark.cpp' if args.benchmark
             else 'code_view_selection_integration_test.cpp')
    run(args.build.resolve(), entry, epub_fixture, lambda *args: None,
        direct_app_executable=True, run_timeout=90 if args.benchmark else 30)

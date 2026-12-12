"""Exercise settings, resources and concurrency with application objects."""
import argparse
import pathlib
import os

from run_opf_resource_integration import epub_fixture, run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    parser.add_argument('--benchmark', action='store_true', help='Report five-run medians')
    args = parser.parse_args()
    if args.benchmark:
        os.environ['SIGIL_TEST_NON_RENDERING_BENCHMARK'] = '1'
    run(args.build.resolve(), 'non_rendering_integration_test.cpp',
        epub_fixture, lambda *args: None, direct_app_executable=True, run_timeout=75)

"""Run Native Agent project, documentation, and candidate tools in real Sigil."""
import argparse
import pathlib

from run_opf_resource_integration import epub_fixture, run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    run(parser.parse_args().build.resolve(), 'agent_plugin_development_integration_test.cpp',
        epub_fixture, lambda *args: None, direct_app_executable=True, run_timeout=45)

"""Exercise package updates and persistent logs through the live plugin RPC session."""
import argparse
import json
import pathlib

from run_opf_resource_integration import epub_fixture, run


def fixture(scratch):
    plugin = scratch / 'live-log-fixture'
    plugin.mkdir()
    (plugin / 'plugin.py').write_text(
        "import sys\n"
        "def run(plugin):\n"
        "    print('LIVE_STDOUT 𠮷', end='')\n"
        "    print('LIVE_STDERR', file=sys.stderr, end='')\n",
        encoding='utf-8',
    )
    return epub_fixture(scratch)


def verify(path, _source, _members):
    runs = []
    for log in (path.parent / 'plugin-logs').glob('*/*.jsonl'):
        rows = [json.loads(line) for line in log.read_text(encoding='utf-8').splitlines()]
        assert len({row['run_id'] for row in rows}) == 1
        assert [row['seq'] for row in rows] == list(range(1, len(rows) + 1))
        assert rows[-1]['event_type'] == 'finished'
        runs.append(rows)
    assert len({rows[0]['run_id'] for rows in runs}) == len(runs)
    live, = [rows for rows in runs if rows[0]['fields']['runtime'] == 'live-v2']
    assert live[0]['fields']['origin'] == 'automation'
    assert live[-1]['fields']['status'] == 'succeeded'
    assert ''.join(row['message'] for row in live if row['stream'] == 'stdout') == 'LIVE_STDOUT 𠮷'
    assert ''.join(row['message'] for row in live if row['stream'] == 'stderr') == 'LIVE_STDERR'
    assert any(row['event_type'] == 'handshake_completed' for row in live)
    snippets = [rows for rows in runs if rows[0]['fields']['runtime'] == 'snippet']
    assert snippets and all(rows[0]['fields']['origin'] == 'agent' for rows in snippets)
    assert all(rows[0]['fields']['source_digest'].startswith('sha256:') for rows in snippets)
    assert {'succeeded', 'failed', 'timed_out'} <= {rows[-1]['fields']['status'] for rows in snippets}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    run(parser.parse_args().build.resolve(), 'plugin_session_package_integration_test.cpp',
        fixture, verify, direct_app_executable=True)

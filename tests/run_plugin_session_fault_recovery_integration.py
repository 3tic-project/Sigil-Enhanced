"""Inject live host commit failures and verify compensation and run traces."""
import argparse
import json
import pathlib

from run_opf_resource_integration import epub_fixture, run


def verify_traces(path, _source, _members):
    traces = [
        [json.loads(line) for line in log.read_text(encoding='utf-8').splitlines()]
        for log in (path.parent / 'plugin-logs').glob('*/*.jsonl')
    ]
    recovered = 0
    committed = 0
    for events in traces:
        rpc = [event['fields'] for event in events if event['event_type'] == 'rpc_completed']
        failures = [event['fields'] for event in events if event['event_type'] == 'rpc_failed']
        recovery = [event['fields'] for event in events if event['event_type'] == 'transaction_recovery']
        for fields in rpc + failures:
            assert fields['duration_ms'] >= 0 and fields['response_bytes'] > 0
            assert 'params' not in fields and 'result' not in fields
        if recovery:
            assert all(fields['recovered'] and fields['transaction_id'] for fields in recovery)
            assert any(fields['method'] == 'transaction.commit' and fields['code'] != 0 for fields in failures)
            recovered += 1
        if any(fields['method'] == 'transaction.commit' for fields in rpc):
            committed += 1
    assert recovered >= 5, 'Missing traces for compensated commit failures'
    assert committed >= 1, 'Expected a successful commit trace'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    run(parser.parse_args().build.resolve(), 'plugin_session_fault_recovery_integration_test.cpp',
        epub_fixture, verify_traces, direct_app_executable=True)

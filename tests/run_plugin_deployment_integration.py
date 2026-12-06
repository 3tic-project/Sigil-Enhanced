"""Build, install, run, update and roll back plugins in real Sigil."""
import argparse
import json
import pathlib
import zipfile

from run_opf_resource_integration import epub_fixture, run


def fixture(scratch):
    for folder, version, engine, api, code in (
        ('one', '1.0', 'python3.4', '',
         "def run(bk):\n    print('LEGACY_DEPLOYMENT_VERSION_1', flush=True)\n    return 0\n"),
        ('two', '2.0', 'python3', '<api version="2" interface="live"/>',
         "import os, time\ndef run(plugin):\n"
         "    if os.environ.get('SIGIL_DEPLOYMENT_TEST_WAIT'):\n        time.sleep(20)\n"
         "    print('LIVE_DEPLOYMENT_VERSION_2', flush=True)\n"),
    ):
        source = scratch / 'authors' / folder / 'DeployFixture'
        source.mkdir(parents=True)
        (source / 'plugin.xml').write_text(
            f'<plugin><name>Deployment Test</name><type>validation</type><engine>{engine}</engine>'
            f'<version>{version}</version><autostart>true</autostart>{api}</plugin>', encoding='utf-8'
        )
        (source / 'plugin.py').write_text(code, encoding='utf-8')
    with zipfile.ZipFile(scratch / 'DeployFixture_invalid.zip', 'w') as malformed:
        malformed.writestr('DeployFixture/plugin.xml', '<plugin><engine>wrong</engine></plugin>')
        malformed.writestr('DeployFixture/plugin.py', '')
    path, source, members = epub_fixture(scratch)
    members['OEBPS/content.opf'] = source.replace('UTF-16', 'UTF-8').encode('utf-8')
    with zipfile.ZipFile(path, 'w') as archive:
        for name, data in members.items():
            archive.writestr(name, data)
    return path, source, members


def verify(path, _source, _members):
    operations = []
    outputs = []
    runtime_digests = {}
    for log in (path.parent / 'plugin-logs').glob('*/*.jsonl'):
        rows = [json.loads(line) for line in log.read_text(encoding='utf-8').splitlines()]
        assert rows[-1]['event_type'] == 'finished'
        start = rows[0]['fields']
        if start['runtime'] == 'deployment':
            operations.append((start, rows[-1]['fields']))
        else:
            outputs.append(''.join(row['message'] for row in rows if row['stream'] == 'stdout'))
            identity = next((row['fields'] for row in rows if row['event_type'] == 'deployment_identity'), start)
            runtime_digests.setdefault(start['runtime'], set()).add(identity['source_digest'])
    assert sum('LEGACY_DEPLOYMENT_VERSION_1' in out for out in outputs) == 2
    assert sum('LIVE_DEPLOYMENT_VERSION_2' in out for out in outputs) == 1
    successes = {start['operation']: end for start, end in operations if end['status'] == 'succeeded'}
    assert {'build', 'install', 'update', 'rollback'} <= successes.keys()
    assert successes['install']['installed_digest'] == successes['rollback']['installed_digest']
    assert successes['update']['installed_digest'] == successes['rollback']['previous_digest']
    assert successes['update']['saved_version_id'] == successes['rollback']['restored_version_id']
    assert runtime_digests['legacy-v1'] == {successes['install']['installed_digest']}
    assert runtime_digests['live-v2'] == {successes['update']['installed_digest']}
    assert any(end.get('code') == 'PLUGIN_BUSY' for _start, end in operations)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    run(parser.parse_args().build.resolve(), 'plugin_deployment_integration_test.cpp',
        fixture, verify, direct_app_executable=True)

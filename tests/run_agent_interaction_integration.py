"""Exercise native Agent sampling and the tool-message continuation over HTTP."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
import pathlib
from threading import Thread

from run_opf_resource_integration import epub_fixture, run


class ModelHandler(BaseHTTPRequestHandler):
    @staticmethod
    def response(**delta):
        return {'choices': [{'index': 0, 'delta': delta,
                             'finish_reason': 'tool_calls' if 'tool_calls' in delta else 'stop'}]}

    def do_POST(self):
        request = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.server.requests.append(request)
        messages = request['messages']
        results = {item['tool_call_id']: json.loads(item['content'])
                   for item in messages if item['role'] == 'tool'}
        step = len(self.server.requests)
        if step == 1:
            call = ('sample', 'interaction_selection_request',
                    {'surface': 'text_ranges', 'prompt': 'Choose two examples', 'min_items': 2, 'max_items': 2})
        elif step == 2:
            assert results['sample']['data']['item_count'] == 2
            call = ('text', 'interaction_context_get',
                    {'selection_id': results['sample']['data']['selection_id'], 'index': 1})
        elif step == 3:
            sample = results['text']['data']['item']
            assert sample['raw_xhtml'] == '𠮷 &amp; confirmed'
            assert sample['visible_text_preview'] == '𠮷 & confirmed'
            assert sample['end_utf16'] - sample['start_utf16'] == len('𠮷 &amp; confirmed') + 1
            assert sample['book_path'] == 'OEBPS/a.xhtml'
            call = None
        elif step == 4:
            call = ('pick', 'interaction_path_request', {'mode': 'file', 'prompt': 'Choose an EPUB'})
        elif step == 5:
            assert results['pick']['data']['item_count'] == 1
            call = ('file', 'interaction_context_get', {'selection_id': results['pick']['data']['selection_id']})
        elif step == 6:
            file = results['file']['data']['item']
            assert file['name'] == 'fixture.epub' and file['exists'] and file['size'] > 0
            call = None
        elif step == 7:
            call = ('group', 'interaction_selection_request',
                    {'surface': 'book_files', 'prompt': 'Choose a resource group', 'min_items': 2, 'max_items': 2})
        elif step == 8:
            assert results['group']['data']['item_count'] == 2
            call = ('member', 'interaction_context_get',
                    {'selection_id': results['group']['data']['selection_id'], 'index': 0})
        elif step == 9:
            member = results['member']['data']['item']
            assert member['logical_group'] == 'Text'
            assert member['book_path'] in ('OEBPS/a.xhtml', 'OEBPS/nav.xhtml')
            assert member['media_type'] == 'application/xhtml+xml'
            call = None
        elif step == 10:
            call = ('answer', 'interaction_input_request', {'prompt': 'Continue?', 'choices': ['Yes', 'No']})
        else:
            assert results['answer']['code'] == 'INTERACTION_CANCELLED'
            call = None

        if call:
            key, name, arguments = call
            payload = self.response(tool_calls=[{
                'index': 0, 'id': key, 'type': 'function',
                'function': {'name': name, 'arguments': json.dumps(arguments)},
            }])
        else:
            payload = self.response(content='Received')
        body = ('data: ' + json.dumps(payload) + '\n\ndata: [DONE]\n\n').encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)
        self.server.responses += 1


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    with ThreadingHTTPServer(('127.0.0.1', 0), ModelHandler) as server:
        server.requests = []
        server.responses = 0
        worker = Thread(target=server.serve_forever, daemon=True)
        worker.start()
        os.environ['SIGIL_INTERACTION_TEST_ENDPOINT'] = f'http://127.0.0.1:{server.server_port}/v1'
        try:
            run(parser.parse_args().build.resolve(), 'agent_interaction_integration_test.cpp',
                epub_fixture, lambda *args: None, direct_app_executable=True)
            assert len(server.requests) == server.responses == 11
        finally:
            server.shutdown()
            worker.join()

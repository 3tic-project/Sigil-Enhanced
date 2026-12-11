"""Exercise floating CSS editing against a linked and imported stylesheet."""
import argparse
import pathlib
import zipfile

from run_opf_resource_integration import epub_fixture, run


def stylesheet_fixture(scratch):
    path, source, members = epub_fixture(scratch)
    source = source.replace(" </manifest>", """  <item id='base' href='base.css' media-type='text/css'/>
  <item id='shared' href='shared.css' media-type='text/css'/>
 </manifest>""")
    members['OEBPS/content.opf'] = b'\xff\xfe' + source.encode('utf-16-le')
    members['OEBPS/a.xhtml'] = members['OEBPS/a.xhtml'].replace(
        b'</head>', b'<link rel="stylesheet" type="text/css" href="base.css"/></head>')
    members['OEBPS/base.css'] = b'@import url("shared.css");\n'
    members['OEBPS/shared.css'] = b'p { color: rgb(1, 2, 3); }\n'
    with zipfile.ZipFile(path, 'w') as archive:
        for name, data in members.items():
            archive.writestr(name, data)
    return path, source, members


def verify(path, _source, _members):
    with zipfile.ZipFile(path) as archive:
        assert b'10, 11, 12' in archive.read('OEBPS/shared.css')
        assert b'Edited paragraph' in archive.read('OEBPS/a.xhtml')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=pathlib.Path)
    run(parser.parse_args().build.resolve(), 'floating_stylesheet_integration_test.cpp',
        stylesheet_fixture, verify, direct_app_executable=True)

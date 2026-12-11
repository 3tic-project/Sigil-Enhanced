"""Exercise OPF spine properties through EPUB conversion, save and reopen."""

import argparse
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile

from run_opf_resource_integration import epub_fixture, run


OPF = '{http://www.idpf.org/2007/opf}'
VENDOR_VOCAB = 'https://example.org/vocab#rendition:panel'


def fixture(scratch):
    path, _, members = epub_fixture(scratch)
    source = f"""<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="bookid"
         xml:lang="en" dir="ltr" prefix="vendor: {VENDOR_VOCAB}">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:identifier id="bookid">urn:test:epub-conversion</dc:identifier>
    <dc:title>Spine conversion</dc:title><dc:language>en</dc:language>
    <meta property="dcterms:modified">2026-11-29T00:00:00Z</meta>
  </metadata>
  <manifest>
    <item id="a" href="a.xhtml" media-type="application/xhtml+xml"/>
    <item id="b" href="b.xhtml" media-type="application/xhtml+xml"/>
    <item id="c" href="c.xhtml" media-type="application/xhtml+xml"/>
    <item id="d" href="d.xhtml" media-type="application/xhtml+xml"/>
    <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
  </manifest>
  <spine>
    <itemref idref="a" properties="vendor-fullscreen"/>
    <itemref idref="b" id="second" linear="no" properties="page-spread-left
      vendor-fullscreen vendor:panel rendition:layout-pre-paginated vendor-page-spread-right"/>
    <itemref idref="c" properties="page-spread-right rendition:orientation-landscape layout-pre-paginated viewport-width=1200,height=1600"/>
    <itemref idref="d"/>
  </spine>
</package>
"""
    members['OEBPS/content.opf'] = source.encode('utf-8')
    for chapter in ('b', 'c', 'd'):
        members[f'OEBPS/{chapter}.xhtml'] = members['OEBPS/a.xhtml']
    with zipfile.ZipFile(path, 'w') as archive:
        for name, data in members.items():
            archive.writestr(name, data)
    return path, source, members


def verify(path, _source, _members):
    for version, suffix in [('2.0', '.epub2.epub'), ('3.0', '.roundtrip.epub')]:
        with zipfile.ZipFile(str(path) + suffix) as archive:
            container = ET.fromstring(archive.read('META-INF/container.xml'))
            opf_path = container.find('.//{*}rootfile').get('full-path')
            package = ET.fromstring(archive.read(opf_path))
            assert package.get('version') == version
            assert package.get('{http://www.w3.org/XML/1998/namespace}lang') == 'en'
            assert package.get('dir') == 'ltr'
            spine = package.find(OPF + 'spine')
            nav_ids = {item.get('id') for item in package.find(OPF + 'manifest')
                       if 'nav' in item.get('properties', '').split()}
            assert len(nav_ids) == (version == '3.0'), (version, nav_ids)
            chapters = [item for item in spine if item.get('idref') not in nav_ids]
            ids = [item.get('idref') for item in chapters]
            assert ids == ['a', 'b', 'c', 'd'], (version, ids)
            assert chapters[0].get('properties') == 'vendor-fullscreen', version
            assert chapters[1].get('properties', '').split() == [
                'vendor-fullscreen', 'vendor:panel', 'vendor-page-spread-right',
            ], version
            assert chapters[1].get('id') == 'second' and chapters[1].get('linear') == 'no'
            assert all('properties' not in item.attrib for item in chapters[2:]), version
            prefix = package.get('prefix', '').split()
            assert prefix.count('vendor:') == 1 and prefix[prefix.index('vendor:') + 1] == VENDOR_VOCAB
            assert prefix.count('rendition:') == (version == '3.0'), (version, prefix)
            if version == '2.0':
                assert spine.get('toc') and any(name.endswith('.ncx') for name in archive.namelist())
    print('EPUB conversion preserves vendor spine properties after saving and reopening')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    run(parser.parse_args().build.resolve(), 'epub_version_spine_integration_test.cpp', fixture, verify,
        direct_app_executable=True, run_timeout=60)

# Sigil plugin Python libraries

Use the interpreter that runs the target plugin. The Python used by Sigil's
internal features, the bundled plugin interpreter, and a user-configured
external interpreter can differ. The Agent's `plugin.env.probe` reports the
configured Live interpreter's Python version and discoverable modules. Import
failures and GUI behavior require a runtime test.

## Standard library

| Module | Useful for |
| --- | --- |
| `xml.etree.ElementTree` | Structured XHTML and OPF processing. EPUB XHTML often uses the XHTML namespace. Use namespace-aware matching. |
| `collections.Counter` | Frequency tables. |
| `csv` | CSV output. Open text streams with `newline=""`. |
| `json` | Structured reports and preferences. |
| `pathlib` | Working with an explicitly selected local report path. EPUB book paths are logical resource paths. |
| `html` | Escaping text interpolated into an HTML report. |

In Live v2, enumerate XHTML with `plugin.book.text_resources()`. Filter on
`resource.media_type == "application/xhtml+xml"`. The ID is `resource.id`
and its location is `resource.book_path`. Pass a `Resource` object to
`plugin.book.read_text(resource)` and use the returned record's `["text"]`.
Use `read_many` for bounded batches. The returned records preserve revisions.
These methods read the active Book, including unsaved editor text.

## Sigil launcher modules

| Import | Useful for |
| --- | --- |
| `sigil_live` | Live v2 Python SDK. The launcher passes an initialized `plugin` to `run(plugin)`. |
| `hrefutils` | EPUB path and fragment handling. `parseRelativeHREF(href)` returns a decoded path and fragment. `buildRelativePath(from_bkpath, to_bkpath)` resolves the target relative to the source file's directory. `getRelativeHREF(path, fragment)` percent-encodes the result for XHTML. |
| `quickparser` | `QuickXHTMLParser.setContent(text)` and `parse_iter()` yield text, tag path, tag name, tag type and attributes. Use an XML tree parser when namespace-aware operations are needed. |
| `navprocessor` | `NavProcessor(navsrc)` reads EPUB 3 TOC, landmark and page-list structures via `getTOC()`, `getLandmarks()` and `getPageList()`. In Live v2, find the manifest item with the `nav` property and read its XHTML with `plugin.book.read_text()`. |
| `preferences` | Legacy preferences storage. Use the Legacy container's `getPrefs()` and `savePrefs(prefs)` for per-plugin settings. |
| `validationresult` | Legacy validation results use `ValidationResult(restype, bookpath, linenumber, charoffset, message)`. Live v2 uses `plugin.validation.publish_results`. |

Sigil's internal features load additional Python modules. Use the public SDK
and launcher helpers in plugins to limit dependencies on Sigil internals.

## Bundled third-party packages

The bundled dependency lock lists exact distribution versions. The import name
can differ from the distribution name. The lock describes packaged dependencies.
Use the runtime probe when an external interpreter is configured.

| Distribution | Import name | Useful for |
| --- | --- | --- |
| lxml | `lxml`, `lxml.etree` | Structured XML and XHTML processing, namespaces and XPath. |
| beautifulsoup4 | `bs4` | Searching existing HTML trees. Choose the parser explicitly for XML versus HTML. |
| html5lib | `html5lib` | Parsing HTML with HTML5 recovery rules. |
| css-parser | `css_parser` | Parsing and updating CSS. The Legacy launcher also supplies the `cssutils` compatibility alias. |
| cssselect | `cssselect` | Translating CSS selectors for XML/HTML queries. |
| pillow | `PIL`, `PIL.Image` | Reading and writing supported image formats. |
| regex | `regex` | Unicode-aware expressions when stdlib `re` is insufficient. |
| chardet | `chardet` | Heuristic detection for external files with unknown encodings. |
| PySide6 | `PySide6` | Optional Python Qt bindings. Availability depends on the distribution and interpreter. |
| PyQt5 | `PyQt5` | An external binding used by some older plugins. Probe before adding a dependency. |

## GUI and output

Live v2 plugins run in a Python launcher process. Use `plugin.ui.show_message`,
`plugin.ui.confirm`, `plugin.ui.choose_save_file` and `plugin.ui.progress` for
host UI. These operations do not require importing a Qt binding. Validation
plugins can publish Validation Results with `plugin.validation.publish_results`.
Use stdout for a brief report, stderr for diagnostics, and a selected output path
for a large report.

The Agent development smoke run exercises the actual launcher and Book RPC.
It suppresses presentation and returns cancellation from confirmation and file
selectors. Review interactive output separately.

## Useful lookups

The Agent can read the bundled v1 manual, v2 SDK reference, v2 OpenRPC
contract, and platform-neutral Python lock with `plugin.api.search` and
`plugin.api.read`.

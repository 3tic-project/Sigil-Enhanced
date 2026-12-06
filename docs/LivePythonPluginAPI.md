# Live Python Plugin API v2

This document describes the live Python plugin implementation in this source
tree. It is the user and API reference for implemented behavior. The broader
design roadmap is not an implementation contract; methods that are not listed
here are not available yet.

For a method-by-method Chinese reference and installable examples, see
`LivePythonPluginAPIReference.md` and `../examples/live_plugins/`.

For run history across Live, Legacy and Native Agent snippets, see
[Plugin Logs](#plugin-logs).

## Status and compatibility

Sigil currently contains two independent plugin execution paths:

| Runtime | API | Behavior |
| --- | --- | --- |
| Legacy | v1 containers | Modal, disk-backed snapshot and result import. Existing plugins continue to use this path by default. |
| Live | v2 `sigil_live` SDK | Modeless, local-socket RPC against the in-memory Book and current editor. |

The plugin manager stores a `Legacy (v1)` or `Live (v2)` choice per plugin.
Native live execution uses an explicit `<api version="2" interface="live"/>`
declaration. Selecting Live for an undeclared v1 `edit` plugin invokes the
RPC-backed `CompatBookContainer`, preserving the legacy entry point and public
API. Success commits its implicit transaction; a nonzero return, exception,
cancel, crash, or rejected commit rolls it back. Legacy validation plugins use
a read-only compatibility container and publish structured results after
success. Legacy output plugins use the read-only compatibility wrapper. Legacy
input plugins upload their resulting EPUB through a bounded, integrity-checked
stream; after success, Sigil preserves the existing unsaved-change confirmation
before replacing the current book.

The complete v1 behavior and method inventory are documented in
`LegacyPythonPluginSystem.md`. The legacy launcher and `BookContainer` remain
unchanged and are the compatibility reference.

## Plugin layout

A native v2 command plugin uses the existing plugin directory layout:

```text
<preferences>/plugins/LiveFormatter/
|-- plugin.xml
`-- plugin.py
```

Example `plugin.xml`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<plugin>
  <name>LiveFormatter</name>
  <author>Example</author>
  <description>Replaces the current editor selection.</description>
  <type>edit</type>
  <engine>python3</engine>
  <version>2.0.0</version>
  <api version="2" interface="live" />
  <lifetime>command</lifetime>
</plugin>
```

The live runtime does not implement an RPC permission system. Historical
`<permissions>` elements are accepted and preserved as manifest metadata for
compatibility, but they do not grant or restrict API methods. Plugin type
checks still apply to input, output, and validation-only operations.

Both `lifetime=command` and `lifetime=book-session` are implemented.
`plugin.py` must export:

```python
def run(plugin):
    return 0
```

The launcher also accepts `--snippet path.py` instead of `--plugin`. That file is `exec`'d with `plugin` bound (optional `def run(plugin)`, or a `result` value). Native Agent `python.run` uses this path: a temp `.py` snippet, not a `plugin.xml` package.

`None` and `0` mean success. Other return values and uncaught exceptions fail
the session. Standard output and standard error are displayed in the modeless
session console.

A book-session plugin keeps `run(plugin)` active, normally by consuming
`plugin.events.next_event()` in a loop. Only one instance of the same
book-session plugin can run for a Book. Cancel, application shutdown, closing
the Book, or loading another Book terminates its process and removes its
session-owned streams and staged state. The single RPC connection remains
single-threaded; event consumption and ordinary calls must not run concurrently.

## Current editor example

```python
def run(plugin):
    state = plugin.editor.get_state()
    if not state.active or state.selection.start == state.selection.end:
        return 0

    replacement = state.selection.text.upper()
    plugin.editor.replace_selection(
        replacement,
        expected_revision=state.revision,
        resource_id=state.resource_id,
        expected_state_token=state.state_token,
        label="Uppercase selection",
    )
    return 0
```

This reads the current `QTextDocument`, including edits that have not been
saved to disk. The replacement is immediately visible and is one Qt undo
step. The host does not call `SaveTabData()` or `SaveAllResourcesToDisk()` to
start a live session.

## Cross-file transaction example

```python
def run(plugin):
    with plugin.book.transaction("Normalize trailing whitespace") as tx:
        for resource in plugin.book.text_resources():
            current = tx.read_text(resource)
            updated = "\n".join(line.rstrip() for line in current["text"].split("\n"))
            if updated != current["text"]:
                tx.replace_text(
                    resource,
                    updated,
                    expected_revision=current["revision"],
                )

        preview = tx.preview()
        if preview["summary"]["modified"]:
            tx.commit()
    return 0
```

Text transactions have staged visibility. Reads observe previous writes in the
same transaction, while the live Book remains unchanged until commit. Leaving
the context without calling `commit()` rolls the transaction back. A crash or
session termination also discards it.

At commit the host rechecks every staged resource revision. An `auto`
transaction creates one Checkpoint for two or more changed resources and for
NCX changes. Each changed text resource receives one final `SetText()` call,
regardless of how many staged patches were composed. OPF changes use
`replace_package()`, `update_metadata()`, or `update_spine()` so the host can
validate manifest, spine, metadata, and EPUB-version invariants before commit.

## Python SDK

The bundled `sigil_live` package uses only the Python standard library. The
launcher supplies the private socket name and one-time token; plugins should
not construct the transport directly.

### `Plugin`

| Member | Result |
| --- | --- |
| `session_info` | Negotiated session dictionary. |
| `book` | `BookApi` instance. |
| `editor` | `EditorApi` instance. |
| `input` | `InputApi` instance for input plugins. |
| `output` | `OutputApi` instance for output plugins. |
| `ping()` | `True` when the host responds. |
| `finish(status, message)` | Normally called by the launcher. |
| `close()` | Close the transport; normally called by the launcher. |

### `BookApi`

| Method | Result |
| --- | --- |
| `get_info()` | EPUB version, modified state, file path, and book revision. |
| `get_metadata()` | Ordered metadata entries, raw metadata XML, package attributes, and OPF revision. |
| `get_manifest()` | Ordered manifest entries with href, resolved Book path, properties, and resource ID. |
| `get_spine()` | Ordered spine entries, spine element attributes, and OPF revision. |
| `get_guide()` | EPUB 2 guide entries with resolved paths and fragments. |
| `get_bindings()` | EPUB 3 media type handler bindings. |
| `get_selection()` | Typed resources selected in the Book Browser. |
| `get_compatibility_snapshot()` | Immutable OPF, resource index, selection, UI, spellcheck, automation, and font-mangling startup state for the v1 adapter. |
| `get_revision()` | Current session-local monotonic book revision. |
| `archive_files(page_size=200)` | Iterate every regular expanded-EPUB file, including files outside the Resource model. |
| `read_archive_file(book_path)` | Read up to 5 MiB and return decoded `data`, SHA-256, and protection state. |
| `resources(types=None, page_size=200)` | Iterator of typed `Resource` values. |
| `list_resources(types=None, page_size=200, cursor=None)` | Return one bounded page of typed resources and an opaque `next_cursor`; intended for protocol adapters. |
| `text_resources()` | Iterator limited to current text resource types. |
| `resolve_path(book_path)` | Resolve a current book path to `Resource`. |
| `get_resource(resource_id)` | Fetch current resource metadata. |
| `read_text(resource)` | Dictionary containing `text` and `revision`. |
| `read_text_range(resource, start=0, max_utf16_units=1024 * 1024)` | Read a bounded UTF-16 range with revision and continuation metadata. |
| `read_many_page(resources, cursor=None)` | Read one host-bounded page of up to 100 requested resources and preserve `next_cursor`. |
| `read_many(resources)` | Up to 100 current text resources; continuation across the 6 MiB response budget is automatic. |
| `read_binary(resource)` | Read a binary resource up to 5 MiB and return decoded `data`. |
| `open_binary(resource)` | Open a context-managed, chunked snapshot reader for a binary resource. |
| `open_archive_file(book_path)` | Open a managed or unmanaged expanded-EPUB file as a chunked snapshot. |
| `materialize_temporary(resource=None, book_path=None)` | Copy one live resource into the session-private temporary directory. |
| `transaction(label, checkpoint="auto")` | Begin a staged `Transaction`. |

`Resource` contains `id`, `book_path`, `media_type`, `resource_type`,
`revision`, and `loaded`. Its ID is stable only while the current Book is open.

`get_compatibility_snapshot()` is a startup snapshot, not a general
synchronization API. Writes still go through revision-checked transactions.
Application and preferences paths are included
because the v1 container exposes them for Hunspell, Gumbo, and per-plugin
preferences compatibility.

`open_binary()` returns a `BinaryReader` with `size`, `sha256`, `revision`, and
`chunk_size` metadata. `open_archive_file()` uses the same reader and reports
`resource_id=None`/`revision=None` for unmanaged entries. Iterate
`reader.chunks()` or call `reader.read()`, then use `reader.close()` or a context
manager so the session-owned temporary snapshot is removed immediately.
Individual chunks are limited to 2 MiB. A session may keep at most 8 snapshots
totaling 1 GiB; all remaining snapshots are removed when the session ends.

`materialize_temporary()` accepts exactly one resource or Book path and no target
path. It reflects current in-memory text and returns `path`, `book_path`,
`resource_id`, `revision`, `size`, and `sha256`. A session may materialize at most
16 files totaling 512 MiB; they are deleted with the session. Modifying one does
not update the Book; use a transaction write method to import changes.

### `InputApi`

| Method | Behavior |
| --- | --- |
| `begin_epub(filename, size=None)` | Create an `InputWriter` for a basename ending in `.epub`. |
| `submit_epub(data, filename="input.epub")` | Upload a bytes-like EPUB in negotiated chunks and submit it. |
| `submit_epub_file(path)` | Stream an EPUB file without reading the whole file into Python memory. |

`InputWriter.write(data)` updates a client-side SHA-256 while sending chunks;
`InputWriter.finish()` asks the host to verify that hash, the optional declared
length, the 2 GiB limit, ZIP signature, EPUB mimetype/container, safe OPF path,
and required package/metadata/manifest/spine sections. A session may have one
input upload. Only input plugins may use these methods. Submission does not
replace the Book unless the plugin subsequently finishes successfully; upload,
validation, plugin, or load failure preserves the existing Book.

### `OutputApi`

`plugin.output.save_source()` saves to the current source EPUB and
`plugin.output.export_epub(path)` writes the current in-memory Book to an
absolute `.epub` path; the current path also selects source mode. Both use
Sigil's native save/export pipeline. Copy mode does not change the current
filename or modified state. Both return `exported`, `path`, and `mode`
(`source` or `copy`). Source mode requires an existing source path. Only output
plugins may call these methods.

### `EditorApi`

| Method | Behavior |
| --- | --- |
| `get_state()` | Return typed active resource, cursor, selection, revision, and `state_token`. |
| `get_selection()` | Return a typed `Selection`. |
| `get_open_tabs()` | Return resources loaded in editor tabs. |
| `apply_edits(edits, expected_revision, resource_id, label)` | Apply non-overlapping text edits to the active tab. |
| `replace_selection(text, expected_revision=None, resource_id=None, label=..., expected_state_token=None)` | Replace the active selection. |
| `insert_text(text, expected_revision=None, resource_id=None, label=..., expected_state_token=None)` | Insert at the active cursor. |
| `set_cursor(position, resource_id=None)` | Move the current editor cursor. |
| `set_selection(start, end, resource_id=None)` | Select a current editor range. |
| `open_resource(resource, position=None)` | Open/activate a resource and optionally reveal a UTF-16 position. |
| `reveal_range(resource, start, end)` | Open a resource and select a validated UTF-16 range. |

An edit can be a dictionary with `start`, `end`, and `text`, or a
`(start, end, text)` tuple. A request contains between 1 and 1000 edits. Ranges
must be in bounds, non-overlapping, and cannot split a UTF-16 surrogate pair.
The host sorts them in descending position order before applying them in one
edit block.

`state_token` fingerprints the active resource, content revision, cursor, and
selection range. `replace_selection()` and `insert_text()` use the token from
an automatically fetched state when their resource or revision is omitted. If
a plugin derives replacement text from an earlier `EditorState`, it must also
pass that state's `expected_state_token`; a moved cursor or selection then
returns `RevisionConflict` instead of applying text at the new position. The
host accepts an omitted token for compatibility with older raw v2 clients.

### `UiApi`

| Method | Behavior |
| --- | --- |
| `show_status(message, duration_ms=5000)` | Display a status-bar message for 0-60 seconds. |
| `show_message(message, title=None, level="info")` | Display an information, warning, or error dialog. |
| `confirm(message, title=None)` | Ask a yes/no question; No is the default. |
| `progress(label, total=0)` | Return a context-managed progress operation; `total=0` is indeterminate. |
| `choose_open_file(title=None, filter=None)` | Return a user-selected input path or `None` on cancel. |
| `choose_save_file(suggested_name=None, title=None, filter=None)` | Return a user-selected output path or `None` on cancel. |

The live runtime has no method-level permission gates. Call
`progress.update(value, label=None)` while working and `progress.end()` to
finish explicitly. Leaving the context also ends and hides progress even when
Python raises. Dialog text, labels, values, and status duration are bounded by
the wire contract. File dialogs expose only a path explicitly selected by the
user and do not read or write that path in the host.

### `EventsApi`

```python
plugin.events.subscribe("editor.activeChanged", "book.resourceChanged")
event = plugin.events.next_event()
print(event["name"], event["params"])
```

Supported events are `editor.activeChanged`, `editor.selectionChanged`,
`editor.cursorChanged`, `editor.contentChanged`, `book.resourceChanged`,
`book.resourceAdded`, and `book.resourceRemoved`. Subscriptions declared in
`plugin.xml` are installed at session startup. Every event contains
`book_revision` and `origin_session_id`; the
origin is this session for changes synchronously caused by its request and
`None` for external/user changes.

Editor event state contains selection ranges but omits selected text to keep
notifications bounded; call `editor.get_selection()` when the text is needed.

Cursor/selection events are coalesced over 50 ms and content/per-resource
changes over 100 ms. When a slow client fills the 4 MiB notification backlog,
events are dropped and the next event reports `dropped_events`.
`subscribe()` and `unsubscribe()` change the active event set. `poll()` consumes
an already queued event without blocking. `next_event()`
waits using the transport timeout. The SDK queues notifications received while
waiting for ordinary RPC results. Calls and event consumption on a single
connection must remain single-threaded. Both methods filter this session's own
events by default; pass `include_self=True` to receive them.

### `ValidationApi`

`plugin.validation.publish_results(results)` accepts dictionaries with `type`
(`info`, `warning`, or `error`), `message`, optional canonical `book_path`, and
optional `line`/`character` positions. Unknown positions are `-1`. Only
validation plugins may call it. A call atomically
replaces the Validation Results view and accepts at most 10,000 entries.

### `Transaction`

| Method | Behavior |
| --- | --- |
| `read_text(resource)` | Read staged content when present, otherwise live content. |
| `read_text_range(resource, start=0, max_utf16_units=1024 * 1024)` | Read a bounded range from live, modified, or newly staged text. |
| `replace_text(resource, text, expected_revision=None)` | Stage a whole-text replacement; the SDK switches to chunking above 4 MiB. |
| `begin_text_write(resource, size, expected_revision=None)` | Begin a chunked UTF-8 replacement up to 64 MiB. |
| `begin_text_add(book_path, size, media_type, ...)` | Begin a chunked UTF-8 resource addition up to 64 MiB. |
| `apply_edits(resource, edits, expected_revision=None)` | Compose patches against staged content. |
| `read_binary(resource)` | Read staged binary data when present, up to the 5 MiB inline limit. |
| `write_binary(resource, data, expected_revision=None)` | Stage a bytes-like replacement up to 256 MiB; the SDK switches to chunking above 4 MiB. |
| `begin_binary_write(resource, size, expected_revision=None)` | Begin a chunked replacement up to 256 MiB. |
| `write_binary_file(resource, path, expected_revision=None)` | Stream a local file through the chunked transaction writer. |
| `replace_package(text, expected_revision)` | Stage a complete OPF replacement after XML, version, manifest, and spine validation. |
| `update_metadata(items, expected_revision=None)` | Replace structured OPF metadata entries. |
| `update_spine(items, attributes=None, expected_revision=None)` | Replace structured spine itemrefs and update spine attributes. |
| `replace_archive_file(book_path, data, expected_sha256)` | Stage replacement of an existing untracked archive file. |
| `remove_archive_file(book_path, expected_sha256)` | Stage removal of an existing untracked archive file. |
| `add_resource(book_path, data, media_type, ...)` | Stage a manifested or unmanifested resource addition. |
| `remove_resource(resource, expected_revision=None)` | Stage removal while protecting OPF, nav, and the last XHTML. |
| `move_resource(resource, book_path, expected_revision=None)` | Stage a canonical Book-path relocation. |
| `rename_resource(resource, filename, expected_revision=None)` | Stage a filename change in the current folder. |
| `validate()` | Return conflicts without changing the Book. |
| `preview()` | Return counts and before/after lengths without changing the Book. |
| `commit()` | Revalidate, optionally checkpoint, and apply once per resource. |
| `rollback()` | Discard all staged data. |

The transaction implementation supports existing text/binary resources and
staged add/remove/move/rename operations. Binary and structure commits always
require one Checkpoint. A structural commit materializes additions, performs
filesystem relocation with OPF updates suppressed, parses and writes the OPF
once through `ApplyResourceBatch`, applies `UniversalUpdates` to non-OPF
references, then removes staged resources. Relocation cannot be combined with
staged text writes because the latter could overwrite link corrections.

If a live commit fails after applying one or more mutations, the host attempts
to compensate every applied text, binary, archive, package, path, and resource
change in reverse and releases the global writer lease. Managed resource
removals are backed up as a complete batch before the first file is deleted;
the in-memory resource objects are detached only after every deletion succeeds.
Restoration errors are reported explicitly and are never described as a full
rollback. This is process-local compensation, not a durable write-ahead log:
termination or power loss inside the commit window can still require recovery
from the pre-commit Checkpoint.

Newly staged text resources are addressable by the `staging_id` returned from
`add_resource()` or a chunked text writer. The same transaction can range-read,
replace, or patch that ID before commit; its staged revision starts at zero and
increments after each completed replacement or patch.

An authoritative package replacement can accompany resource structure
operations. The host verifies that its manifest exactly matches the final
add/remove/move set, that manifest IDs and hrefs are unique, that every spine
`idref` exists, and that the EPUB version is unchanged. In this mode the host
does not generate a second manifest rewrite; it applies the package once after
the physical structure changes. Larger reads use `open_binary()` streams;
larger writes use Begin/Chunk/End and are length/SHA-256 checked before staging.

`update_metadata()` and `update_spine()` are source-preserving structured
operations. They build a safe package model, apply the requested model change,
and patch that difference onto the original OPF source. An exact no-op returns
the original source. Unrelated comments, processing instructions, CDATA,
namespace prefixes, attribute quoting, line endings, and opaque nested extension
elements remain in place; ambiguous IDs/hrefs, undeclared names, malformed XML,
or unsafe extension collisions fail instead of falling back to DOM
serialization. The supplied metadata/items arrays are still replacements for
the modeled children, so omitting a modeled entry is an intentional removal.
New manifest and spine entries receive only namespace bindings used by their
names, attributes, or CURIE values; metadata-only `dc` and `opf` declarations
are not copied onto unrelated entries.
`replace_package()` is different by design: its complete `text` is authoritative
and therefore replaces the full OPF source supplied by the caller.

A staged package plan is bound to its OPF resource ID, numeric revision, and
exact raw source. Stage, preview/validate, checkpoint creation, and commit all
recheck that identity, so a host edit is rejected even if a numeric revision
observer has not run yet. Package preview entries include before/after UTF-16
lengths and SHA-256 digests. A changed package requires a recovery Checkpoint;
its OPF member is materialized from the pre-commit source bytes without updating
the publication timestamp or inserting a UUID into the live OPF. Commit returns
`checkpoint_created` and `checkpoint_book_id`. If the original encoding cannot
represent the current source, Checkpoint creation fails and the live package is
left unchanged.

`read_text_range()` uses UTF-16 offsets and returns `text`, `start`, `end`,
`total_utf16_units`, `revision`, `staged`, and nullable `next_start`. The first
range (`start=0`) also returns full-document `total_utf8_bytes` and `sha256`;
later pages omit those two expensive whole-document fields. A range is limited
to 1 Mi UTF-16 code units and never splits a surrogate pair.

`begin_text_write()` and `begin_text_add()` return a writer with `chunk_size`,
`max_size`, `expected_size`, `received`, `write(text, offset=None)`, `finish()`,
and `abort()`. Offsets are exact UTF-8 byte offsets. The host accepts 1 MiB
chunks, retains at most two uploads per session, validates length, UTF-8, and
SHA-256, and stages content only on `finish()`. Transaction commit, rollback,
or session shutdown removes unfinished temporary uploads.

`begin_binary_write()` returns a writer with `chunk_size`, `write(data)`, and
`finish()`; the finish call checks the declared length and SHA-256 before staging.
`write_binary_file()` uses that writer and does not load the entire file into
Python memory.

Each `update_metadata(items)` item contains string `name` and `content` values
plus an optional string-valued `attributes` object. The call replaces all
metadata children; prefixes must resolve to namespaces already available in the
package. Each `update_spine(items, attributes)` item contains a string `idref`
and optional string `id`, `linear`, and `properties` values. It replaces all
itemrefs, preserves unspecified existing spine attributes, updates the supplied
attributes, and verifies every `idref` against the manifest. Before applying
the spine, the host deterministically merges every manifested resource addition
already staged in the transaction into the staged OPF manifest. This allows a
new chapter/CSS/image set, metadata, and its final spine to validate and commit
atomically. Stage all additions before calling `update_spine()`; later additions
require another spine update before validation.

Archive-file methods cover EPUB entries that Sigil intentionally keeps outside
the `Resource` model, including `mimetype` and files under `META-INF`. Reads use
canonical paths and reject symlinks or paths outside the expanded Book root.
Writes use the SHA-256 returned by the read as their concurrency token and
always require a checkpoint. `mimetype`, `META-INF/container.xml`, the OPF, and
all managed resources are rejected by archive writes; use the resource/package
APIs where applicable.

## Revision and position rules

Resource and Book revisions are unsigned monotonic counters scoped to one live
session. They are concurrency tokens, not persistent identifiers. All writes
require the revision returned by the corresponding read. If content changes in
the meantime, the host returns `RevisionConflict`; a plugin must reread and
recompute rather than overwrite.

Editor positions are UTF-16 code-unit offsets because Qt uses UTF-16
`QTextCursor` positions. Python indexes are Unicode code-point offsets and are
not interchangeable when non-BMP characters occur. Prefer the offsets returned
by `EditorState` and `Selection`; do not derive them with Python `len()` unless
the plugin performs an explicit UTF-16 conversion.

## RPC protocol

The SDK and host use JSON-RPC 2.0 over one private local connection per session:

```text
[4-byte unsigned big-endian length][UTF-8 JSON object]
```

The normal message limit is 8 MiB and the absolute protocol limit is 32 MiB.
The first request must be `session.hello` with protocol version 1, API version
2, plugin name, and the one-time token. The server accepts one client, expires
the token after authentication, and is restricted to the current OS user where
Qt supports it.

The hello result includes `runtime_directory`, a per-user host location for
ephemeral coordination files such as MCP endpoint metadata. Plugins must create
their own session-specific child files, use restrictive permissions, and remove
them at shutdown. The directory is not an authorization boundary and must never
be used for EPUB content or durable plugin state.

The full implemented wire contract is `plugin-api-v2.openrpc.json`.

### Error codes

| Code | Python exception | Meaning |
| --- | --- | --- |
| `-32002` | `BookClosed` | The Book is no longer available. |
| `-32003` | `ResourceNotFound` | Resource ID or requested text resource is absent. |
| `-32004` | `RevisionConflict` | A write is based on stale content. |
| `-32005` | `InvalidPatch` | Text range or patch shape is invalid. |
| `-32006` | `TransactionRequired` | The requested checkpoint policy is unsafe. |
| `-32007` | `ValidationFailed` | Validation or required Checkpoint failed. |
| `-32008` | `PayloadTooLarge` | Request or response exceeds limits. |
| `-32009` | `Busy` | The session already has an active transaction. |
| `-32010` | `UnsupportedOperation` | The operation is invalid for this plugin type, resource, or protected target. |
| `-32011` | `TransactionNotFound` | Transaction ID is missing, stale, or foreign. |
| `-32012` | `SessionEnding` | The session is shutting down. |

## Security model

The local socket authenticates the launched process and protects the in-memory
Book RPC from unrelated local clients. It is not an operating-system sandbox,
and there is intentionally no method-level permission system. A Python plugin
runs with the same user account as Sigil and can use normal filesystem,
process, and network APIs. Install only trusted plugins. The API does not expose
the expanded Book root, but arbitrary Python may still access files allowed by
the operating system.

One write transaction is allowed at a time per book window. Each session
is limited to 512 requests/second, 8 binary read snapshots totaling 1 GiB, 2 binary write
uploads, 1 input upload, 16 materialized files totaling 512 MiB, 256 MiB per
chunked transaction binary, and a bounded 1000-block console.

## Plugin Logs

Open **Plugins → Plugin Logs** during or after a run. Filter the history by
plugin name, runtime, launch source, status, or run ID. Select a run to see the
latest events, including separately labeled stdout and stderr. The selected
run’s JSONL path is shown below the event view. Native Agent snippet tool
results include a `plugin_run_id` you can paste into the filter.

Sigil stores JSONL records in `plugin-logs/` under its preferences directory
(`SIGIL_PREFS_DIR` when set). Run records contain a unique ID, timestamps,
elapsed time, stream and host outcome. Live records also include the session ID
and handshake event. Live RPC traces record the method, request ID, response
size, elapsed time, and numeric error code when applicable. Commit recovery
records whether applied changes were rolled back and how many recovery errors
occurred. The log caps routine RPC, priority RPC and recovery events separately
and records omitted counts at completion. Snippet records include a SHA-256
source digest. The two output streams are ordered by when the host observes them. Legacy stdout also
carries the launcher’s result XML. Stderr can contain routine progress
messages. Check the host outcome for the run result.

The history view shows the most recent 128 KiB of the selected JSONL file.
The writer accepts up to 1 MiB or 4,096 output events per run and records
omissions at completion, including output discarded when the write queue fills.
If an application exits before writing a terminal event, its run appears as
`interrupted` after restart. Old records from closed application instances
are cleaned up when a new log writer starts, after 30 days. Logs retain text
printed by plugins, which can include EPUB content or sensitive values.

## Build, deploy and restore plugins

Use **Plugins → Build Plugin ZIP…** and select a plugin source folder containing
`plugin.xml` and `plugin.py`. Sigil builds and reopens the archive to verify its
contents. Install the exported ZIP through **Plugins → Manage Plugins**.
Use **Plugins → Plugin Version History…** to restore a saved version.

The ZIP has one top-level directory named after the source folder. Name the
exported ZIP after that directory, optionally followed by `_version`. The
directory name is the installation ID. The manifest supplies the display name
and the runtime. For reproducible output, the builder uses sorted UTF-8 entry
paths, stored entries, a fixed timestamp and fixed ZIP permissions. Source
inventory limits apply to paths, entry counts and bytes. Default discovery
excludes hidden files, tests, fixtures, EPUBs, caches, logs and common local
credential files. An Agent can pass an explicit list of eligible relative paths.

Managed artifacts live in `plugin-artifacts/` under the preferences directory.
New builds return a durable `<plugin-id>.zip` below the archive digest. The
Agent's build and smoke-test tools accept the ID of a temporary Book project.
Their manifests record archive and source SHA-256 digests, target runtime,
builder and host API fingerprint, and dependency-lock digest when present.
Source or lock-file edits require a fresh build before managed installation or
export. Archive verification checks package integrity and the manifest. Actual
plugin behavior is verified by running fixtures against the target runtime.
The Live v2 development smoke test binds its result to the candidate digest
and run ID and skips interactive presentation.

Manage Plugins and Agent deployment tools use the same installer. It verifies a
staged candidate before switching directories, refreshes the plugin registry
and menus, and moves the prior code into version history. Updates preserve the
active plugin preferences. Rollback verifies the saved digest and restores the
code and preference snapshot together. The outgoing version is saved so it can
also be restored. Sigil runtime overrides and EPUB content follow their existing
settings and undo mechanisms.

Deployment uses locks shared by Sigil instances using the same preferences
directory. An active Legacy run or Live session prevents changes to its
installed plugin until it ends. A digest mismatch reports an installed-version
conflict. After an interrupted switch, startup uses the journal in
`plugin-deployments/` to restore the previous version or finish cleaning up a
committed deployment. If recovery cannot verify its inputs, it keeps the journal
and available directories for inspection. Keep this directory with the profile
when backing up plugin history. It includes plugin preference snapshots.

Builds, installs, updates, recoveries and rollbacks appear in **Plugin Logs**.
Deployment events include the applicable archive and source digests. Installed
Legacy and Live runs also record their source digest so they can be matched to
the deployed version.

### Plugin engineering audit

The v0.2 PRD pins `71e3f601aa01be9d87ba03643e2bdabe0a0be5db`.
The first implementation uses that commit and starts with shared run
history from milestone M1. The local source audit found these integration
points and gaps.

| Area | Finding and implementation consequence |
| --- | --- |
| Agent interaction | `MainWindow::UpdateAgentEditorContext` and `UpdateAgentSelectedFilesContext` supply passive editor and Book Browser context. Active requests now suspend the current tool batch, preserving the original call ID and book session. Confirmed Code View samples carry resource revisions and UTF-16 coordinates. |
| Launch and completion | `ExecutePluginByName` handles menu, quick launch and Automate. Legacy `PluginRunner` interprets launcher XML and imports results after process exit. Live `PluginSession` handles `session.finish` and process exit, and its manager handles input-book replacement. Both protocols contribute host-side outcomes to run history. |
| Concurrency | The Live manager and writer lock belong to each MainWindow. Snippets use the Live launcher. Their synchronous caller already waits using a Qt event loop. Shared log persistence uses a separate writer and a per-process ownership lock. |
| Deployment | `PluginDB::add_plugin` and Agent tools use staged extraction, identity and digest checks, a journal and version backups. The runtime holds a lease on the installed directory until its process closes. |
| Integration host | The repository has a macOS Ninja Debug harness that relinks a temporary executable using the real application objects, Python launcher and isolated preferences. It can validate plugin and fixture behavior in the same host used by Sigil. Windows and Linux need separate runtime verification. |

The shared infrastructure covers local run history, Live RPC and compensation
traces, and active Agent sampling with tool-call continuation.
[Native Agent interaction](NativeAgent.md#运行中的取样)

Temporary authoring workspaces now share the Book's workspace parent, with
source edits, local reference lookup and Live v2 command smoke tests available
to the Agent. Durable multi-book projects, Agent log queries, external directory
enumeration and write-capable fixture coordination are subsequent phases. The
Live launcher uses `Plugin::set_root_path` to run from a disposable candidate
directory. The Legacy GUI runner resolves the installed name via PluginDB, so a
Legacy engineering verifier needs its own runtime target and preferences.

### Ruby authoring trace follow-up

The supplied two-turn trace recorded 43 tool calls, including 26 generic Python
runs and one manual path selection. The first candidate used Legacy v1. One
probe guessed a nonexistent `Resource.resource_id` attribute and the first
build used a nested `engine` element. The second turn switched to v2, verified
parts of the logic with UI stubs and changed the whole-word count from 999 to
997. Both versions were deployed even though the requests asked for source
creation and migration.

The authoring workflow now generates a v2 manifest and temporary project,
publishes field-specific manifest errors, exposes the local SDK and Python
references, and records read-only evidence from the real candidate launcher.
The engineering skill keeps packaging and deployment intent distinct and calls
for preserving behavior during migration. The trace itself contains no
installed-candidate launcher validation.

## Verification

The CTest suite covers archive/input validation, frame limits,
metadata/runtime selection, OpenRPC/dispatcher parity, the SDK, examples,
bilingual documentation coverage, real launcher/transport handshakes, UTF-16
patches, transactions, rollback, and the writer lease. The plugin log unit test
covers independent streams, multibyte decoding, truncation, interrupted runs
and retention. The macOS Debug integration tests launch Legacy and Live Python
processes against fixture books, check persisted run outcomes and RPC recovery,
and verify the Plugin Logs menu and run ID filter. The deployment tests cover
deterministic ZIPs, process exit during update and rollback, digest conflicts,
active sessions, v1 to v2 updates and restoration through the version history.
They also cover process-kill recovery,
compensation after failed mutations, and writer reacquisition. Active-editor
UI restoration and the Windows/Linux runtime matrix require separate
acceptance. [Live Python plugin audit](LivePythonPluginSecurityAudit.md)

Run the suite with these commands.

```sh
cmake -S . -B cmake-build-debug -DBUILD_TESTING=ON
cmake --build cmake-build-debug -j2
ctest --test-dir cmake-build-debug --output-on-failure
```

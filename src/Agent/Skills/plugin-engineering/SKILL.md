---
name: plugin-engineering
version: 1
description: Create, update and test Sigil plugins for the open Book. Use for 编写插件, 插件 API, 插件升级, and plugin development.
triggers: [插件, 外掛, plugin, plugins, live v2, legacy v1]
requires_capabilities: [plugin.api.search, plugin.project.create, plugin.fs.write, plugin.package.build, plugin.test.run]
allowed-tools: [plugin.api.search, plugin.api.read, plugin.env.probe, plugin.project.create, plugin.project.list, plugin.project.import, plugin.fs.list, plugin.fs.read, plugin.fs.write, plugin.fs.patch, plugin.fs.rename, plugin.fs.delete, plugin.check, plugin.test.run, plugin.package.build, plugin.release.inspect, plugin.install, plugin.update, plugin.version.list]
requires_book: true
metadata:
  sigil.category: "plugin"
---

# Plugin development

1. New plugins target Live v2. Select Legacy v1 for explicit upstream
   compatibility. Query the local API reference (for example, search
   `Resource` or `read_many` in `live-v2`). Probe package imports when needed.
2. Use `plugin.project.list` to resume an existing project or
   `plugin.project.import` for an installed plugin. For new work, use
   `plugin.project.create`. The host supplies the temporary workspace and
   starter manifest. Reserve a path picker for an actual external input or a
   user-specified destination. Use `plugin.fs.write` for complete files.
   Prefer `plugin.fs.patch` with unique exact context for small edits. Read
   inclusive line ranges with `start_line` and `end_line`. Use the latest
   project revision for each write, patch, rename or delete.
3. Prefer the native v2 UI API and standard library when they fit the request.
   Match the requested outputs and scope. During API migration preserve the
   previous counting rules, report format and other behavior unless the user
   requests a change. Compare against the same input where possible.
   Keep reporting logic independent of dialogs. A read-only task can use
   `plugin.book.text_resources()` and `read_text(resource)["text"]`; do not
   guess SDK attributes or change the EPUB just to verify a plugin.
4. Run `plugin.check` first for manifest, syntax, entry point and possible
   legacy calls. Use `plugin.env.probe` for dependencies. Run `plugin.test.run` for a Live v2 edit or validation candidate with a
   read-only smoke path. The tool builds the archive and runs that candidate
   through the real launcher on the current Book. It records the source digest
   and run ID and skips interactive UI. For text transactions on existing
   resources, run with mode `sandbox_copy` to commit into a private copy and
   inspect the diff and XML checks. This isolates Book writes only. Structural
   edits, package changes and UI acceptance need separate tests. Legacy and other unsupported cases
   can still be packaged with `plugin.package.build`.
5. Return the usable ZIP path, the verified runtime, and the actual test status.
   Install or update when the user asks for deployment. Creating a plugin or
   converting it to another API is a source task. Ask about behavior changes
   when migration cannot preserve the user's existing output.

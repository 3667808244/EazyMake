# 8. Utils tools (clangd integration)

`ezmk utils <name>` runs Lua-based tools. Some are built in; others come from installed
`type = "utils"` packages.

## Built-in: `ezmk project cc`

Generates a `compile_commands.json` so editors and language servers (clangd) understand
your build:

```bash
$ ezmk project cc
$ ezmk project cc -o build/compile_commands.json   # custom output path
```

> The older spelling `ezmk utils cc` still works but is **deprecated since 1.2.0**
> (it prints a hint pointing at `ezmk project cc`) and is removed in 2.0.0. The command
> writes the file silently — no success line is printed (only a warning when no sources
> are found).

Point clangd at it (usually automatic if the file is in the project root) and you get
accurate completion, go-to-definition, and diagnostics matching your `ezmk.toml` flags
and include dirs.

## Installing more tools

Utils tools ship as packages:

```bash
$ ezmk pkg install some-utils-pkg
$ ezmk utils <tool-name> [args...]
```

Everything after the tool name is passed through to the tool.

## Writing your own (quick taste)

A utils package is a project with `type = "utils"` and a `[utils]` table listing tools;
each tool is `utils/<name>.lua`. Scripts use the sandboxed `ezmk.*` API (23 functions:
project info, compile options, filesystem, process, logging, JSON, paths):

```lua
-- utils/hello.lua
ezmk.info("project: " .. ezmk.project_name())
for _, src in ipairs(ezmk.list_sources()) do
    ezmk.info("  " .. src)
end
```

```bash
$ ezmk project new mytools --type utils
$ ezmk utils hello
```

The sandbox removes `os`/`io`; run external commands via `ezmk.run()`, and
`ezmk.file_write()` refuses paths outside the project root. Packages can further
restrict access with `[utils.permissions]`.

See [`docs/online/en/utils.md`](../../../online/en/utils.md) for the full plugin API and permission model.

---

That's the tour. You can now scaffold, configure, build incrementally, use profiles and
parallelism, pull in packages, watch, hook into the build, and integrate with clangd.
For exact semantics of any command or option, [`docs/online/en/cli.md`](../../../online/en/cli.md) is the
authoritative reference.

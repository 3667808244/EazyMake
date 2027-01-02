# 用户级配置 `config.toml`

> 项目级配置（`ezmk.toml`）见 [project-config.md](project-config.md)；全局级配置见 [global-config.md](global-config.md)。

用户级配置只影响当前用户，是「全局 < 用户 < 项目」三层中的中间层。未创建该文件时行为与之前完全一致。

## 位置

| 平台 | 默认路径 |
|------|----------|
| Linux | `$XDG_CONFIG_HOME/ezmk/config.toml`；未设置 `XDG_CONFIG_HOME` 时为 `~/.config/ezmk/config.toml` |
| Windows | `%USERPROFILE%\.ezmk\config\config.toml` |
| 覆盖 | 环境变量 `EZMK_USER_CONFIG_DIR` 指定的目录下的 `config.toml` |

可用 `ezmk --config <file>` 临时替换用户级文件（全局级仍生效）；`--no-config` 跳过两级配置。

当全局级与用户级文件都不存在时，首次运行会在上述用户级位置生成一份**全注释模板**。它不会覆盖已有文件、不会写全局目录，且因为所有键都被注释，生成前后默认行为完全一致。`--no-config`、显式 `--config`、已存在的全局/用户文件、或 `EZMK_NO_AUTO_CONFIG=1` 会禁止生成；写入失败只告警并继续。

## 用命令行管理配置（1.5.5+）

- `ezmk config show [--user|--global]` 把有效且展开全部键的 TOML 输出到 stdout（内置默认 → 全局级 → 用户级）；`--global` 只到全局层。输出不包含项目配置、`--config` 或环境变量等运行时覆盖，顺序稳定、无 ANSI 转义，便于 diff。
- `ezmk config edit [--user|--global] [--editor=<command>]` 打开标准用户级/全局级文件，缺失时创建全注释模板。编辑器顺序：`--editor` → `EZMK_EDITOR` → Unix 的 `VISUAL`/`EDITOR` → `[settings].editor` → 平台候选；Windows 不读取 `VISUAL`/`EDITOR`。CI 模式下直接返回，既不建文件也不启动编辑器。
- `ezmk config reset [--user|--global] [--no_backup]` 先把现有文件复制为带 UTC 时间戳的 `config.toml.bak.<时间>`，再删除；`--user` 随后重建全注释模板，`--global` 只删除。备份绝不覆盖已存在的同时间文件。

本组命令只管理标准用户级/全局级文件，拒绝 `--config`/`--no-config`，不会触碰项目配置、包、仓库或缓存。详见 [`config` 命令参考](cli.md)。

## 合并与优先级

从低到高：

1. 内置默认值
2. 全局级 `config.toml`
3. 用户级 `config.toml`（本文件）
4. 项目级 `ezmk.toml`（仅部分键可覆盖，见下）
5. 命令行 / 环境变量（`--config`、`--lang`、`--color`、`-j` 等）

`[settings]` 与 `[future]` 逐键覆盖；`[base_dir]` 按作用域分别保存，不会互相覆盖。

## `[base_dir]`

| 键 | 类型 | 说明 |
|----|------|------|
| `installed_packages` | string | 用户级包的安装目录；影响 `pkg install -u` / `pkg list -u` |
| `repo_cache` | string | 用户级仓库缓存目录；影响 `repo add -u` 等 |
| `examples` | string | `ezmk example` 省略 `-o` 时的输出根目录 |
| `logs` | string | 文件日志目录；启用后写 `<logs>/ezmk.log` |

路径规则：

- 相对路径相对于 **config.toml 所在目录** 解析（不是当前工作目录）。
- 支持 `~`、`~/`、`~\` 展开。
- 用户级 `examples` / `logs` 优先于全局级；`installed_packages` / `repo_cache` 按 scope 各取所属层。

## `[settings]`

| 键 | 类型 | 默认值 | 说明 |
|----|------|--------|------|
| `natural_language` | string | `"auto"` | 界面语言；`auto` 表示按系统检测。优先级：`--lang` > `EZMK_LANG` > 本键 > 系统 |
| `color_mode` | string | `"auto"` | `auto` / `off` / `16colors` / `256colors` / `truecolor` |
| `color_theme` | string | `"default"` | 预留主题名；当前仅接受 `default` |
| `log_level` | string | `"info"` | `off` / `error` / `warn` / `info` / `debug`；`fatal` 始终输出 |
| `ci_mode` | string | `"off"` | CI 模式：`off` / `normal` / `jsonl`（大小写不敏感）。`normal` 拒绝隐式确认（显式 `-y` 仍可确认）；`jsonl` 额外把每条日志输出为单行 JSON。`EZMK_CI_MODE` 覆盖此键（1.5.1+） |
| `compiler_output` | string | `"warning"` | 编译成功时诊断输出策略：`always` / `warning` / `error`。`warning` 仅在输出包含警告时显示；`error` 抑制编译成功的输出；编译失败始终显示诊断 |
| `linker_output` | string | `"warning"` | 链接/归档成功时诊断输出策略：`always` / `warning` / `error`。`warning` 仅在输出包含警告时显示；`error` 抑制链接成功的输出；链接失败始终显示诊断 |
| `cxx` | string | 空 | C++ 编译器路径；空 = `$CXX` / 自动探测；相对路径按项目根解析 |
| `cc` | string | 空 | C 编译器路径；空 = `$CC` / 自动探测 |
| `linker` | string | 空 | GCC/Clang 链接驱动；空 = 使用 `cxx` |
| `use_cache` | bool | `true` | 全局缓存开关；`false` 等价于构建与测试编译传 `--disable-cache` |
| `network_timeout` | int | `0` | 单次网络操作超时秒数；HTTP 下载为 0 时不超时，而 **git clone/pull 在 0 时兜底 300 秒**；范围 0..3600。非 TTY 环境自动设置 `GIT_TERMINAL_PROMPT=0` |
| `retries` | int | `0` | HTTP 下载与 git clone/pull 网络失败后的重试次数；范围 0..10 |
| `proxy` | string | 空 | HTTP 下载与 git clone/pull 的 HTTP/HTTPS 代理地址；空 = 继承环境变量/系统设置；环境变量优先 |
| `install_prefix` | string | 空 | 用户级安装前缀；空 = 平台默认；CLI `--prefix` 与项目 `[install].prefix` 优先 |
| `initial_commit` | bool / string | 未设置 | `true` 用默认消息；字符串作为提交消息；仅在 `git init` 成功后执行 |
| `auto_init_git` | bool | `true` | `ezmk project new` 是否执行 `git init` |
| `gen_gitignore` | bool | `true` | 是否生成 `.gitignore` |
| `gen_readme` | bool | `true` | 是否生成 `README.md` |
| `gen_agent_md` | bool | `true` | 是否生成 `AGENTS.md`；与 `gen_agent_skills` 同时开启时追加技能列表、说明与生成目录 |
| `gen_agent_skills` | bool / string | `true` | 将 4 个 `ezmk-user-*` 技能生成到 `.claude/skills` / `.github/skills` / `.agents/skills`。`true` = 全部（默认：`claude,copilot,agents`）；字符串为 `claude` / `copilot` / `agents` / `all` 的逗号列表（别名：`claude-code`、`github`、`codex`、`gemini`）；空串或 `false` 关闭 |
| `default_project_type` | string | `"executable"` | `project new` 未传 `--type` 时的类型 |
| `default_language` | string | `"C++17"` | 新项目默认语言标准；非法值加载即报错 |
| `default_project_version` | string | `"0.1.0"` | 新项目默认版本；不得为空 |
| `default_compile_flags` | string[] | `["-Wall", "-Wextra"]` | 新项目默认 `[compile].flags` |
| `build_dir` | string | `"build"` | 默认构建目录；项目可用 `[project].build_dir` 覆盖。**必须是相对路径**（相对项目根）；绝对路径加载即报错，避免多个项目共享对象目录 |
| `default_jobs` | int | `0` | 默认并行度；`0` = 自动；上限 1024 |
| `test_timeout` | int | `30` | 测试默认超时秒数；`0` = 不超时。内置 ezmk 框架默认 30s；Catch2 在未显式配置时**不超时**（dev.6 R-03） |
| `test_report_dir` | string | `".ezmk/test-results"` | 默认测试报告目录（相对项目根） |
| `watch_debounce_ms` | int | `300` | watch 去抖毫秒；`0` 表示回退默认 300，显式值 50..5000 |
| `watch_ignore` | string[] | `[]` | 额外忽略前缀（相对项目根）；项目级 `[watch].ignore` **追加**在本值之后 |
| `pack_format` | string | `"tar.gz"` | `tar.gz` / `zip` / `tgz` |
| `pack_output_dir` | string | `"."` | 默认打包输出目录（相对进程 CWD） |
| `pack_name` | string | 空 | 归档 basename；空 = `<name>-<version>` |
| `pack_exclude` | string[] | `[]` | 额外排除的目录名 / 扩展名；项目级 `[pack].exclude` **追加**在本值之后，内置排除仍生效 |
| `default_pkg_scope` | string | `"project"` | `pkg install` 未给 scope 时的默认：`project` / `user` / `global` |
| `auto_install_deps` | bool | `true` | 缺依赖时是否自动安装；`false` 直接报错 |
| `scan_skip_dirs` | string[] | `[]` | `workspace scan` 额外跳过的目录名 |
| `git_path` | string | `"git"` | git 可执行文件路径 |
| `editor` | string | 空 | 编辑器可执行文件；`EDITOR`/`VISUAL` 优先，空则自动探测。整串按一个可执行路径处理，**不支持带参数**（如 `"code -w"`），需要参数请用 `EDITOR` 包装脚本 |
| `auto_pack` | bool | `false` | `static` 项目在 `build`/`run` 成功后自动打源码包 |
| `extra_lang_dir` | string | 空 | 自定义语言文件（`<lang>.json`）的平铺目录。与内置语言同名的条目优先覆盖内置文案；目录缺失/不是目录或 JSON 非法时给出警告并回退到内置语言。启动时加载一次，不支持热重载。相对路径相对于 config.toml 所在目录解析 |
| `custom_files` | string | 空 | `ezmk project new` 会将该目录的内容复制到新项目根目录。路径必须存在且为目录。条目与 `project new` 生成的文件或目录同路径时会报错，不会覆盖。相对路径相对于 config.toml 所在目录解析 |
| `auto_update_compile_command` | bool | `true` | 每次构建成功后重新生成项目根目录的 `compile_commands.json`，内容与 `ezmk project cc` 一致。显式 `false` 关闭此触发；`[compile].compile_commands = true` 与 `--compile-commands` 仍会触发生成 |

## 项目级可覆盖 / 追加的键

| 用户级键 | 项目级覆盖 / 追加 |
|----------|------------|
| `build_dir` | `[project].build_dir` |
| `default_jobs` | `[compile].jobs`（`0` 表示自动） |
| `test_timeout` | `[test].timeout` |
| `test_report_dir` | `[test].report_dir` |
| `watch_debounce_ms` / `watch_ignore` | `[watch].debounce_ms` / `[watch].ignore` |
| `pack_format` / `pack_output_dir` / `pack_name` / `pack_exclude` | `[pack].format` / `.output_dir` / `.name` / `.exclude` |
| `auto_install_deps` | `[pkg].auto_install` |
| `scan_skip_dirs` | `[workspace.options].scan_skip` |

产物命名 `[project].output_name` 只属于项目级。标量键是**覆盖**；`ignore` / `pack_exclude` 是**追加**（项目在用户/全局值之后追加，不能清空）。

## `[future]`

实验性功能开关放在 `[future]` 节中，与 `[settings]` 同级，仅全局与用户级 `config.toml` 接受该节，项目级 `ezmk.toml` 不接受。所有开关默认关闭（需显式开启）；用户级按现有层叠规则逐键覆盖全局级。

`[future]` 面向前向兼容：未知键只输出 warning 并忽略，已知键仍保持严格类型校验；其他配置节的严格校验不变。

| 键 | 类型 | 默认值 | 说明 |
|----|------|--------|------|
| `cmake_import` | bool | `false` | 为 CMake 导入（`ezmk project import --from cmake`，dev.6）预留的门控开关；当前版本仅解析配置 |
| `vcpkg` | bool | `false` | 为 vcpkg 集成（dev.7）预留的开关；当前版本仅解析配置 |
| `vcpkg_root` | string | 空 | 为覆盖 vcpkg 根目录预留；空 = 未设置。相对路径相对于 config.toml 所在目录解析 |
| `vcpkg_triplet` | string | 空 | 为覆盖 vcpkg triplet 预留；空 = 未设置 |

## 示例

~~~toml
[base_dir]
installed_packages = "~/ezmk/pkg"
repo_cache = "~/ezmk/repo"
examples = "~/ezmk/examples"
logs = "~/ezmk/logs"

[settings]
natural_language = "zh"
color_mode = "auto"
log_level = "info"
default_jobs = 4
test_timeout = 60
watch_debounce_ms = 300
pack_format = "zip"
default_pkg_scope = "user"
auto_install_deps = true
git_path = "git"

[future]
cmake_import = true
~~~

## 注意

- 加载配置不会创建目录、不会写文件；只有实际使用 `logs` 等功能时才创建。
- 未知键、类型错误、非法枚举、越界值都会立即报错；例外是 `[future]` 中的未知键，只输出 warning 并忽略。
- 文件日志写入失败只警告一次并降级为仅终端输出，不影响命令结果。

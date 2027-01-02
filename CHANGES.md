# 更新日志

1.x.x 系列的更新历史与 API 稳定性说明见 [res/1.x.x_changes.md](res/1.x.x_changes.md)。

## 1.99.0-dev.3（2027-01-02）

### 新增
- 全局/用户 `config.toml` 新增 `[settings].extra_lang_dir`（字符串路径，默认空）：平铺（不递归）加载 `<lang>.json`，同名语言条目覆盖内置语言；目录缺失/非目录/非法 JSON 仅 warning 并回退内置；启动时加载一次，无热重载。相对路径按所在配置文件的目录解析。
- 新增 `[settings].custom_files`（字符串目录路径，默认空）：`ezmk project new` 创建项目时把目录内容复制到新项目根；路径须存在且为目录；与内置生成文件同路径时报错拒绝（不静默覆盖），且在任何文件写入前校验。
- 新增 `[future]` 实验性开关表（仅全局/用户 `config.toml`，与 `[settings]` 同级）：已知键 `cmake_import`、`vcpkg`、`vcpkg_root`、`vcpkg_triplet`（默认关/空，分别为 dev.6/dev.7 预留）；未知键仅 warning 并忽略，已知键严格类型校验（不接受整数代布尔）。
- 新增 `[settings].auto_update_compile_command`（bool，默认 `true`）：每次构建成功后自动生成项目根 `compile_commands.json`，内容与 `ezmk project cc` 一致。
- 新增 4 个 `project new` 错误 i18n 键（en/zh）：`custom_files` 缺失/非目录/与内置文件冲突/目录不可读；i18n 共 476 键。

### 行为变更
- 默认值调整：`compiler_output`、`linker_output` 由 `error` 改为 `warning`；`gen_agent_md`、`gen_agent_skills`、`auto_update_compile_command` 默认 `true`（`gen_agent_skills = true` 表示全部 `claude,copilot,agents`）。显式配置仍覆盖默认值；不自动改写既有配置或项目文件。
- `[compile].compile_commands` 与 `--compile-commands` 行为不变；与 `auto_update_compile_command` 之间为逻辑或。
- `[future]` 仅存在于全局/用户配置；项目级 `ezmk.toml` 不新增该节，严格校验不变。

### 文档
- 同步 `docs/online/{en,zh}/user-config.md`、`global-config.md`、`project-config.md`、`cli.md` 与 `docs/unix-man/ezmk.toml.5`；默认配置模板注释同步。`scripts/check-config-docs.py`、`scripts/check-i18n.py`、`scripts/check-man-sync.py` 均通过。
- 全量回归：`bash build.sh test-all` 零失败（1294 用例 / 9013 断言 / 6 跳过 / 0 失败，2027-01-02）。

### 已知限制
- `[future]` 开关当前只解析并回填 `ezmk config show`，实际消费者在 dev.6（CMake 导入）/dev.7（vcpkg）接入。
- `extra_lang_dir` 仅启动时加载一次，运行期不热重载；仅平铺目录，不递归子目录。
- `custom_files` 仅在 `ezmk project new` 创建时复制，后续不重新同步。

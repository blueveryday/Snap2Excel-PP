# AGENTS.md

## 强制测试项：结果对比无偏差

本项目是「逐单元格与 PaddleX / PaddleOCR 对齐」的识别工具，识别结果的任何一格变化都可能是回归。
因此，**只有改动了会影响识别结果的相关功能时才必须做「结果对比无偏差」这一项**；与识别结果无关的改动不做此测试。

必须做（示例）：
- 模型、前后处理或流水线参数改动；
- 识别 / 表格重建 / 单元格匹配 / 输出逻辑改动（如 `src/recognizer.cpp`、`src/pipeline.h`、`src/preprocess.h`、`src/wired_grid.h`、`src/models.h` 等）；
- 上述相关的 Bug 修复与发布前验收。

不需要做：
- 纯文档、注释、构建脚本、CI 配置、官网 / GUI 文案等你确认不影响识别结果的改动。

做时必须逐单元格对比，不得省略、不得只做编译通过或人工目测。

### 执行方式

1. 先完成构建，确保 `build\Snap2Excel-PP-cli.exe` 是最新产物。
2. 在仓库根目录运行：

   ```bat
   python tools\verify_golden.py
   ```

   脚本会扫描 `verify\public\`（已提交的公开语料）与 `verify\private\`（本地语料）下的每张图片 / PDF 运行 CLI，把实际结果写到 `out\verify_actual\`，再与图片同目录的 `<图片名>.xlsx` 逐单元格比对。

### 通过标准

- 每张图片都输出 `0 mismatched cell(s)`；
- 脚本最后一行形如 `N/N image(s) match, 0 failed`，其中 `N` 为 `verify\public\` 与 `verify\private\` 下参与严格比对的样例数量（完整本地语料当前为 8，含 6 张图片与 2 个电子版 PDF；仅克隆仓库时公开语料为 6），且两个数字相等；
- 脚本退出码为 `0`。

任一图片出现不一致、缺参考文件、识别失败或退出码非 `0`，本次测试即判定失败，改动不得视为完成。

### 约束

- 与图片同目录的 `<图片名>.xlsx` 是已验收版本生成的**参考结果**，测试时不得覆盖（实际输出只写 `out\verify_actual\`）。
- **不得为了让测试通过而修改参考结果**。若确认参考结果本身有误或需要更新基线，必须先向用户说明哪些单元格发生变化、原因是什么，得到同意后再重新生成，并在变更说明中注明。
- `verify\public\` 是已提交的公开语料，`verify\private\` 是本地测试语料（已在 `.gitignore` 中忽略）。新增图片时，必须同时生成对应的参考 `.xlsx`，并说明该文件是新基线；需要公开的语料放入 `verify\public\`，含敏感/真实数据的放入 `verify\private\`。
- 若某张图片的参考结果需要用非默认流水线参数生成（如 `--enhance-watermark`），必须同时把该参数登记到 `tools\verify_golden.py` 的 `IMAGE_ARGS`，保证参考与实际输出使用同一套参数。
- CLI 与 GUI 共用同一套识别流水线（`src/recognizer.cpp`），因此该对比同时覆盖 GUI 的识别结果。

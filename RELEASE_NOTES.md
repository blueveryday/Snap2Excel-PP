## Snap2Excel-PP v1.3.0

本次为重大架构与能力升级版本：本地推理引擎全面迁移至 **ONNX Runtime DirectML + OpenVINO**（并支持可选 **CUDA 12 / cuDNN 9** 加速），新增**交互式图像净化编辑器**与 **4 组 14 项细粒度图像增强**，大幅强化极长表、超宽表、无线/三线表及 PDF 表格恢复能力，同时实现**完全绿色便携化**、**WPS/XLSX 自适应排版导出**、**GUI 脚本化配置**与**二进制差分增量更新**。

### 发布包

| 资产 | 大小 | 说明 |
| --- | --- | --- |
| `Snap2Excel-PP-win64.zip` | ~78.5 MB | **标准主包（推荐）**：GUI（支持 `--image --run --export` 脚本化调用）+ ONNX Runtime DirectML 1.24.4 + OpenVINO 2026.3.1（CPU / Intel GPU）+ PDFium + 原生 `llama.cpp`（CPU + Vulkan），开箱即用、零 Python 依赖 |
| `Snap2Excel-PP-cuda-vlm.zip` | ~721 MB | **CUDA VLM 加速包**：解压合并至程序目录，为 MinerU2.5-Pro Standard / Advanced 提供 CUDA 12 加速（`ggml-cuda.dll`） |
| `Snap2Excel-PP-cuda-ocr.zip` | ~1.57 GB | **CUDA OCR 加速包**：提供 `onnxruntime_providers_cuda.dll` 与 CUDA 12.8 / cuDNN 9.8 运行时，加速本地 OCR / 表格检测 |
| `Snap2Excel-PP-win64-cuda-full.7z` | ~1.43 GB | **完整 CUDA 一体包**：主包 + CUDA OCR + CUDA VLM 一体化压缩包（7z），无 NVIDIA 显卡时自动回退 OpenVINO / DirectML / Vulkan / CPU |
| `Snap2Excel-PP-diff-1.2.0-to-1.3.0-*.zip` | 48.7 MB – 1.62 GB | **增量差分更新包**：供软件内自动更新器按当前安装变体自动拉取，手动下载用户无需下载 |

> 发布包不再附带独立的 `Snap2Excel-PP-cli.exe`。日常使用与自动化脚本请直接调用 `Snap2Excel-PP.exe`；如需独立命令行批量工具，可通过 `build_cmake.bat` 或 `build.bat` 从源码构建。

### 核心更新

#### 推理引擎与模型分发
- **迁移至 ONNX Runtime DirectML + OpenVINO + CUDA 12 EP**：
  - 彻底替换早期 Paddle Inference，本地模型改为 ONNX 格式（`model.onnx` + `inference.yml`）。
  - **自动（默认）**：无 CUDA 12 EP 时，卷积密集的 `det` / `cell` 动态走 OpenVINO 加速；Intel 核显 / 独显支持 `cell_det` 与 `rec` 静态形状快路径及磁盘内核缓存。
  - **主包内置 DirectML GPU 加速**：无需额外装包即可在 NVIDIA / AMD / Intel 显卡上启用 GPU 推理；NVIDIA 显卡用户可按需叠加 CUDA 12 加速包。
- **自建 ModelScope 模型镜像与可取消下载**：
  - ONNX OCR 模型与 MinerU2.5-Pro VLM GGUF 权重均托管至项目自有 ModelScope 镜像，按文件按需下载，模型准备阶段支持实时进度显示与随时取消。

#### 交互式图像净化编辑器与细粒度增强
- **三模式全画布图像净化编辑器**：
  - 点击预览区 **清理** 展开全画布编辑条，提供 **智能消除 / 橡皮擦 / 裁剪** 三种模式与 **保护画笔**。
  - 支持 **红/蓝印章透明通道恢复**、**FFT 二维自相关周期性平铺水印消除**、斜向水印检测优化、视口锁定分屏对比、高分辨率预览缓存、长截图适配、90° 旋转、撤销/重做及多页 PDF 同步。
- **4 组 14 项细粒度图像增强**：
  - 细分为 **构图裁剪与几何矫正**（留白裁剪、去窗口边框、表格 ROI、透视纠偏、倾斜校正）、**干扰与色彩处理**（深色反色、水印、红章）、**扫描画质增强**（背景归一化、去噪、淡印增强、锐化）与 **识别与网格辅助**，并引入模型优先预处理门控与 **自动页面方向校正**。

#### 表格识别与结构恢复
- **自研算法回归默认推荐 & 模式拆分**：
  - 默认表格算法调整为 **自研算法**，并将快捷模式拆分为自研 / MinerU 基础 / MinerU2.5 标准 / MinerU2.5 增强 / 百度云端 / 腾讯云端；自研启发式逻辑与 MinerU v4.4.1 解耦。
- **复杂表格恢复全面增强**：
  - **极长与超宽表格**：极长有线表采用分段检测与优先网格重建；超宽表支持分块 DB 检测、网格逐格重识，并修复大尺寸分块检测 OOM。
  - **无线表与三线表**：强化 OCR 框聚类、过切分保护、粘连子列切分以及三线表 / 货币窄列规范化。
  - **精细单元格恢复**：保留有线表合并子行、表头阶梯边修复、竖排表头识别、中文多行换行单元格恢复、复选框符号恢复、单字符 `/` 与微小墨迹补识，以及低置信度二次识别升级。
  - **通用 PDF 表格提取**：支持电子版文本层直出、加密 PDF 密码输入、多页预览与跨页续表处理。

#### 导出、桌面体验与自动化
- **内容自适应排版导出**：XLSX、WPS 表格与剪贴板（TSV / HTML）统一改用基于实测文本宽度与换行行数的自动列宽/行高适配（兼容跨行/跨列合并单元格），避免文字截断或溢出。
- **WPS 导出加速与防卡顿**：WPS 导出移至后台线程执行，并将单元格写入合并为单次 `Range.Value2` 批量调用。
- **界面重构与后台任务反馈**：
  - 重构侧边栏（快捷设置、可折叠高级面板、短窗口可滚动模型卡片与单元格操作），修复表格缩放与控件状态，精简识别进度展示。
  - 新增后台任务开始/完成/失败托盘通知、任务栏闪烁以及 Windows 任务栏按钮 / 窗口标题实时进度。
  - 加固 Direct2D / DirectComposition 渲染，避免显卡驱动 TDR 或设备丢失导致界面异常。
- **GUI 脚本化运行增强**：`--image --run 1 --export` 不再强制硬编码默认参数，改为默认继承 `settings.json` 中的识别与样式设置，并新增 `--styled` / `--no-styled` 与 `--config <json>` 外部配置文件支持。

#### 便携化、差分更新与协议变更
- **完全绿色便携**：所有偏好设置与快捷键由注册表（`HKCU\Software\PPTableOCR`）迁移至程序同目录 `settings.json`（云端密钥经 Windows DPAPI 加密保存）；结构化运行日志输出至程序目录 `logs/`；移除卸载脚本，删除文件夹即可干净卸载。
- **内置配置与按变体差分更新**：移除启动时远端自动拉取 `config.json` / `models.json` 机制（随版本内置更新）；新增 S2ED 二进制差分包，自动更新器可识别当前安装变体优先走增量更新。
- **开源协议切换**：项目许可证由 AGPL-3.0 切换为 **MinerU Open Source License**（Apache-2.0 附加条款），并补充 `NOTICE` 上游版权声明。

### 已知限制

- 本地推理建议 CPU 支持 **AVX / AVX2**；虚拟机 / 云桌面需开启 AVX 与 XSAVE 透传（纯云端模式不受此限）。
- 扫描件 PDF 若红色业务章**完全不透明压住**文字导致底层笔画物理丢失，即便使用印章恢复也无法还原被遮挡的笔画，建议优先使用电子版 PDF。
- CUDA 扩展包需与同版本主包的 CUDA 12.8 / cuDNN 9.8 及 `llama.cpp` 运行时匹配使用。

### 从 v1.2.0 升级说明

- **配置迁移**：v1.3.0 改用程序同目录 `settings.json` 保存配置，原注册表中的旧版设置与云端密钥需在首次启动后重新确认或填写一次。
- **模型重新下载**：由于本地推理已切换为 ONNX Runtime 格式，原 Paddle 模型目录不再复用，首次识别时会自动从 ModelScope 拉取新版 ONNX 模型；首次使用 MinerU2.5-Pro Standard / Advanced 时会按需下载约 1.2 GB 的 VLM GGUF 权重。
- **CUDA 用户**：升级主包后请同步替换 v1.3.0 对应的 `Snap2Excel-PP-cuda-vlm.zip` / `Snap2Excel-PP-cuda-ocr.zip`，或直接下载 `Snap2Excel-PP-win64-cuda-full.7z`。

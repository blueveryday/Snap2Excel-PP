## Snap2Excel-PP v1.3.0

本次更新完成**推理引擎全面升级至 ONNX Runtime DirectML + OpenVINO**，新增**亚 10ms 交互式图像净化编辑器**、**4 组 14 项细粒度图像增强**与**自研高阶表格恢复**，同时整合四档识别算法与多页 PDF 工作流。Golden 语料 **8/8、0 mismatched cell(s)**。

### 发布包

| 资产 | 说明 |
| --- | --- |
| `Snap2Excel-PP-win64.zip` | **标准主包（推荐）**：GUI（支持 `--image --run --export` 脚本化调用）+ ONNX Runtime DirectML 1.24.4 + OpenVINO（CPU / Intel GPU）+ PDFium + 原生 `llama.cpp`（CPU + Vulkan），开箱即用、零 Python 依赖 |
| `Snap2Excel-PP-cuda-vlm.zip` | **CUDA VLM 加速包**：解压合并至程序目录，为 MinerU Standard / Advanced 提供 CUDA 12 后端（`ggml-cuda.dll`） |
| `Snap2Excel-PP-cuda-ocr.zip` | **CUDA OCR 加速包**：提供 `onnxruntime_providers_cuda.dll` 与 CUDA 12 / cuDNN 9 运行时，与 VLM 共享同一套 CUDA 12 运行时 |
| `Snap2Excel-PP-win64-cuda-full.zip` | **完整 CUDA 包**：主包 + CUDA OCR + CUDA VLM 一体化独立包，无 NVIDIA 显卡时自动回退 OpenVINO / DirectML / Vulkan / CPU |

> 发布包不再附带独立的 `Snap2Excel-PP-cli.exe`。日常使用与单张脚本化调用请使用 `Snap2Excel-PP.exe`；需要批量 / 清单 CLI 时请通过 `build_cmake.bat` 或 `build.bat` 从源码构建。

### 核心新增与升级

- **全新推理架构（ONNX Runtime DirectML + OpenVINO + CUDA 12 EP）**：
  - 全面迁移自早期 Paddle Inference，默认模型转为 ModelScope 托管的 ONNX 权重（`model.onnx` + `inference.yml`），按需下载并校验大小与 SHA-256。
  - **自动（默认）**：无 CUDA 12 EP 时，对卷积密集的 `det` / `cell` 动态走 OpenVINO FP32 加速（CPU 提速 2–3.8×，保持 Golden Test 逐格 FP32 一致）；Intel 核显/独显支持静态形状快路径。
  - **内置 DirectML GPU 加速**：主包即支持 NVIDIA / AMD / Intel 显卡的 GPU 推理；NVIDIA 用户可按需叠加 CUDA 12 加速包。
  - **自适应硬件画像（`HardwareProfile`）**：自动识别大小核（P-core）与可用内存，动态调节并发与高分辨率上限，兼顾高配吞吐与低内存稳定性。
- **亚 10ms 交互式图像净化编辑器（60+ FPS）**：
  - 点击预览区顶部 **清理** 原地展开全画布编辑器，提供 **智能消除 / 橡皮擦 / 裁剪** 三种模式与 **保护画笔**。
  - 内置 **红/蓝印章透明通道恢复**（保留底层深色字形并保护发票红框）、**FFT 二维自相关周期性平铺水印消除**、视口锁定分屏对比、90° 旋转、撤销/重做及多页 PDF 同步。
- **4 组 14 项细粒度图像增强与自动方向检测**：
  - 覆盖构图裁剪（留白裁剪、去窗口边框、表格 ROI）、几何矫正（透视纠偏、倾斜校正）、背景消除（深色反色、水印、红章）与低质量扫描增强（背景归一化、去噪、淡印增强、锐化），以及低置信度二次识别与彩色网格线检测，支持 8 种场景预设模式。
- **自研算法回归默认推荐 & 高阶表格恢复**：
  - 极长有线表优先网格重建、无线/三线表粘连子列切分、复选框与货币窄列规范化、单字符 `/` 与微小墨迹补识；与 MinerU v4.4.1 启发式彻底解耦。
- **四档算法与多页 PDF 工作流**：
  - 支持 **自研算法（推荐）**、**MinerU v4.4.1**、**MinerU2.5-Pro Standard（VLM 混合）** 与 **MinerU2.5-Pro Advanced（VLM 全量）**。
  - PDF 多页预览、加密密码弹窗、电子版原生文本层直出（约 0.1 s/页）、跨页续表合并、去重表头与页眉页脚过滤。
- **桌面端体验、脚本化配置与增量更新**：
  - 打磨侧边栏、顶部信息条、新手引导与工具提示，新增后台任务通知及任务栏 / 标题栏进度显示。
  - GUI 脚本化运行（`--image --run 1 --export`）默认继承 `settings.json` 中的导出样式与识别设置，并新增 `--styled` / `--no-styled` 与 `--config <json>` 外部配置文件支持。
  - 支持多变体自动识别与 S2ED 二进制差分增量更新，保留未变更的运行时 DLL。

### 已知限制

- 本地推理建议 CPU 支持 **AVX / AVX2**；虚拟机 / 云桌面需开启 AVX 与 XSAVE 透传（纯腾讯云图片模式不受此限）。
- 扫描件 PDF 若红色业务章**完全不透明压住**文字导致底层笔画物理丢失，即便使用印章恢复也无法还原被抹去的笔画，建议向出具方索取电子版。
- CUDA 扩展包需匹配对应主包版本的 CUDA 12 / cuDNN 9 与 `llama.cpp` 运行时。

### 升级说明

- 旧版用户可通过软件内自动更新升级；本次涉及底层推理运行时全面切换为 ONNX Runtime + OpenVINO，建议使用对应变体的完整包或允许更新器自动回退完整包覆盖。
- 如需 NVIDIA CUDA 12 加速，升级主包后请同步解压新版本的 `Snap2Excel-PP-cuda-vlm.zip` / `Snap2Excel-PP-cuda-ocr.zip`，或直接使用 `Snap2Excel-PP-win64-cuda-full.zip`。
- 首次使用 MinerU Standard / Advanced 时会按需下载约 1.2 GB 的 VLM GGUF 权重。

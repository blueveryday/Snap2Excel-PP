<div align="center">

# Snap2Excel-PP

**默认完全离线的 Windows 原生 C++ 表格识别工具**

把截图、照片、剪贴板或多页加密 PDF 中的复杂表格，逐单元格精准还原为可编辑 Excel（`.xlsx`）

![Platform](https://img.shields.io/badge/Platform-Windows%20x64-0078D6?style=flat-square)
![C++17](https://img.shields.io/badge/C%2B%2B17-Win32%20%2F%20Direct2D-00599C?style=flat-square)
![ONNX Runtime](https://img.shields.io/badge/ONNX%20Runtime-1.24%20DirectML%2FCUDA-005CED?style=flat-square)
![OpenVINO](https://img.shields.io/badge/OpenVINO-CPU%20%2F%20Intel%20GPU-0068B5?style=flat-square)
![OpenCV](https://img.shields.io/badge/OpenCV-5.0.0-5C3EE8?style=flat-square)
![Release](https://img.shields.io/badge/Version-1.2.0-1d6f42?style=flat-square)
![License](https://img.shields.io/badge/License-MinerU%20Open%20Source-3d5664?style=flat-square)

[官网下载（加速镜像 + 校验）](https://snap2excel-pp.pages.dev/) · [GitHub Releases](https://github.com/x500x/Snap2Excel-PP/releases/latest) · [使用指南](guides/usage.md) · [云端配置](guides/cloud-ocr.md) · [排障与系统要求](guides/troubleshooting.md)

</div>

---

**Snap2Excel-PP** 是一款专为 Windows 打造的纯 C++ 原生表格识别工具：运行时**零 Python 依赖**、**免装 VC++ 运行库**、解压即用。底层采用 **ONNX Runtime + OpenVINO + DirectML + CUDA + llama.cpp + PDFium** 多后端推理架构，融合**四档本地识别算法**、**60 FPS 交互式图像净化编辑器**与**多页 PDF 跨页合并工作流**，不仅精准还原合并单元格、三线表与密集长表，还能在任意程序中按 `Ctrl+Win+V` 后台秒识剪贴板截图，一键导出自适应列宽的 `.xlsx` 或后台直写 WPS。

| 亮色模式 | 暗色模式 |
| :---: | :---: |
| ![Snap2Excel-PP 亮色界面](assets/screenshot-light.png) | ![Snap2Excel-PP 暗色界面](assets/screenshot-dark.png) |

> 实拍示例：输入为 43 行 × 15 列的密集区域销售明细表（Golden Test `测试图.png`），右侧逐单元格还原合并表头、区域分组与全部数据行。

---

## 核心亮点

- **纯 C++ 原生多后端加速，零 Python 开销**
  彻底摆脱 Python 环境与重型推理框架，内置 **ONNX Runtime 1.24**、**OpenVINO**、**DirectML 1.15** 与进程内 **llama.cpp**。自动探测本机物理核 / 大小核（P-Core）与可用内存，动态调配并发线程与内存峰值：CPU 上通过 **OpenVINO FP32** 为卷积密集模型提速 2–3.8×，并原生支持 **Intel GPU 静态图快路径**、**DirectML（AMD / Intel / NVIDIA 通用 GPU）**、**Vulkan（VLM）** 与可选 **CUDA 12** 加速包。
- **四档识别引擎 + 可选云端，覆盖简单截图到极端复杂版式**
  默认搭载**自研算法**（PP-OCRv6 + `SLANet_plus` + RT-DETR 单元格检测 + 深度 CV 网格重建），Golden Test 达成 **8/8、0 mismatched cell(s)**，专项攻克超长有线表、无线表 / 学术三线表、复选框、紧凑列与中文换行单元格；同时内置 **MinerU v4.4.1** 轻量高速流水线、**MinerU2.5-Pro-1.2B VLM（Standard / Advanced）**，以及按需切换的百度 AI Studio / 腾讯云表格识别。
- **60 FPS 交互式图像净化编辑器 + 14 项自适应增强**
  预计算局部纸张背景、CIE Lab 与文字/格线保护掩码，滑块与画笔响应低于 10 ms。支持**一键去红章 / 去水印**、**FFT 频域自相关周期平铺水印消除**、高饱和印章透光通道还原（剥离印泥同时保留压在章下的黑字，并保护发票红框）、智能擦除 / 橡皮擦 / 保护笔、视口固定式分屏对比与裁剪旋转；另有 **4 组 14 项精细增强开关**，清晰截图零干预直通。
- **完整多页 / 加密 PDF 工作流**
  内置 PDFium，支持加密 PDF 解锁（密码不落盘）、翻页预览、页码范围（如 `1-3,5`）与仅当前页。电子版 PDF 直接提取原生文本层，**3 页流水表仅需约 0.1 秒**；支持**智能跨页合并**，自动去重重复表头并过滤页码、打印时间等页眉页脚噪点。
- **原生 Win32 + Direct2D 桌面体验与高效办公闭环**
  Win11 Mica / Acrylic 材质（Win10 自动回退）、亮暗色跟随系统、每显示器 DPI 缩放、Windows 任务栏与标题栏实时进度、后台托盘气泡通知与单实例唤起。导出支持**内容自适应列宽/行高的 XLSX**（含 `--styled` 样式）、**后台线程批量 COM 一键写入 WPS**、**TSV / 带合并信息的 HTML 剪贴板**及单格选中复制。

---

## 系统架构与硬件加速链路

![Snap2Excel-PP 原生 C++ 多引擎识别与硬件加速架构](assets/architecture-pipeline.png)

---

## 交互式图像净化（去水印 / 去红章 / 裁剪旋转）

![Snap2Excel-PP 交互式图像净化编辑器实拍](assets/cleanup-editor.png)

面对带斜向平铺水印、业务公章、拍照阴影或多余边框的表格截图，可直接在预览区点击 **清理** 进入全舞台无损编辑模式：

- **智能消除模式**：提供 **一键去红章**（透光通道还原章下黑字并自动保护发票红线）、**一键去水印**（结合 FFT 频域自相关剥离周期平铺水印），以及可自由涂抹的智能画笔。
- **橡皮擦与保护**：使用纸张底色平滑擦除批注与污渍，右键或保护笔可随时无条件恢复原始像素。
- **裁剪、旋转与多页同步**：支持 90° 旋转、自由拖拽裁剪框、实时分屏对比，以及将净化配置一键应用到当前 PDF 的全部页面。

---

## PDF 多页识别与跨页合并

![PDF 文档识别：多页预览、页码范围、文本层与跨页合并](assets/pdf-workflow.png)

上图为一份 **3 页、带打开密码的网银电子回单 PDF**：预览区支持底部 `1 / 3` 翻页胶囊与页码跳转、页码范围、仅当前页、文本层、跨页合并与去页眉脚开关；右侧一次性将三页合并为 52 行 × 7 列完整流水表，自动去除每页重复表头与页码页脚。电子版 PDF 在自研 / MinerU Standard 下走原生文本层，3 页合计约 **0.1 秒**；扫描件或 MinerU v4.4.1 / Advanced 自动回退到高 DPI 渲染 + OCR / VLM。

---

## 合并单元格精准还原

![合并单元格识别效果：截图 → 可编辑 XLSX](assets/merged-cells-demo.png)

上半部分为原始输入截图（`04_合并单元格表_01.png`），下半部分为当前版本实际导出 `.xlsx` 的网格渲染效果（蓝色高亮为合并区域）。**19 行 × 12 列共 22 处合并单元格**（跨列主标题、多级嵌套表头、纵向合并分组）全部精准还原，列宽与行高按内容与版式几何自动适配写入。

---

## 四档识别算法与选型建议

| 算法 | 默认 | 适用场景 | 核心机制 |
| --- | :---: | --- | --- |
| **自研算法**（`self`） | ✅ | 绝大多数截图、密集表、超长表、三线表 / 无线表、电子 PDF | PP-OCRv6 + `SLANet_plus` + RT-DETR 单元格检测 + 深度 CV 网格重建；Golden Test **8/8 零偏差** |
| **MinerU v4.4.1**（`mineru`） | | 常规密集有线表、追求轻量纯表匹配 | MinerU PP-OCR 表格流水线 C++ 移植（`SLANet_plus` TableMatch + 有线表 TableRecover），与自研启发式解耦 |
| **MinerU2.5-Pro Standard**（`mineru-standard`） | | 电子版 PDF + 复杂图片 / 扫描件混合场景 | 电子版 PDF 优先原生文本层；复杂图片与扫描件回退至本地 **MinerU2.5-Pro-1.2B** VLM（CPU / GPU） |
| **MinerU2.5-Pro Advanced**（`mineru-advanced`） | | 极端复杂版式、跨栏混排、需要多模态端到端理解 | 所有图片与 PDF 页面全量交由 MinerU2.5-Pro-1.2B VLM 端到端识别 |

> 除以上四档本地离线引擎外，左侧栏还支持按需切换 **百度 AI Studio（PP-OCRv6 / PP-OCRv5）** 与 **腾讯云表格识别（V3 推荐 / V2 / V1）**；API 凭据通过 Windows DPAPI 加密保存在本地 `settings.json`。

---

## 下载与 3 步快速上手

- **官网下载（推荐，含 Cloudflare 中转加速与 SHA-256 校验）**：[https://snap2excel-pp.pages.dev/](https://snap2excel-pp.pages.dev/)
- **GitHub Releases 直连**：[最新版本发布页](https://github.com/x500x/Snap2Excel-PP/releases/latest)

| 发布包 | 适用人群 | 说明 |
| --- | --- | --- |
| `Snap2Excel-PP-win64.zip` | **绝大多数用户（推荐）** | 小体积主包：双模 GUI（支持 `--image` 脚本化调用）+ ONNX Runtime / OpenVINO / DirectML / Vulkan / PDFium 全部运行时 |
| `Snap2Excel-PP-cuda-vlm.zip` | NVIDIA 显卡 + VLM 用户 | CUDA VLM 加速包：解压覆盖到程序目录，为 MinerU Standard / Advanced 提供 CUDA 12 后端 |
| `Snap2Excel-PP-cuda-ocr.zip` | NVIDIA 显卡 + 高频 OCR 用户 | CUDA OCR 加速包：提供 ONNX Runtime CUDA 12 执行提供器，进一步释放 N 卡 OCR 性能 |
| `Snap2Excel-PP-win64-cuda-full.7z` | NVIDIA 显卡一步到位 | 完整 CUDA 包：主包 + CUDA VLM + CUDA OCR 三合一，解压即用 |

### 3 步开始使用

1. **绿色解压**：将 `Snap2Excel-PP-win64.zip` 完整解压到本地英文路径，双击 `Snap2Excel-PP.exe` 即可运行（无需安装 Python 或 VC++ 运行库）。
2. **导入表格**：拖入图片（PNG / JPG / BMP / WebP / TIFF / HEIC）或 PDF、`Ctrl+V` 粘贴截图，或在任意软件中按全局快捷键 **`Ctrl+Win+V`** 直接识别剪贴板图片。
3. **识别与导出**：按 `F5` 开始识别（首次使用会自动按需下载当前所选 ONNX / GGUF 模型，支持断点续传与 SHA-256 校验，下载后可完全离线）；完成后点击 **导出 XLSX**、**写入 WPS** 或 **复制表格 (TSV)**。

> **系统要求与便携说明**：支持 Windows 10 1803+ / Windows 11 x64，本地推理需 CPU 支持 **AVX** 指令集；无 NVIDIA 显卡时主包自动使用 OpenVINO / DirectML / Vulkan / CPU。本软件为纯绿色便携版，配置存放在程序目录 `settings.json`，日志存放在 `logs\`，软件内置 GitHub 多镜像测速与 **S2ED 二进制差分增量更新**；删除程序目录即可彻底卸载。

---

## 自动化与脚本化调用

发布包自带的 `Snap2Excel-PP.exe` 即为双模程序，可直接用于批处理与自动化脚本（识别完成后自动导出并退出），默认继承 GUI 保存的 `settings.json` 设置，也支持 `--styled` / `--no-styled` 与 `--config <json>` 覆盖：

```bat
rem 默认继承 GUI 设置（含导出样式、图像增强、PDF 与算法选项）
Snap2Excel-PP.exe --models models --image table.png --run 1 --export result.xlsx

rem 显式开启样式导出，或指定独立配置文件（兼容 settings.json 格式）
Snap2Excel-PP.exe --models models --image table.png --run 1 --styled --export result.xlsx
Snap2Excel-PP.exe --models models --config profile.json --image table.png --run 1 --export result.xlsx
```

如需大批量清单处理或完整命令行参数，可从源码构建独立的 `Snap2Excel-PP-cli.exe`，详见 [使用指南与命令行参数](guides/usage.md)。

---

## 详细文档

| 文档 | 内容 |
| --- | --- |
| [使用指南与命令行参数](guides/usage.md) | 模型按需下载与差分增量更新、GUI / PDF 详细操作、快捷键自定义、CLI 完整参数与卸载说明 |
| [云端识别配置](guides/cloud-ocr.md) | 百度 AI Studio（PP-OCRv6 / PP-OCRv5）与腾讯云表格识别（V1 / V2 / V3）配置、限频与注意事项 |
| [系统要求与常见报错排查](guides/troubleshooting.md) | 完整运行时 DLL 与硬件要求、企业版白名单 / MotW 解除锁定、图片解码与常见错误对照表 |
| [从源码构建与技术实现](guides/building-and-internals.md) | 依赖与 MSVC / CMake 编译、项目目录结构、Golden Test 验收规范及算法对齐技术备注 |
| [官网与下载中转部署](docs/DEPLOY.md) | `docs/` 静态官网与 Cloudflare Pages `/releases/*` 中转服务的构建与部署说明 |

## 已知边界

- 极端密集小字截图上，轻量识别模型（`PP-OCRv6_small_rec`）仍可能出现个别单字误识，可在侧栏切换为 `PP-OCRv6_medium_rec` 或 VLM 模式。
- 扫描件 PDF 若红色业务章**完全不透明压住**文字导致底层笔画丢失，OCR 与通道还原无法凭空恢复缺失笔画。

## 许可证

本项目采用 [MinerU Open Source License](LICENSE)（Apache License 2.0 + MinerU 附加条款）开源许可。第三方组件的版权与许可声明见 [NOTICE](NOTICE)。

# 使用指南与命令行参数

本文档涵盖模型管理与自动更新、图形界面（GUI）、交互式图像净化编辑器、PDF 工作流、快捷键自定义、命令行（CLI）完整参数以及卸载步骤。

## 1. 模型准备与自动更新

### 按需自动下载（默认）

**图形界面无需手动准备模型**：首次点击「开始识别」时，程序按 `resources/models.json` **按需下载**——只取当前下拉所选的表格结构 / 检测 / 识别模型（默认直接从 ModelScope 拉取 ONNX 权重 `model.onnx` + `inference.yml`），以及必需的表格分类模型；单元格检测模型要等图片分类出「有线 / 无线」后，**只下载实际用到的那一个**。每个文件都会校验大小与 SHA-256 后落盘到可执行文件同级目录的 `models\<id>\`，界面顶部显示进度。下载失败会提示网络问题。

**MinerU VLM 模型按需下载**：选择 MinerU Standard / Advanced 时，只有真正走到 VLM 推理才会下载 `MinerU2.5-Pro-1.2B` 的 GGUF 解码器与视觉投影（Q8_0 合计约 1.2 GB；优先 ModelScope，其次 HF-Mirror / Hugging Face），同样校验大小与 SHA-256 后保存到 `models\MinerU2.5-Pro-1.2B\`。电子版 PDF 走文本层的路径不会触发这次下载。`llama.cpp` 运行时（`llama.dll` / `mtmd.dll` / `ggml*.dll` / `libomp.dll` 与 `llama\` 后端目录）已随主包附带。

如需离线、批量预下载，或给 CLI 使用，可运行：

```bat
rem 本地 OCR / 表格模型（自研算法与 MinerU v4.4.1 共用）
python tools\fetch_models.py

rem llama.cpp 运行时 + MinerU2.5-Pro GGUF 权重（Standard / Advanced 需要）
python tools\fetch_llama.py --backend vulkan --download-model
```

> CLI 默认也会按需自动下载缺失模型；离线或严格受控环境可传 `--no-auto-download` 关闭。

### 软件本体自动更新

- **内嵌配置与模型清单**：下拉框选项与 OCR 来源由 `resources/config.json` 定义，模型清单（下载地址 / 大小 / SHA-256）由 `resources/models.json` 定义，构建时直接内嵌进 exe，随软件版本一并更新（如需本地调试覆盖，也可在 exe 同目录放置版本号不低于内置版本的同名文件）。
- **多版本识别与差分增量更新**：当前应用版本 **1.2.0**（见 exe 文件属性 / 窗口标题）。启动时会根据程序目录中的运行时自动识别当前安装变体（`标准版 (CPU + Vulkan)`、`CUDA VLM 加速版`、`CUDA OCR 加速版` 或 `完整 CUDA 版`），并检查最新 Release 的 `update.json`。`update.json` 保留顶层 `version` / `zip` / `sha256` 字段以兼容旧版，同时声明各模块化包（`packages`）与各安装变体（`variants`）及其差分补丁清单（`diffs`）。
  - **优先差分增量更新**：若发布清单中包含与当前安装版本和变体匹配的差分包（`Snap2Excel-PP-diff-<旧版本>-to-<新版本>-<变体>.zip`），程序只下载变更文件与 S2ED 二进制差分补丁，校验基准文件与还原结果的 SHA-256 后暂存到 `update\staging\`，未变更的 ONNX Runtime / OpenVINO / DirectML / CUDA / llama 运行时 DLL 保持不动。
  - **自动回退对应完整包**：若跨版本升级或本地基准文件被修改导致差分校验不匹配，程序会自动切换为当前变体对应的完整包组合（如 `完整 CUDA 版` 依次合并主包 + CUDA OCR + CUDA VLM），不会用 CPU 版组件覆盖已安装的 CUDA 扩展。
  - **无感替换**：暂存完成后，点击「立即重启并更新」或在**正常退出时**由自动生成的脚本将 `update\staging\` 覆盖到程序目录，并按需清理已移除的旧文件（`update\delete.txt`）。
- **更新提醒**：发现新版本并暂存后会立即提示；之后只要窗口在托盘里，每次最小化到托盘（每次会话首次）会弹出「新版本 X 已就绪」的气泡，托盘右键菜单也会把该条显示为「新版本 X 已就绪（退出后更新）」。窗口正常显示时不再弹气泡通知，只在窗口内顶部的信息条提示。
- **GitHub 镜像加速**：更新清单、配置清单与更新 zip 均从 GitHub 下载。直连不通或过慢时，程序会自动使用公共 GitHub 加速镜像，并用**目标文件本身的分片**同时测速，选出最快的节点后多连接分段下载；某个镜像中途失败会自动切换。更新清单采用多源校验机制（直连副本直接采用，镜像副本须两个独立镜像内容完全一致才采用），更新 zip 仍严格校验 SHA-256。
- **断点续传**：模型包与更新 zip 的下载均支持 HTTP `Range` 断点续传；若服务器不支持续传（返回 200 而非 206），会自动丢弃残缺文件从头下载。续传完成后仍做完整的大小与 SHA-256 校验。

## 2. 使用图形界面（GUI）

解压发布包后直接双击 `Snap2Excel-PP.exe`；若从源码构建或在自定义目录指定模型，可命令行启动：

```bat
Snap2Excel-PP.exe --models models
```

> 未指定 `--models` 时，程序会依次查找可执行文件同级目录的 `models\` 以及上一级目录的 `models\`（即仓库根目录）。

### 基本操作

1. 点击 **打开文件**、**粘贴截图**（`Ctrl+V`），或直接将图片 / PDF 拖入中间预览区。
2. 在左侧「识别配置」中选择：
   - **识别算法**：默认 **自研算法（推荐）**（`self`，Golden Test 8/8 零误差基线，兼顾极长有线表、无线/三线表、复选框与多行中文单元格）；也可按需切换 `MinerU v4.4.1`、`MinerU2.5-Pro Standard（VLM 混合）` 或 `MinerU2.5-Pro Advanced（VLM 全量）`。
   - **OCR 推理设备**：支持 **自动**（存在 CUDA 12 EP 与 NVIDIA 显卡时优先 CUDA，否则自动走 OpenVINO FP32 + ONNX Runtime CPU 混合加速）、**仅 GPU**（主包内置 DirectML，NVIDIA / AMD / Intel 显卡均可用；解压 `Snap2Excel-PP-cuda-ocr.zip` 后 NVIDIA 显卡走 CUDA 12 EP）与 **仅 CPU**（严格对齐 Golden Test FP32 精度）。
   - **VLM 推理设备**（仅 Standard / Advanced 显示）：主包内置 Vulkan + CPU 后端；解压 `Snap2Excel-PP-cuda-vlm.zip` 后 NVIDIA 显卡启用 CUDA 12 加速。
   - **文本来源与模型组合**：默认完全离线本地模型；可随时点击 **恢复推荐方案** 重置。
3. 若原图存在红/蓝印章压字、大面积平铺水印、杂乱桌面边框或倾斜，点击预览区顶部 **清理** 按钮进入交互式图像净化编辑器处理，再点击 **开始识别**。
4. 结果表格实时显示在右侧区域，点击 **导出 XLSX**、**写入 WPS** 或 **复制表格 (TSV)** 获取结果。

### 交互式图像净化编辑器

预览区顶部点击 **清理** 按钮即可原地展开全画布编辑器，所有画笔与净化操作基于预计算纸张底色 + CIE Lab 色彩空间 + 文本/表格线保护掩码，实测单帧响应 **< 10 ms（60+ FPS）**：

![交互式图像净化编辑器](../assets/cleanup-editor.png)

- **三种编辑模式**：
  - **智能消除**：沿笔迹自动分辨背景干扰与深色文字/表格线，抹除涂鸦、污渍或浅色遮挡的同时保护真实文字笔画。
  - **橡皮擦**：直接用纸张背景色硬擦除不需要的页外文字、图注或杂物。
  - **裁剪**：拖拽选框裁掉桌面壁纸、软件外框或多余留白，放大表格有效分辨率。
- **一键净化工具**：
  - **红/蓝印章透明通道恢复**：剥离半透明红章/蓝章色度，保留印章下方的深色数字与文字笔画，并自动保护增值税发票等表单的红色表格框线。
  - **FFT 周期性平铺水印消除**：基于二维快速傅里叶变换自相关检测整页平铺水印（如银行流水/合同斜向水印）并一键去除。
  - **保护画笔**：手动涂抹标记需要强制保留的区域，避免误擦关键数据。
- **画布辅助与多页 PDF 同步**：支持视口锁定的**分屏对比**（拖动中线实时对比净化前后）、**90° 旋转**、**撤销 / 重做 / 重置**；打开多页 PDF 时支持将净化操作同步应用到多页。

### PDF 文档操作

1. 打开或拖入 PDF 后，中间预览区显示 **PDF 预览**，标题栏标注是否加密、总页数与当前缩放。
2. 翻页：点击底部 `‹ 1 / 3 ›` 胶囊的左右箭头，或按 `PageUp` / `PageDown`、`Shift+滚轮`；点击页码按钮可输入页码直接跳转。
3. 预览栏（预览卡片顶部）可直接设置：
   - **页码**：1-based 页码范围，如 `1-3,5`、`2-`；留空识别全部页面；
   - **仅当前页**：一键把范围设为当前预览页，再次点击恢复全部；
   - **文本层**：电子版 PDF 优先提取原生文本层（自研 / MinerU Standard 生效，单页约 0.1 s）；关闭则强制高 DPI 渲染后 OCR；
   - **跨页合并**：自动拼接连续页面上的同结构表格并去除重复表头（结构不兼容的表自动拆为独立工作表）；
   - **去页眉脚**：合并时过滤页码、打印时间等页眉页脚噪点行。
4. 加密 PDF 会弹出与应用同主题的密码框；密码只用于本次打开，不写入磁盘。
5. 更多默认项在 **设置 → PDF 文档** 中配置：文本层优先、自动跨页合并、页眉页脚过滤、扫描件渲染分辨率（150 / 200 / 300 DPI）。

![多页 PDF 预览与跨页合并](../assets/pdf-workflow.png)

### 后台识别、托盘与单实例

- **后台快速识别**：在任意程序中按 `Ctrl+Win+V`（全局快捷键），程序会读取剪贴板里最新的图片。开启设置中的 **后台识别后自动复制 (TSV)** 时，识别完成后自动把表格复制到剪贴板并弹出托盘通知，直接在 Excel / WPS 中 `Ctrl+V` 即可；关闭该选项（默认）则改为弹出导出选项窗口。窗口最小化到托盘时同样有效。
- **两个自动复制开关互不影响**：左侧栏的 **识别后自动复制 TSV** 只作用于窗口内发起的识别；设置页的 **后台识别后自动复制 (TSV)** 只作用于全局快捷键与托盘发起的识别。两者各自独立保存。
- **通知时机**：托盘气泡通知只在窗口隐藏于托盘时出现；窗口正在显示时，同样的信息只出现在窗口内的信息条里，不会另外弹出气泡。
- **关闭窗口**：点击窗口右上角关闭按钮（或按 `Alt+F4`）会弹出确认框，可选择 **最小化到托盘**（后台继续运行）或 **完全退出**。托盘图标单击可恢复窗口，右键菜单提供「显示主窗口 / 识别剪贴板图片 / 检查更新 / 完全退出」。
- **单实例**：程序同一时间只运行一个实例。重复双击 `Snap2Excel-PP.exe` 会把已运行的窗口唤到前台；脚本化调用（带 `--image`）不受此限制，可与界面同时运行。

### 标题栏按钮（右上角）

| 按钮 | 作用 |
| --- | --- |
| 📌 置顶 | 切换窗口置顶（Always on Top），按钮点亮表示已置顶 |
| ☀ / 🌙 主题 | 在亮色与暗色主题间切换；默认跟随系统主题，手动切换后不再跟随 |
| ⚙ 设置 | 打开设置（识别与导出 / 图像增强 / PDF 文档 / 快捷键 / 常规五页）：可配置自动复制、4 组 14 项图像增强默认项、PDF 选项、全局与应用内快捷键、主题与更新 |
| ⟳ 检查更新 | 立即检查 GitHub 最新 Release |
| ⓘ 关于 | 打开项目的 GitHub 仓库页面 |

### 常用快捷键

| 默认快捷键 | 作用 |
| --- | --- |
| `Ctrl+O` | 打开文件（图片 / PDF） |
| `Ctrl+V` | 粘贴剪贴板截图（未聚焦输入框时） |
| `F5` | 开始识别 |
| `Esc` | 取消识别 / 关闭下拉框 / 取消选中单元格 |
| `Ctrl+S` | 导出 XLSX |
| `Ctrl+C` | 复制选中单元格；未选中时复制整张表格 (TSV) |
| `Ctrl+T` | 聚焦云端 Token 输入框 |
| `Ctrl+Win+V` | **全局**：识别剪贴板最新图片；开启「后台识别后自动复制」时完成后自动复制表格到剪贴板，否则弹出导出选项（任意程序可用，含托盘后台运行） |

> 以上所有快捷键均可在标题栏 **⚙ 设置**（或托盘右键菜单「快捷键设置…」）中修改：点击输入框后按下新组合键即可生效，留空（按 `Backspace`/`Delete` 或点击 `×`）即关闭该快捷键；若与其他快捷键或系统程序冲突会给出提示。配置持久保存到程序目录下的 `settings.json`，并支持一键恢复默认。

### GUI 脚本化调用

适用于自动化测试与批处理，指定 `--export` 后程序将在识别完成并写出 `.xlsx` 文件后自动退出：

```bat
rem 默认继承 GUI 的 settings.json 设置（含导出数值/样式、图像增强、PDF 与算法选项）
Snap2Excel-PP.exe --models models --image table.png --run 1 --export result.xlsx

rem 显式开启或关闭数值类型与表格样式（覆盖 settings.json）
Snap2Excel-PP.exe --models models --image table.png --run 1 --styled --export result.xlsx
Snap2Excel-PP.exe --models models --image table.png --run 1 --no-styled --export result.xlsx

rem 加载外部 JSON 配置文件（可直接复制一份 GUI 生成的 settings.json，或使用扁平 JSON 对象）
Snap2Excel-PP.exe --models models --config my_profile.json --image table.png --run 1 --export result.xlsx
```

参数优先级：**命令行显式参数（如 `--styled` / `--no-styled` / `--algorithm` / `--pdf-*`）> `--config` 指定文件 > 程序目录 `settings.json` > 内置默认值**。推荐先在 GUI 中调好导出样式与增强选项，再直接脚本化调用，或把程序目录的 `settings.json` 复制一份作为不同业务场景的 `--config` 模板。

## 3. 使用命令行（CLI）

> **发布包从 1.2.0 起不再附带独立的 `Snap2Excel-PP-cli.exe`**：日常使用与单张脚本化调用请用 `Snap2Excel-PP.exe`（见上一节的 `--image --run --export`）。下面的批量 / 清单 CLI 参数仍保留在源码中，需要时用 `build_cmake.bat` 或 `build.bat` 构建 `Snap2Excel-PP-cli.exe`。

```bat
Snap2Excel-PP-cli.exe table.png --models models --out result.xlsx
```

### 批量识别

一次传入多张图片（或用 `--list` 指定路径清单），模型只加载一次，省去后续每张图片的模型加载开销：

```bat
rem 输出到 out\ 目录，文件名为 <图片名>.xlsx
Snap2Excel-PP-cli.exe a.png b.png c.png --models models --out-dir out

rem 路径清单：每行一张图片，支持 UTF-8 或 ANSI 编码
Snap2Excel-PP-cli.exe --models models --list images.txt --out-dir out

rem 不指定 --out-dir 时，每张图片的 xlsx 写在图片同目录下
Snap2Excel-PP-cli.exe a.png b.png --models models
```

- `--out` 只能用于单张图片；批量请用 `--out-dir`（目录不存在时会自动创建）。
- 不同目录下的同名图片不会互相覆盖，后者会写成 `<图片名>-2.xlsx`。
- 单张失败不会中断整批：错误打印到 stderr，其余图片继续识别，结束时汇总成功/失败数量，有失败时退出码为 `1`。

### 完整参数说明

- `--styled`：导出时把数字/百分比/金额写成真正的数值单元格，并加上细边框、表头底色与自动对齐（默认关闭，保证逐单元格文本与参考结果一致）。
- `--grid-sensitivity auto|standard|adaptive|high`：网格线检测灵敏度，默认 `auto` 逐级升级。
- `--no-auto-download`：禁用缺失模型的自动下载（离线环境）。
- **识别算法**：
  - `--algorithm self`：自研流水线（GUI 默认推荐，Golden Test 8/8 基线）；
  - `--algorithm mineru`（或 `--mineru`）：MinerU v4.4.1 C++ 移植；
  - `--algorithm standard`（或 `--mineru-standard`）：电子版 PDF 走文本层，其余用 MinerU2.5-Pro VLM；
  - `--algorithm advanced`（或 `--mineru-advanced`）：全部图片 / PDF 页走 VLM。
- **识别精度分级与高精模型升级**：
  - `--rec-tier fast|accurate|hybrid`：文本识别精度档位（默认 `fast`）；
  - `--high-acc-rec <dir>`：低置信度文本二次升级识别时使用的指定高精度识别模型目录。
- **OCR 推理设备**：
  - `--ocr-device auto|gpu|cpu`：PP-OCR / SLANet / PP-LCNet / RT-DETR 的推理设备，默认 `auto`（检测到 CUDA 12 EP 与 NVIDIA GPU 时优先 CUDA，否则走 OpenVINO FP32 + ORT CPU 混合路径；传 `gpu` 时优先 CUDA 12 EP，无 CUDA 时自动走内置 DirectML 加速）；
  - `--ocr-gpu-id <n>`：GPU 设备序号，默认 `0`。
- **VLM 选项**（仅 Standard / Advanced 生效）：
  - `--vlm-device auto|gpu|cpu`：推理设备，默认 `auto`（优先 GPU，失败回退 CPU）；
  - `--vlm-model <gguf>` / `--vlm-mmproj <gguf>`：显式指定解码器与视觉投影权重；
  - `--vlm-gpu-layers <n>`：卸载到 GPU 的层数（默认全部）；
  - `--vlm-threads <n>`：CPU 线程数（默认使用全部物理 P 核）；
  - `--vlm-url <url>`：改用 OpenAI 兼容的远程 VLM 服务（llama-server / vLLM / LMDeploy），不加载本地权重；
  - `--llama-dir <dir>`：`llama-server.exe` / `llama-mtmd-cli.exe` 所在目录。
- **图像预处理模式与 14 项细粒度增强开关**（默认全部关闭，可按场景一键切换或逐项启用）：
  - `--preprocess-mode auto|clean|dark|scan|photo|watermark|color|manual`：场景预设模式；
  - `--auto-orient` / `--no-auto-orient`：开启或关闭自动方向检测（0° / 90° / 180° / 270°）；
  - **构图与裁剪**：
    - `--enhance-crop`：纯色留白裁剪（四周占比 ≥ 8%）；
    - `--enhance-chrome`：去除软件窗口标题栏 / 边框杂物；
    - `--enhance-table-roi`：定位并裁出主体表格 ROI；
  - **几何矫正**：
    - `--enhance-dewarp`：手机翻拍透视畸变矫正；
    - `--enhance-deskew`：基于霍夫直线的轻微倾斜校正（0.6°~15°）；
  - **背景与干扰消除**：
    - `--enhance-invert`：深色模式截图反色；
    - `--enhance-watermark`：大面积半透明水印去除；
    - `--enhance-red-stamp`：红/蓝印章透明通道剥离；
  - **低质量扫描画质增强**（可用 `--enhance-low-quality` 一键开启以下 4 项）：
    - `--enhance-normalize`：扫描件光照不均背景归一化；
    - `--enhance-denoise`：椒盐噪点与纸张斑点去噪；
    - `--enhance-faded`：褪色/淡印墨迹增强；
    - `--enhance-sharpen`：轻微模糊锐化；
  - **识别与网格增强**：
    - `--enhance-refine`：低置信度（< 0.85）文本框扩边、锐化并二次放大重识别；
    - `--enhance-color-rules`：低对比度彩色表格线检测；
  - `--enhance`：等价于同时开启全部增强项。
- **PDF 识别选项**（内置 PDFium 渲染与原生文本层提取；默认开启跨页合并）：
  - `--pdf-pages <spec>`：指定 1-based 页码范围（如 `1-5,8`、`2-`，默认全部页面）；
  - `--pdf-password <pwd>`：加密 PDF 打开密码（也可通过环境变量 `SNAP2EXCEL_PDF_PASSWORD` 传入）；
  - `--pdf-dpi <72..400>`：页面渲染分辨率（默认 `200` DPI）；
  - `--pdf-no-merge`：关闭跨页合并，每页输出为独立工作表；
  - `--pdf-keep-noise`：跨页合并时保留页码 / 打印时间等页脚行；
  - `--pdf-force-ocr`：强制对 PDF 走「渲染成图 + OCR」（默认电子版 PDF 优先读文本层）。
  - 示例：`Snap2Excel-PP-cli.exe statement.pdf --models models --pdf-password 123456 --pdf-pages 1-3 --algorithm self --out statement.xlsx`
- **日志与诊断**：
  - `--log-level trace|debug|info|warn|error|off`：设置日志级别；
  - `--log-file <path>`：指定日志输出文件路径；
  - `-v` / `--verbose`：同时将调试日志镜像输出到 stderr。
- **云端通道参数**：`--cloud PP-OCRv6|PP-OCRv5`、`--tencent v3|v2|v1`（两者不可同时使用），详见 [云端识别配置](cloud-ocr.md)。

## 4. 卸载

Snap2Excel-PP 为纯绿色便携软件，**不向注册表写入任何配置**，也不在 `%LOCALAPPDATA%` 留存用户数据：

- 所有快捷键、偏好设置与云端凭据（经 Windows DPAPI 加密）均保存在程序目录下的 `settings.json`；
- 运行日志保存在程序目录下的 `logs\`；
- 下载的模型保存在程序目录下的 `models\`。

卸载时只需退出正在运行的 `Snap2Excel-PP.exe`，直接删除整个程序目录即可彻底清理。如需保留模型以便日后使用，可先备份 `models\`。

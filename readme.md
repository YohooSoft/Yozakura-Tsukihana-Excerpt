# 摘录

用来收藏、查找和复习句子、词语与知识笔记的本地桌面应用。使用 Qt 6，公开源码可以独立构建。摘录库保存在本机，无需登录。联网检索和模型功能按需使用。

![摘录库与阅读详情](docs/library.png)

## 出处和说话人

输入「红楼梦」或「《红楼梦》」，详情和复习页都显示《红楼梦》。编辑时保留原来的输入，PDF 页码放在书名号外。手填「红楼梦.pdf·第8页」也会显示为《红楼梦.pdf》 · 第 8 页。

「作者」填作品作者，「说话人」可填说出这句话的人物。例如《红楼梦》里贾宝玉说的「这个妹妹我曾见过的。」，作者填曹雪芹，说话人填贾宝玉。说话人可以留空，也可以独立筛选、批量填写。保存一条后自动清空说话人。

## 生成标签和译文

先在「设置」连接本地或云端模型。添加摘录时，点正文下面的「AI 生成」，可以只选标签、只选译文或两项一起生成。目标语言初始为简体中文，遇到文言文时会要求模型译成现代白话。可以选英语、日语等语言，也可以直接输入语言名称。应用记住最近一次选用的目标语言。

- 勾选「自动」并确认接收地址和模型后，停止输入正文约 1.5 秒就会生成。此开关只在本次运行有效。切换模型、地址或密钥会关闭它。从助手用「摘录选文」带入内容也会关闭自动生成，避免把本地检索结果发给模型。点「停止」取消当前请求。
- 默认只填空白。手动生成时可以勾选「替换已填写的所选内容」。请求期间的手工修改会保留。生成后在「标签与译文」中核对，点「保存摘录」才入库。译文可换行，原文和「意思」各自保留。
- 标签可手填，用逗号、顿号、分号或 `#唐诗 #明月` 分隔。去重时忽略大小写。点击详情中的标签可筛选同类摘录，多标签筛选要求全部命中，也可按译文片段筛选。
- 生成时只将待处理的正文、编号、所选任务和翻译所需的目标语言交给配置的模型，不附带文件、作者、出处和对话历史。正文中自己写入的个人信息也会随正文发出。未配置模型时仍可手动编辑和保存。

[查看录入示例](docs/capture.png) · [查看生成选项](docs/generate.png)

## AI 助手

![AI 助手](docs/assistant.png)

在「想聊哪本书？」下选择书名，点「聊聊这本书」即可准备一份[可编辑的提问草稿](docs/assistant-book.png)。第一行已选中，可以直接输入自己的问题。核对下方的引用后，点发送或按 Ctrl+Enter。只选书或准备草稿不会联网。

- **图书从哪里来**　书目来自已保存摘录的「出处」。同一本书只列一次。书名号和 PDF 页码不影响归组，原始出处和页码保留。同名书按作者区分，缺少出处的记录不会被当成书。仍可在「摘录库」点「问 AI」单独讨论任意一条。
- **会引用哪些内容**　根据所选图书的摘录讨论，不会读取整本书或上传 PDF。草稿保留多行原文、说话人和 PDF 页码，不附带私人释义、标签或译文。摘录较多时，按库中顺序选取正文合计不超过 12,000 个 UTF-16 单元的摘录，标明引用数和总数。首条本身过长时会标明截断。
- **换书与追问**　切换书名会更新尚未编辑的引用。已修改的草稿会保留，点击「聊聊这本书」并确认才替换。对话、联网查资料和查摘录库各自保留输入与撤销记录。对话中可继续追问，点「新对话」清空上下文和各模式草稿后重新选书。选中文字可点「摘录选文」带到录入页核对。退出不会保存对话。

- **查摘录库** 在本机搜索正文、作者、说话人、出处、主题、意思、标签和译文，最多展示前十条。点「AI 解读」并确认，才会把这次显示的结果、搜索词和当前模型对话发给模型。
- **联网查资料** 仅发送搜索词，默认查[中文维基百科](https://www.mediawiki.org/wiki/API:Search)和 [Crossref](https://www.crossref.org/documentation/retrieve-metadata/rest-api/)，返回编号、摘要和来源链接。也可在设置中填入支持 [JSON 搜索](https://docs.searxng.org/dev/search_api.html) 的 SearXNG 地址来替代默认来源。解读基于检索结果，请回到原始资料核对。
- **连接模型** 在左下「设置」或输入框右下填写服务地址、模型名和密钥。使用 [Chat Completions](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create) 兼容接口。可填基址如 `https://api.openai.com/v1` 或完整的 `/chat/completions` 地址。本机服务可用 `http://localhost:11434/v1` 等回环地址并留空密钥，云端要求 HTTPS 和密钥。模型须已在对应服务可用。模型名、模型地址和自定义搜索地址在本机保留，密钥只用于当前进程。改模型地址会清除密钥及已有模型对话。不要在地址中嵌入凭据。

## 整份 PDF 高亮与批量整理

1. 在「批量整理」点「提取 PDF 高亮」，或从摘录库导入 PDF。程序在本机逐页读取 Highlight 批注对应的文字，每处高亮生成一条待选摘录，保留正文换行，出处包含文件名和从 1 开始的物理页码。默认类型为知识笔记。下划线、批注留言和一般正文不会导入。
2. 也可先在摘录库搜索或筛选，再点「载入库中结果」。点列表切换当前条目，勾选框决定处理范围。可逐条编辑，或在底栏对勾选项统一填写主题、作者、说话人、出处、意思或类型。统一填写出处会替换原页码。「添加标签」会将新标签并入已有标签。
3. 「AI 批量生成」为勾选项生成标签和译文。「AI 分类」单独建议主题。两者都需确认，只发送需要处理的正文和任务信息。取消、网络失败、编号不符或返回内容不完整时，整次操作不会改动草稿。
4. 「去重并保存」先显示新增、修改与合并数量。确认后一次写入，未勾选的草稿保留。所有字段完全相同才合并。同一引文的不同说话人、出处、标签或译文可以并存。字段中有竖线时会定位到该条，请修改或取消勾选。

[批量整理预览](docs/batch.png) · [窄窗助手](docs/assistant-compact.png)

PDF 需有可提取文字和真实高亮批注。扫描图片、已压平的彩色标记和受限制的文件可能无法读取。遇到文字层缺失或标注不完整，会提示检查相关页面。单文件上限为 512 MiB、10 万页、10 万条高亮，提取合计最多 8 Mi 个 UTF-16 代码单元。超过限制会停止并提示分卷。

## 从旧版迁入

打开「摘录库」，点底部的「导入」，选择原来的 `zhailu.cau` 或 `zhailu.file`。程序只读取所选文件，将新记录合并进独立的摘录库。加载和导入时，所有字段完全相同的记录只计一次。打开和退出都不会改写库，下一次成功添加新记录时才把去重后的内容写回应用库。同一句话的不同出处可以并存。

| 格式 | 字段顺序 | 处理方式 |
| --- | --- | --- |
| `.cau` | 正文、主题、出处、作者、类型、意思、说话人、标签、译文、目标语言 | 兼容六列、七列和十列，旧版缺少的列自动留空 |
| `.file` | 正文、主题、出处、作者 | 超过十个 Unicode 码点的正文归为句子，其余由本次导入时选择词语或句子。意思留空 |

文件使用 UTF-8，每行一条，用竖线分隔字段。接受 LF、CRLF 和末行无换行。遇到乱码、列数错误或无效字段时整批取消。旧版使用系统编码，如果旧文件采用其他编码，请先把副本转为 UTF-8。导出会写出全部已保存的数据，不受筛选条件影响。

库文件在 Qt 的 `AppDataLocation/zhailu.cau`。Linux 默认路径为 `~/.local/share/org.yohoosoft/org.yohoosoft.Excerpt/zhailu.cau`。保存时先核对已加载内容，再通过临时文件提交。请避免用其他程序同时编辑该文件。

包含标签或译文时，应用保存和导出带 `#!Excerpt-cau-v4` 文件头的十列文件。第八列用英文逗号连接标签。正文与译文都用 `\n` 表示换行、`\\` 表示反斜线。请使用支持 v4 的版本打开。

没有新字段时，有说话人就使用七列 v3，否则多行正文使用六列 v2，单行沿用无文件头的六列格式。v2、v3 只转义正文，无文件头的旧记录保留字面反斜线。

## 日常操作

- **Ctrl+N** 打开录入页，**Ctrl+S** 保存。正文支持回车换行和空行，不能只填空白。译文也可换行，其余字段保持单行。所有字段都不能包含竖线。连续录入会保留出处、作者和类型，可以直接修改或清空可选字段。未保存的草稿切页后仍保留，关窗时可保存、放弃或取消。
- **Ctrl+F** 搜索正文片段。展开「筛选」后，主题、出处、作者、说话人、意思和类型按完整值同时匹配。窄窗下详情移到结果列表下方。[深色窄窗预览](docs/compact.png)
- **随机复习** 每轮最多十条，轮内不重复。**我的进步** 以本次启动时的条数为基准，显示当前总量和新增数量。初始为空时不计算百分比。

## 构建与测试

需要 CMake 3.22+、C++17、Qt 6.2+（Widgets、Network 和测试用的 Test）、pkg-config 和 Poppler 的 C++ 内部头文件。桌面程序由 Qt Network 直接连接模型，无需 Node.js 或 Python。

在 Ubuntu 22.04 上，进入项目根目录后运行以下命令。其他系统请留意 Poppler 内部 API 的版本差异，已验证的版本是 22.02。

```sh
sudo apt install build-essential cmake qt6-base-dev pkg-config libpoppler-private-dev poppler-data
cmake -S . -B build/app -DCMAKE_BUILD_TYPE=Release
cmake --build build/app --parallel
ctest --test-dir build/app --output-on-failure
./build/app/Excerpt
```

配置时查看 `Excerpt UI` 一行。默认优先使用本机已安装的 Tsukihana Windows SDK 0.6，找不到时自动使用 Qt 6 Widgets。私有 SDK 不随项目分发，构建过程也不会下载它。两种界面使用相同的摘录库和设置。

| CMake 参数 | 构建方式 |
| --- | --- |
| `-DEXCERPT_UI=AUTO`（默认） | 优先使用已安装的 SDK，可通过 `CMAKE_PREFIX_PATH` 指定安装目录 |
| `-DEXCERPT_UI=QT` | 直接使用 Qt 6，跳过 SDK 查找 |
| `-DEXCERPT_UI=SDK` | 仅使用 SDK，缺失时配置失败 |

执行 `cmake --install build/app --prefix "$PWD/dist"` 后，程序和 PDF 提取工具都在 `dist/bin` 中。移动程序时将 `ExcerptPdfReader` 和 `Excerpt` 放在同一目录。

仅构建程序时可加 `-DBUILD_TESTING=OFF`。生成预览时使用独立临时库和示例诗句，不读取用户摘录。预览只创建新的 PNG 文件，指定文件已存在时会停止。可选页面有 library、capture、assistant、batch、review、progress。

```sh
QT_QPA_PLATFORM=offscreen ./build/app/Excerpt --preview build/example.png \
  --preview-width 880 --preview-theme dark --preview-page library
```

### 可选的 AI 接口联调

[联调工具](tools/ai-check) 单独使用 [OpenAI 官方 Node.js 包](https://github.com/openai/openai-node)，需要 Node.js 22 或更高版本。`npm test` 只访问本机模拟服务，使用 OpenSSL 命令行工具生成一次性 HTTPS 测试证书，测试结束后清理。`npm run check` 默认不发送请求。

```sh
cd tools/ai-check
npm ci --ignore-scripts
npm test
npm run check
```

连接真实服务时，在该目录运行以下 Bash 命令。确认地址和模型后再输入对应密钥。本机回环地址可使用 HTTP，无需密钥时直接回车。远程地址需要 HTTPS 和密钥。

```bash
(
  read -r -p '服务地址（含 /v1） ' OPENAI_BASE_URL
  read -r -p '模型名 ' OPENAI_MODEL
  read -r -s -p 'API 密钥 ' OPENAI_API_KEY
  echo
  export OPENAI_BASE_URL OPENAI_MODEL OPENAI_API_KEY
  node check.mjs --live
)
```

工具使用小猫和火车的固定例句，依次检查首轮对话、上下文追问、批量标签与英译、批量分类。最多发出四次请求，真实服务可能计费。工具不读取摘录库和桌面设置，不输出密钥、原始回复或服务端错误正文。通过表示这些样例符合预期，不能代替具体模型的质量评估。

## 项目沿革

本仓库从 [ClassifyAndUse/Microsoft-Software](https://github.com/ClassifyAndUse/Microsoft-Software/tree/fbf2cdccac2c94cd31a1016aaa81df818a41a680) 独立延续，保留原有 Git 历史和 [MPL 2.0](LICENSE)。当前主分支以 C++ 桌面程序替换 Python 工具。历史分支、标签及 [旧 Wiki 录入说明](docs/legacy/about-adding-a-excerpts.md) 仅作为旧版参考。

[桌面版设计](docs/design/desktop.md) · [Python 版行为记录](docs/design/fe28eb3c-860b-4cd7-8f75-516063e97546-r1.md)

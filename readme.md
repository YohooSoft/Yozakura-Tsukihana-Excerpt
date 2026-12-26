# 摘录 · Yozakura Tsukihana Excerpt

用来收藏、查找和复习句子、词语与知识笔记的本地桌面应用。界面基于 [Tsukihana Windows SDK](https://github.com/YohooSoft/Yozakura-Tsukihana-Windows-SDK) 的 Qt 6 工作区。摘录库保存在本机，无需登录。联网检索和模型功能按需使用。

![摘录库与阅读详情](docs/library.png)

## 出处和说话人

输入「红楼梦」或「《红楼梦》」，详情和复习页都显示《红楼梦》。编辑时保留原来的输入，PDF 页码放在书名号外，例如《红楼梦.pdf》 · 第 8 页。

「作者」填作品作者，「说话人」可填说出这句话的人物。例如《红楼梦》里贾宝玉说的「这个妹妹我曾见过的。」，作者填曹雪芹，说话人填贾宝玉。说话人可以留空，也可以独立筛选、批量填写。保存一条后自动清空说话人。

## AI 助手

![AI 助手](docs/assistant.png)

从「摘录库」点「问 AI」，或在助手中选一条摘录，点「聊聊这条」。问题会填入底栏，可编辑后发送。回车换行，Ctrl+Enter 发送。对话支持追问，选中文字可点「摘录选文」带到录入页核对。新对话会清空上下文，退出不会保存对话。

- **查摘录库** 在本机搜索正文、作者、说话人、出处、主题和意思，最多展示前十条。点「AI 解读」并确认，才会把这次显示的结果、搜索词和当前模型对话发给模型。
- **联网查资料** 仅发送搜索词，默认查[中文维基百科](https://www.mediawiki.org/wiki/API:Search)和 [Crossref](https://www.crossref.org/documentation/retrieve-metadata/rest-api/)，返回编号、摘要和来源链接。也可在设置中填入支持 [JSON 搜索](https://docs.searxng.org/dev/search_api.html) 的 SearXNG 地址来替代默认来源。解读基于检索结果，请回到原始资料核对。
- **对话与分类** 在左下「设置」或输入框右下填写服务地址、模型名和密钥。使用 [Chat Completions](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create) 兼容接口。可填基址如 `https://api.openai.com/v1` 或完整的 `/chat/completions` 地址。本机服务可用 `http://localhost:11434/v1` 等回环地址并留空密钥，云端要求 HTTPS 和密钥。模型须已在对应服务可用。模型名、模型地址和自定义搜索地址在本机保留，密钥只用于当前进程。改模型地址会清除密钥及已有模型对话。不要在地址中嵌入凭据。

## 整份 PDF 高亮与批量整理

1. 在「批量整理」点「提取 PDF 高亮」，或从摘录库导入 PDF。程序在本机逐页读取 Highlight 批注对应的文字，每处高亮生成一条待选摘录，保留正文换行，出处包含文件名和从 1 开始的物理页码。默认类型为知识笔记。下划线、批注留言和一般正文不会导入。
2. 也可先在摘录库搜索或筛选，再点「载入库中结果」。点列表切换当前条目，勾选框决定处理范围。可逐条编辑，或在底栏对勾选项统一填写主题、作者、说话人、出处、意思或类型。统一填写出处会替换原页码。
3. 「AI 分类」经确认后分批发送勾选的正文，生成可修改的主题建议。不会上传 PDF 文件、作者或独立的出处字段。取消、网络失败、编号不符或返回内容不完整时，整次分类不生效。
4. 「去重并保存」先显示新增、修改与合并数量。确认后一次写入，未勾选的草稿保留。所有字段完全相同才合并。同一引文的不同说话人或不同出处可以并存。字段中有竖线时会定位到该条，请修改或取消勾选。

[批量整理预览](docs/batch.png) · [窄窗助手](docs/assistant-compact.png)

PDF 需有可提取文字和真实高亮批注。扫描图片、已压平的彩色标记和受限制的文件可能无法读取。遇到文字层缺失或标注不完整，会提示检查相关页面。单文件上限为 512 MiB、10 万页、10 万条高亮，提取合计最多 8 Mi 个 UTF-16 代码单元。超过限制会停止并提示分卷。

## 从旧版迁入

打开「摘录库」，点底部的「导入」，选择原来的 `zhailu.cau` 或 `zhailu.file`。程序只读取所选文件，将新记录合并进独立的摘录库。加载和导入时，所有字段完全相同的记录只计一次。打开和退出都不会改写库，下一次成功添加新记录时才把去重后的内容写回应用库。同一句话的不同出处可以并存。

| 格式 | 字段顺序 | 处理方式 |
| --- | --- | --- |
| `.cau` | 正文、主题、出处、作者、类型、意思、说话人 | 旧版六列自动补空说话人，类型支持句子、词语、知识笔记 |
| `.file` | 正文、主题、出处、作者 | 超过十个 Unicode 码点的正文归为句子，其余由本次导入时选择词语或句子。意思留空 |

文件使用 UTF-8，每行一条，用竖线分隔字段。接受 LF、CRLF 和末行无换行。遇到乱码、列数错误或无效字段时整批取消。旧版使用系统编码，如果旧文件采用其他编码，请先把副本转为 UTF-8。导出会写出全部已保存的数据，不受筛选条件影响。

库文件在 Qt 的 `AppDataLocation/zhailu.cau`。Linux 默认路径为 `~/.local/share/org.yohoosoft/org.yohoosoft.Excerpt/zhailu.cau`。保存时先核对已加载内容，再通过 SDK 临时文件提交。请避免用其他程序同时编辑该文件。

未填说话人时沿用六列格式，多行正文使用 `#!Excerpt-cau-v2` 文件头。只要有一条填写了说话人，保存和导出就使用 `#!Excerpt-cau-v3` 文件头，整份文件的第七列存放说话人。v2 和 v3 都在正文中用 `\n` 表示换行、`\\` 表示反斜线。请使用新版打开这类文件。旧文件中的反斜线按原文保留。

## 日常操作

- **Ctrl+N** 打开录入页，**Ctrl+S** 保存。正文支持回车换行和空行，不能只填空白。其他字段保持单行，所有字段都不能包含竖线。连续录入会保留出处、作者和类型，可以直接修改或清空可选字段。未保存的草稿切页后仍保留，关窗时可保存、放弃或取消。 [多行录入示例](docs/capture.png)
- **Ctrl+F** 搜索正文片段。展开「筛选」后，主题、出处、作者、说话人、意思和类型按完整值同时匹配。窄窗下详情移到结果列表下方。[深色窄窗预览](docs/compact.png)
- **随机复习** 每轮最多十条，轮内不重复。**我的进步** 以本次启动时的条数为基准，显示当前总量和新增数量。初始为空时不计算百分比。

## 构建与测试

Linux 还需要 pkg-config 和 Poppler 的 C++ 内部头文件。Ubuntu 22.04 可安装 `pkg-config libpoppler-private-dev poppler-data`。已验证 Poppler 22.02，其他版本的内部 API 可能不同。部署时将 `ExcerptPdfReader` 和 `Excerpt` 放在同一目录。

需要 CMake 3.22+、C++17、Qt 6.2+ Widgets、Network、Test，以及 SDK 0.6。下面的 Linux 命令假设有私有 SDK 仓库的读取权限，系统已安装 SDK 构建依赖。SDK 源码放在仓库外。已有安装时直接把 CMAKE_PREFIX_PATH 指向安装目录。

```sh
git clone git@github.com:YohooSoft/Yozakura-Tsukihana-Windows-SDK.git ../excerpt-sdk
git -C ../excerpt-sdk checkout --detach cbab090eddef40bf07cc6f560e55a2bc898387ce
cmake -S ../excerpt-sdk -B build/sdk -DCMAKE_BUILD_TYPE=Release \
  -DTSUKIHANA_BUILD_TESTS=OFF -DTSUKIHANA_BUILD_EXAMPLES=OFF -DTSUKIHANA_BUILD_TOOLS=OFF
cmake --build build/sdk --parallel
cmake --install build/sdk --prefix "$PWD/build/prefix"
cmake -S . -B build/app -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/build/prefix"
cmake --build build/app --parallel
ctest --test-dir build/app --output-on-failure
./build/app/Excerpt
```

仅构建程序时可加 `-DBUILD_TESTING=OFF`。生成预览时使用独立临时库和示例诗句，不读取用户摘录。预览只创建新的 PNG 文件，指定文件已存在时会停止。可选页面有 library、capture、assistant、batch、review、progress。

```sh
QT_QPA_PLATFORM=offscreen ./build/app/Excerpt --preview build/example.png \
  --preview-width 880 --preview-theme dark --preview-page library
```

## 项目沿革

本仓库从 [ClassifyAndUse/Microsoft-Software](https://github.com/ClassifyAndUse/Microsoft-Software/tree/fbf2cdccac2c94cd31a1016aaa81df818a41a680) 独立延续，保留原有 Git 历史和 [MPL 2.0](LICENSE)。当前主分支以 C++ 桌面程序替换 Python 工具。历史分支、标签及 [旧 Wiki 录入说明](docs/legacy/about-adding-a-excerpts.md) 仅作为旧版参考。

[桌面版设计](docs/design/desktop.md) · [Python 版行为记录](docs/design/fe28eb3c-860b-4cd7-8f75-516063e97546-r1.md)

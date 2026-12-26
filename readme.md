# 摘录 · Yozakura Tsukihana Excerpt

用来收藏、查找和复习句子、词语与知识笔记的本地桌面应用。界面基于 [Tsukihana Windows SDK](https://github.com/YohooSoft/Yozakura-Tsukihana-Windows-SDK) 的 Qt 6 工作区。数据存放在当前用户的设备上，无需登录。

![摘录库与阅读详情](docs/library.png)

## 从旧版迁入

打开「摘录库」，点底部的「导入」，选择原来的 `zhailu.cau` 或 `zhailu.file`。程序只读取所选文件，将新记录合并进独立的摘录库。加载和导入时，六列完全相同的记录只计一次。打开和退出都不会改写库，下一次成功添加新记录时才把去重后的内容写回应用库。同一句话的不同出处可以并存。

| 格式 | 字段顺序 | 处理方式 |
| --- | --- | --- |
| `.cau` | 正文、主题、出处、作者、类型、意思 | 保留六列，类型支持句子、词语、知识笔记 |
| `.file` | 正文、主题、出处、作者 | 超过十个 Unicode 码点的正文归为句子，其余由本次导入时选择词语或句子。意思留空 |

文件使用 UTF-8，每行一条，用竖线分隔字段。接受 LF、CRLF 和末行无换行。遇到乱码、列数错误或无效字段时整批取消。旧版使用系统编码，如果旧文件采用其他编码，请先把副本转为 UTF-8。导出会写出全部已保存的六列数据，不受筛选条件影响。

库文件在 Qt 的 `AppDataLocation/zhailu.cau`。Linux 默认路径为 `~/.local/share/org.yohoosoft/org.yohoosoft.Excerpt/zhailu.cau`。保存时先核对已加载内容，再通过 SDK 临时文件提交。请避免用其他程序同时编辑该文件。

仅含单行正文时，保存和导出沿用原格式。含多行正文的 `.cau` 文件以 `#!Excerpt-cau-v2` 独占首行，在正文中用 `\n` 表示换行、`\\` 表示反斜线。请使用新版打开这类文件。旧文件中的反斜线按原文保留。

## 日常操作

- **Ctrl+N** 打开录入页，**Ctrl+S** 保存。正文支持回车换行和空行，不能只填空白。其他字段保持单行，所有字段都不能包含竖线。连续录入会保留出处、作者和类型，可以直接修改或清空可选字段。未保存的草稿切页后仍保留，关窗时可保存、放弃或取消。 [多行录入示例](docs/capture.png)
- **Ctrl+F** 搜索正文片段。展开「筛选」后，主题、出处、作者、意思和类型按完整值同时匹配。窄窗下详情移到结果列表下方。[深色窄窗预览](docs/compact.png)
- **随机复习** 每轮最多十条，轮内不重复。**我的进步** 以本次启动时的条数为基准，显示当前总量和新增数量。初始为空时不计算百分比。

## 构建与测试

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

仅构建程序时可加 `-DBUILD_TESTING=OFF`。生成预览时使用独立临时库和示例诗句，不读取用户摘录。预览只创建新的 PNG 文件，指定文件已存在时会停止。可选页面有 library、capture、review、progress。

```sh
QT_QPA_PLATFORM=offscreen ./build/app/Excerpt --preview build/example.png \
  --preview-width 880 --preview-theme dark --preview-page library
```

## 项目沿革

本仓库从 [ClassifyAndUse/Microsoft-Software](https://github.com/ClassifyAndUse/Microsoft-Software/tree/fbf2cdccac2c94cd31a1016aaa81df818a41a680) 独立延续，保留原有 Git 历史和 [MPL 2.0](LICENSE)。当前主分支以 C++ 桌面程序替换 Python 工具。历史分支、标签及 [旧 Wiki 录入说明](docs/legacy/about-adding-a-excerpts.md) 仅作为旧版参考。

[桌面版设计](docs/design/desktop.md) · [Python 版行为记录](docs/design/fe28eb3c-860b-4cd7-8f75-516063e97546-r1.md)

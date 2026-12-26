# Excerpt 桌面摘录设计

用户要求「基于 https://github.com/YohooSoft/Yozakura-Tsukihana-Windows-SDK 开发」「完整改写为桌面版，替换 Python 工具」。以下是本次实现约定。对照旧稿 fe28eb3c 修订 1，窗口与命令行的录入统一至 R002，旧模块的读写和查找并入 R004、R003。保留文件互通，退出 Python 包、脚本与旧安装流程。旧稿记录的错误不作为新验收预期。

## desktop R001 窗口与库

CMake 构建 C++17、Qt 6 Widgets 可执行文件 Excerpt，链接 Tsukihana::Windows，CTest 使用隔离的用户目录。src/main.cpp 启动 SDK Application，WorkspaceWindow 用 addPage 承载各任务，导航与玻璃沿用 SDK 默认值。嵌套内容用 Qt 自动布局，窄窗可滚动，独立图标按钮为圆形。录入和检索各有自己的输入状态，切页保留草稿。命令共用处理函数，输入与校验由 DataBinding 同步，文件与确认弹窗属于当前窗口。

```ui
<main>
    <section>查找与详情，导入和导出</section>
    <section>录入正文、主题、出处、作者、说话人、类型、意思</section>
    <section>AI 助手和资料检索</section>
    <section>PDF 高亮与批量整理</section>
    <section>随机复习</section>
    <section>进步统计</section>
</main>
```

src/library.h 的公开骨架如下。批处理扩展见 R009。QString 操作结果为空表示成功，否则提供错误。库仅在首实例持有，启动时加载一次，文件提交成功才替换已提交列表。索引均从零开始。

```cpp
#include <tsukihana/windows.h>
#include <QList>
#include <QString>
struct Entry { QString text, theme, source, author, type, meaning, speaker; };
class Library {
public:
    explicit Library(QString path);
    QString load();
    QString add(const Entry &);
    QString importFile(const QString &path, const QString &shortType, int &added);
    QString exportFile(const tsukihana::windows::FileTarget &target) const;
    const QList<Entry> &entries() const;
    QList<int> search(const Entry &filter) const;
    QList<int> review() const;
    int initialCount() const;
};
void buildPages(tsukihana::windows::WorkspaceWindow &window, Library &library);
```

```pseudocode
以固定应用标识按 Single 模式 run，后启动者唤起首实例并退出。
首实例仅在用户应用数据目录读写独立摘录库，缺库从零开始，首次提交若目标已存在则拒绝覆盖。
现有库按 R004 格式规则完整加载，读取或校验失败则报错并阻止写入，禁止把损坏的库当空库保存。
以成功加载的总数固定会话基数，所有页面读取同一 Library，退出不重写。

test launch:
    when:
        用 CMake 构建、运行 CTest 中的窗口测试，在空应用目录和带旧库的工作目录启动，第一窗口出现后再次启动。
    then:
        验证 Excerpt 无需 Python 可启动，只有一个工作窗口，空库零条，旧库字节不变，宽窄窗口均能到达四项任务。
test damaged:
    when:
        在独立库写入残缺行，启动后尝试录入并退出。
    then:
        验证报告加载失败，不能提交，文件原样保留。
```

## capture R002 录入与关窗

```pseudocode
正文使用多行纯文本编辑器，回车插入换行，Ctrl+S 保存。列表将换行显示为空格，详情和复习保留分行。
录入页按正文、主题、出处、作者、类型、意思和可选的说话人组成 Entry，类型默认句子，可选词语和知识笔记。其他元数据可空。
保存调用 add，按 R004 校验全部字段，同库内七字段完全相同则提示重复，否则走 R004 原子提交。
成功即更新列表和统计，清空正文、主题、意思与说话人，保留出处和作者供连续录入，可直接删空，重置未保存标记。
失败保留草稿并提示。以表单初始或上次保存后状态为基准，改动后关窗经 setCloseGuard 调用 confirmSave。
取消留下草稿，放弃只丢弃草稿，保存走同一路径且仅成功才关闭。

test capture_rows:
    when:
        新建正文甲 乙、春、书、李、知识笔记、义，保存后检查表单，再录入相同记录，随后仅改作者再保存，重启。
    then:
        验证成功后出处和作者仍在，重复提示且未追加，重启可读两行且内部空格和两位作者均保留。
test guard:
    when:
        分别以纯空白正文、含竖线的字段或带回车换行的非正文字段保存，再以有效草稿切页后关窗选择取消，分别测试保存失败、保存成功与放弃。
    then:
        验证非法字段均被拒绝，取消与失败留窗保留输入且库不变，成功只追加一次并关窗，放弃关窗无写入。
```

## lookup R003 组合查阅

```pseudocode
查找页将条件传给 search，空条件不限，正文取子串，主题、作者、说话人、类型和意思各取相等，出处以带书名号的展示值比较，所有条件同时满足才返回该行索引。
按库顺序呈现命中列表，选中时按原索引展示各字段，零命中清除旧详情。重置恢复全部，提交后按当前条件重新筛选。

test filter_rows:
    when:
        以春雨、春、书、李、词语、义为目标，前置五行各仅把前五列之一改为夏、春天、书二、李二、句子中的对应值。查雨、春、书、李、词语。选中后改查雪，再重置。
    then:
        验证仅命中索引五，详情与目标六列一致，查雪为空且无旧详情，重置得六行。
```

## exchange R004 兼容与提交

```pseudocode
从 FileDialog 明确选入外部文件，取消不操作。importFile 先置 added 为零，只读解析全文件，拒绝以活动库为交换目标。
严格解码 UTF-8，接受 LF、CRLF 及末行无换行。逐行按竖线切分，保留空列。四列 .file 为正文、主题、出处、作者，六列 .cau 为 Entry 前六项，v3 七列 .cau 追加说话人。
四列补空意思，正文按 Unicode 码点超过十个填句子，否则用本批所选短文类型，默认词语，可改句子。六列保留原字段。四列和六列的说话人均置空。
共享检查列数、正文非全空白、所有字段均禁止竖线和裸回车，仅正文允许 LF 换行，类型为 R002 三种之一。读取、编码或记录错误整批拒绝，报告原因。
有说话人时首行写入 #!Excerpt-cau-v3，否则有多行正文时写入 #!Excerpt-cau-v2。两种格式均对正文转义，反斜线写为 \\、换行写为 \n。读入时只解码正文，未知转义整批拒绝。无说话人的单行库保持旧格式。
从当前列表构建候选，按七字段全等去除与现库及批内的重复，按输入顺序追加，零新增不写。录入与导入均先写完整 UTF-8 临时文件再原子提交。
提交失败报错，磁盘原库和已提交内存不变。成功才发布候选并刷新界面，导入返回实际新增数。
导出选择外部目标，拒绝活动库含等效路径。exportFile 通过 Files 按 FileTarget 覆盖决定保存全部已提交行，按所选格式写入六或七列，以换行结束。取消或失败不改原文件与库。

test migrate:
    when:
        已有乙。四列文件含十字、十一字和重复十字记录，末行无换行。默认导入两次，再以句子导入。另导入同文不同主题的六列记录，导出至新文件后用空库读回。
    then:
        验证前三批新增数依次为二、零、一，十字默认词语也可选句子，十一字恒为句子，补空意思。乙和不同主题均保留，源文件字节不变，六列往返完全一致。
test safe_io:
    when:
        分别导入有效行后跟缺列、非法类型或非法编码的文件，取消选择，模拟有效导入和录入最终写入失败，重试成功。尝试导出至活动库及未授权覆盖的已有文件。
    then:
        验证每次失败或取消均无部分写入，内存、统计和原文件不变，导入错误新增数为零，重试仅追加预期行，两次危险导出均被拒绝。
```

## growth R005 会话进步

```pseudocode
以 entries 的实时条数减 initialCount 得净增量。基数非零时显示增量除以基数的百分比，零基数时明确无可比比例。查找和复习不改变基数。
test progress:
    when:
        空库新增一条，重启后导入另一条及重复行，查找和复习后查看统计。
    then:
        验证首轮总数一且增一，无除零，重启基数一，导入后总数二且增一，增长百分之一百。
```

## recall R006 随机复习

```pseudocode
开始时 review 将全部有效索引随机打乱，截取至多十条。空库提示无内容，不取索引。逐条展示当前记录，下一条只沿本轮结果前进，到末尾结束，可重新开始。
test random_round:
    when:
        分别以零、一、九、十、十一条不同记录开始复习并走到末尾，多次重开。
    then:
        验证空库不取值，各轮长度依次为零、一、九、十、十，索引合法且轮内互异，结束不越界，库顺序不变。检查实现确实执行随机打乱。
```

原有 CTest 入口的验收骨架。

```cpp
void launch();
void damaged();
void capture_rows();
void guard();
void filter_rows();
void migrate();
void safe_io();
void progress();
void random_round();
```

## assistant R007 资料与交流

用户要求可配置的 OpenAI 兼容接口，支持本地模型和云端。参考用户提供的工作区截图，保留 SDK 侧栏和标题栏。空会话在中间选择摘录，消息替换空会话引导。底部多行输入区包含更多、模式、模型和发送或停止。连接设置由侧栏底部和输入区共用，窄窗中字段上下排列。

- 点击「聊聊这条」或「问 AI」只把原文放入问题草稿。主动发送才发起模型请求。当前会话的成功问答随追问发送，切页保留，换模型地址清除，清空或退出后不写入磁盘。选文送入添加页时保护已有草稿。
- 摘录检索完全本地执行。联网检索只发送搜索词，默认并行查询中文维基百科与 Crossref，配置 SearXNG 后改用单一服务。提供来源编号、摘要和链接，允许一个检索源出错时继续阅读另一源的结果。
- 新检索立即取消旧结果的解读入口。成功后由用户确认本次检索词和模型地址，再提交可见结果。初次填入服务地址应保留待解读资料。
- 本机回环以外只接受 HTTPS。密钥仅发送给模型，不随检索发送。禁止自动跟随重定向。网络错误不回显响应正文，保留输入。单响应上限 2 MiB，对话超时 120 秒，检索超时 20 秒。
- 入口与验收见 src/assistant.cpp、src/research.cpp、tests/research_test.cpp 和 ui_test 的 assistant、assistantSafety。

## highlights R008 整份 PDF 的高亮原文

用户明确只要高亮部分。SDK 文件选择器将 PDF 转交同目录独立进程 ExcerptPdfReader，在本机遍历物理页，识别 Highlight 注释并将 QuadPoints 转换到文字坐标系，按字形中心归属还原一条高亮的原文及换行。出处包含文件名和物理页码。批注留言、下划线、邻近未标记正文均不入选。遇到缺失范围、文字不可读的高亮时报告页码，不把残缺的多行内容当作完整摘录。

读取中可取消，文件错误、进程异常、超限或 60 秒无进度时结束。只有取得可用结果后才替换预览，放弃旧草稿前须确认。文件内容不自动进入模型或摘录库。验收见 tests/pdf_test.cpp 与 ui_test 的 pdfBatch。

## batch R009 手动批改、去重和 AI 分类

从当前筛选结果载入原始行及其索引，或从 PDF 生成待新增行。列表选择控制编辑器，勾选控制批量操作。每条正文支持多行，批量填写不改正文。AI 每次只发送勾选项的编号和正文，每组最多 12 条，合计 6000 个 UTF-16 代码单元以内，单条超长时独立请求。仅接受每个编号恰好对应一个合法主题的完整结果，顺序可变。所有组成功后才更新草稿，取消或任何一组无效时保留先前内容。

Library::batch 接受 BatchChange 列表。索引 -1 表示追加，其余行要求原值和索引仍匹配。预检返回新增、修改及重复数量，字段校验失败选中实际出错行。用户确认后重验快照，一次提交。优先保留未修改行，按最终七列精确相等合并。未勾选草稿继续保留，更新索引后可以继续整理。提交成功刷新检索与进度，重置复习轮次避免已合并行的旧索引越界。验收见 tests/batch_test.cpp 与 ui_test 的 pdfBatch、classification。

## attribution R010 出处与说话人

出处展示统一调用 formatSource。编辑器获得焦点时使用原始输入，失焦后展示《书名》。不改写旧记录，不重复添加书名号，PDF 页码放在外面。原始出处仍参与精确去重。说话人可留空，独立于作者。详情和复习页在正文上方以小字呈现类型和主题。多行引文下方右对齐显示「—— 说话人」，下一行合排作者与《书名》。缺少说话人时整行隐藏，不用作者补位。仅有作者时保留作者标签。助手选书框展示作者与《书名》，引文下单列说话人。助手本机检索可以按说话人命中，批量 AI 分类仍只发送正文和编号。

录入、筛选、批量编辑与文件交换共用 Entry::speaker。同文同出处但说话人不同的两条记录须分别保留。载入旧库不会触发写入，含说话人时保存的 v3 文件需用支持该格式的版本打开。回归入口为 LibraryTest::source_and_speaker、LibraryTest::speaker_format、UiTest::speaker 以及 batch_test。

位图字体文件说明
=================

SD 卡字体目录结构
-----------------

SD 卡根目录下放置以下文件：

    /font/unifont-15.0.01_16px.bin   — 标题字体 (16px 像素尺寸)
    /font/fusion-pixel_12px.bin      — 艺术家字体 (12px 像素尺寸)

路径定义在 src/AppConfig.h：

    TITLE_FONT_BIN_PATH   = "/font/unifont-15.0.01_16px.bin"
    ARTIST_FONT_BIN_PATH  = "/font/fusion-pixel_12px.bin"

如 SD 卡未插入或字体文件缺失，系统自动降级为 LovyanGFX 内置字体，
串口日志会输出字体加载状态。


BFN1 字体格式规范
-----------------

字体文件使用自定义二进制格式，标识符 "BFN1"，版本 1。

文件头 (BitmapFontHeader) — 20 字节：

    偏移  大小  类型     字段         说明
    ──────────────────────────────────────────
    0     4     char[4]  magic        "BFN1"
    4     2     uint16   version      版本号，当前为 1
    6     2     uint16   pixelSize    字体像素尺寸
    8     2     uint16   ascent      升部高度 (基线以上)
    10    2     uint16   descent     降部高度 (基线以下)
    12    4     uint32   glyphCount  字形总数
    16    4     uint32   dataOffset  位图数据区起始偏移

字形记录 (BitmapFontGlyph) — 每个 32 字节，共 glyphCount 个：

    偏移  大小  类型     字段          说明
    ──────────────────────────────────────────
    0     4     uint32   codepoint      Unicode 码位
    4     4     uint32   bitmapOffset   位图数据偏移 (相对于 dataOffset)
    8     4     uint32   bitmapSize     位图数据字节数
    12    2     uint16   width          字形宽度 (像素)
    14    2     uint16   height         字形高度 (像素)
    16    2     uint16   stride         每行字节数 (ceiling(width/8))
    18    2     int16    advance        水平步进 (像素)
    20    2     int16    offsetX        绘制 X 偏移
    22    2     int16    offsetY        绘制 Y 偏移 (相对基线)
    24    8     —        (对齐填充)

字形记录紧接文件头之后，数据区起始 = sizeof(header) + glyphCount * 32。
数据区按 glyphCount 索引号顺序追加，记录按 codepoint 升序排列。
字形位图为 1bpp 格式，行优先，每行 stride 字节，最高位为最左像素。
查找使用二分搜索，辅以 Unicode BMP 256 页缓存加速。


缓存机制
--------

系统使用三级缓存提高字形查找和渲染效率：

1. LRU 字形位图缓存 — 48 槽位，缓存最近使用的字形位图数据
   (最大 96 字节/槽位，超过此大小的字形不缓存)
2. 缺失字形缓存 — 128 槽位，环形队列记录未找到的 codepoint，
   避免重复搜索已确认缺失的字形
3. Unicode BMP 页缓存 — 256 槽位，每个 BMP 页 (256 个码位)
   记录该页在字形表中的起止索引范围，将二分搜索范围缩小到 ~256 个记录

字形预热：新曲目信息到达后，系统在多个帧内逐步预热字形缓存
(每帧预算 2ms、最多 1 个字形)，避免单帧大量加载造成显示卡顿。


UTF-8 编码支持
--------------

支持 1–4 字节 UTF-8 序列，覆盖 Unicode BMP 及补充平面。
无法识别的字节序列渲染为 '?' 占位符。
空格字符 (U+0020, U+00A0, U+2000–U+200A, U+202F, U+205F, U+3000 等)
统一按 SPACE_ADVANCE (6px) 处理，不进入缓存。


字体许可
--------

本项目固件代码采用 AGPL-3.0 许可（见仓库根目录 LICENSE 文件）。
以下字体文件以"单纯聚合"（mere aggregation）方式独立存放在 SD 卡中，
属于独立作品，互不传染许可。

- **Unifont 15.0.01** (16px)
  许可：GPLv2+（含字体嵌入例外）/ SIL Open Font License 1.1 双许可
  来源：http://unifoundry.com/unifont/
  说明：覆盖全部 Unicode BMP，适合多语言标题显示
  字体与固件之间不构成衍生作品关系。

- **Fusion Pixel** (12px)
  许可：SIL Open Font License 1.1
  来源：https://github.com/TakWolf/fusion-pixel-font
  说明：开源泛中日韩像素字体（黑体风格），适合艺术家信息显示
  作者：TakWolf (https://takwolf.com)
  构建工具以 MIT 许可发布，字体本身以 OFL 1.1 发布。

SIL OFL 1.1 明确允许字体嵌入软件分发，不要求使用该字体的软件也采用 OFL 许可。
因此上述字体可与 AGPL-3.0 项目自由配合使用。


推荐字体来源
------------

- Unifont 16px: http://unifoundry.com/unifont/
  覆盖全部 Unicode BMP，适合多语言标题显示
- Fusion Pixel 12px: https://github.com/TakWolf/fusion-pixel-font
  等宽像素字体，适合艺术家信息显示

需要将字体转换为 BFN1 格式后才能使用。
转换工具请参考项目 tools/ 目录（如有）或自行编写。

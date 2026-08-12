### 编译
qmake Mp4SnapTool.pro
make

### 说明
视频网格预览逻辑已整合进主程序(`video_grid.c`/`video_grid.h`),
通过 `video_grid_generate_png()` 直接调用,不再依赖外部 `video_grid` 二进制。

依赖: Qt5、FFmpeg (libavcodec/libavformat/libavutil/libswscale)

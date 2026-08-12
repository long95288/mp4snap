#ifndef VIDEO_GRID_H
#define VIDEO_GRID_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 生成视频网格预览图(PNG)。
   参数:
     input_file - 输入视频文件路径
     rows       - 网格行数(>0)
     cols       - 网格列数(>0)
     out_data   - 输出参数,成功时指向 malloc 分配的 PNG 数据缓冲区,
                  调用者需用 free() 释放
     out_size   - 输出参数,成功时为数据长度
   返回: 0 成功, 非0 失败 */
int video_grid_generate_png(const char *input_file, int rows, int cols,
                            unsigned char **out_data, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* VIDEO_GRID_H */

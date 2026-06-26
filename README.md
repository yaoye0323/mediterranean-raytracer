# 地中海离线渲染 - 光线追踪

计算机图形学原理课程大作业，基于 OpenGL/GLUT 实现的光线追踪离线渲染器。

## 功能

- 光线追踪渲染
- 地中海场景离线渲染
- 使用 stb_image 进行纹理加载

## 编译运行

需要 OpenGL/GLUT 环境：

```bash
g++ -o raytracer 光线追踪.cpp -lglut -lGL -lGLU -lm
g++ -o renderer 地中海离线渲染.cpp -lglut -lGL -lGLU -lm
```

## 文件说明

- `光线追踪.cpp` - 光线追踪渲染器
- `地中海离线渲染.cpp` - 地中海场景离线渲染
- `stdlib.h` - 自定义标准库头文件
- `使用说明(1).docx` - 详细使用说明文档

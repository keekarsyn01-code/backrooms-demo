# 后室（Backrooms）第一人称 OpenGL Demo

这是一个使用 **C++17 + OpenGL 3.3 Core Profile + GLAD + GLFW + GLM** 编写的课程上机项目，并使用 Windows 自带 `winmm` 播放运行时合成的环境声。场景每次启动时随机生成，包含平直走廊、上下坡、转角、可进入的房间和柱子空间；所有几何、纹理与环境声均由代码生成，不读取任何外部图片、模型或音频文件。

## 运行效果

- 80×80 网格的随机可连通布局，主路径 6–9 段，所有分支都收束到可进入的房间，不生成断头走廊。
- 第一人称 WASD 移动、鼠标视角、分轴圆形碰撞、坡面双线性高度插值。
- 运行时生成的墙纸、地毯、吊顶和灯板纹理，近看有竖纹、绒面颗粒、吊顶板缝和灯板边框。
- 低环境光、最近 16 盏点光源的距离衰减、Blinn-Phong 高光、暗角、指数雾与 Gamma 校正。
- 运行时合成的经典后室环境声：镇流器嗡鸣、低频空气噪声与轻微嘶声无缝循环。
- 标题栏 FPS/相机坐标/种子，F2 BMP 截图。
- 六项克制的低恐效果，均有独立开关。
- 右上角俯视小地图：显示地板、走过的格子、黄色灯点和玩家朝向三角。

六张验收截图位于 `screenshots/`：

| 文件 | 场景 |
| --- | --- |
| `01_flat_corridor.bmp` | 平直长走廊 |
| `02_slope.bmp` | 上坡中段朝坡顶方向 |
| `03_corner_branch.bmp` | 转角与分支入口 |
| `04_room_pillars.bmp` | 带柱子的房间 |
| `05_room_fog.bmp` | 房间深处的雾与地毯污渍 |
| `06_lights_out.bmp` | 远处吊灯熄灭 |

## 构建

依赖已放在 `third_party/` 中：

- `third_party/glfw-3.4`：GLFW 源码
- `third_party/glad`：GLAD 源码与头文件
- `third_party/glm`：GLM 头文件库

在项目根目录执行：

```bash
cmake -S . -B build
cmake --build build --config Release
```

生成的可执行文件：

```text
build/Release/backrooms.exe
```

程序会在当前目录或可执行文件向上两级目录中查找 `shaders/`，因此从项目根目录或 `build/Release` 启动都能找到着色器。

要求：

- CMake ≥ 3.20
- 支持 C++17 的 MSVC（Visual Studio 2022 或更新版本）
- OpenGL 3.3 及以上显卡驱动
- Windows 自带 `WinMM` 音频输出（无需安装额外运行库）

## 操作

| 输入 | 功能 |
| --- | --- |
| `W` `A` `S` `D` | 前后左右移动（沿相机水平朝向，基础速度 3.0 m/s） |
| `Shift` | 加速到 1.8 倍 |
| 鼠标 | 转动视角 |
| `Esc` | 退出 |
| `F2` | 保存当前画面为 `screenshots/shot_年月日_时分秒.bmp`，控制台打印路径和平均亮度 |

## 命令行

```text
backrooms [--seed N] [--check] [--tour]
```

- 不指定 `--seed` 时使用当前时间作为随机种子。
- `--seed N`：固定种子，便于重现布局。
- `--check`：只生成并自检布局，打印报告；全部通过时最后一行为 `LAYOUT OK`。
- `--tour`：验收辅助模式，使用固定种子自动巡览六个场景并保存上述六张图片；正常游玩不需要该参数。

示例：

```bash
build/Release/backrooms.exe --seed 20261128
build/Release/backrooms.exe --seed 20261128 --check
build/Release/backrooms.exe --seed 20261128 --tour
```

## 目录结构

```text
后室demo/
  CMakeLists.txt
  README.md
  项目说明.md
  .gitignore
  src/
    main.cpp          程序入口、输入、碰撞、标题栏、巡览截图
    Layout.h/.cpp     布局、高度场、灯光、房间、自检
    MeshBuilder.h/.cpp 地板、天花板、墙、灯板网格
    TextureGen.h/.cpp 运行时程序纹理
    AmbientAudio.h/.cpp 运行时合成的环境声
    Minimap.h/.cpp    右上角俯视小地图
    Screenshot.h/.cpp 手动 BMP 写入与亮度统计
    Horror.h/.cpp     低恐设置与效果
    Shader.h          Shader 封装（作业提供）
    Camera.h          Camera 封装（作业提供，少量参数调整）
  shaders/
    scene.vert/.frag
    minimap.vert/.frag
  screenshots/
    01_flat_corridor.bmp ... 06_lights_out.bmp
  third_party/
    glfw-3.4/ glad/ glm/
```

## 视觉设计

- 环境光压得很低，房间内的灯具使用较低基础强度，走廊与房间都由灯板附近的局部亮区主导，远处交给暖黑雾过渡。
- 墙纸增加细竖纹、组间明暗、污渍、水痕和踢脚线分界；地毯增加多尺度颗粒、纤维和深色绒结；吊顶增加整板明暗差、板缝与孔点；灯板增加边框和微棱纹。
- 墙脚、墙顶和屏幕边缘有很轻的压暗，避免画面均匀发灰。
- 所有亮度变化都缓慢、局部、可逆，没有全屏强闪。

## 已知运行环境问题

如果 Windows 的“智能应用控制（Smart App Control）”处于开启状态，它可能阻止未签名的新编译程序。此提示来自系统代码完整性策略，不是程序崩溃。需要在 Windows 安全中心正常放行该构建，或使用受信任的代码签名证书。

## 说明

项目未使用游戏引擎、模型/场景加载库、图像加载库、GUI 库或第三方音频库。图片仅为验收截图，运行时不读取它们；环境声在内存中合成，不包含或读取 WAV/MP3 文件。

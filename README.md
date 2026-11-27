# MicroscopeXYZ 变倍显微镜控制软件

MicroscopeXYZ 是面向 Windows x64 的 C++ 桌面软件，用于工业相机采集、变倍镜头控制、ACT420 XYZ 平台定位，以及显微图像的网格扫描和拼接。界面使用 Qt，图像处理使用 OpenCV。

## 当前进度

### 相机采集与变倍镜头

- 通过 MVS SDK 枚举 USB 或 GigE 工业相机，支持连续采集、实时预览和单次拍摄。曝光时间和增益可在主界面调整。
- 主界面可连接变倍镜头，通过倍率输入框、上下调节按钮和滑块设置目标倍率。倍率输入与滑块同步，倍率换算读取镜头标定配置。

### ACT420 平台定位与寻零

- XYZ 各轴支持正反向连续点动和定步长移动，也可输入三轴绝对坐标或相对位移。可保存当前位置，随后用「返回保存位置」回到该点。
- 单轴寻零可分别选择搜索方向。「XYZ 找原点」按 X → Y → Z 顺序执行。轴状态显示位置反馈、限位、寻零完成及使能状态，运动日志记录控制和反馈事件。
- 「工作零点」页支持输入指定位置或读取当前反馈位置来设置工作坐标原点，也支持清除。扫描起点在扫描面板中单独采集。
- 支持单轴停止和全部停止。软件等待控制器停止反馈，未及时收到确认时按现有逻辑重发减速停止。

### 自动扫描与图像拼接

1. 在当前倍率下完成视野标定，录入实测宽高及平台轴与图块方向的对应关系。
2. 将平台移动到第一张图的位置，采集当前位置作为扫描起点。输入横纵重叠率和网格行列数，软件据此计算步距、扫描终点和覆盖范围，并显示网格预览。
3. 开始扫描后按蛇形顺序逐格定位。软件等待运动反馈，再采集并保存该格原图；扫描面板支持停止任务和打开原图目录。
4. 扫描完成后启动拼接。OpenCV 根据平台坐标估计图块初始位置，再用相邻重叠区域修正对齐。拼接结果可在软件内查看并保存为 PNG 或 TIFF。

### 验证进度

- 本机 Release 构建及 5 项回归测试通过，覆盖通信协议、扫描规划、扫描顺序、图像拼接和工作零点。
- 已恢复 Z 单轴寻零和 XYZ 顺序寻零入口。修复后的 Z 轴到位反馈和完整实物扫描流程仍需现场联调。

## 目录

| 路径 | 内容 |
| --- | --- |
| `Integrated/ui` | 主窗口、运动控制、扫描面板和图像查看 |
| `Integrated/camera`、`Integrated/lens` | 相机 SDK 封装和变倍镜头控制 |
| `Integrated/Motion` | ACT420 接口、轴状态和运动控制 |
| `Integrated/scan` | 网格扫描规划与图像拼接 |
| `Integrated/tests` | 通信、扫描、拼接和工作零点的离线测试 |

## 构建

需要 Windows x64、带 C++ 桌面开发组件的 Visual Studio/MSVC、CMake 3.21+、Qt 6.11（Widgets、SerialPort、Concurrent）和 OpenCV 5.1.0 的 MSVC x64 开发包。

1. 安装相机厂商的 MVS SDK。当前 CMake 使用 `D:/MVS/MVS/Development` 下的头文件和 x64 导入库。如果安装在其他位置，调整 [CMakeLists.txt](Integrated/CMakeLists.txt) 里的对应路径。
2. 从设备厂商取得与控制器匹配的 SDK，将 `VMA300.h`、`VMA300.dll`、`ACT400LIB_x64.dll` 和 `ACT888ConfigLIB.dll` 放在 `Integrated/SDK`。将适用于现场设备的配置放在 `Integrated/Config/Motor/MT4200`。厂商 SDK 与现场运动参数需按设备单独准备。
3. 在支持 MSVC 的 PowerShell 中执行下列命令。将 Qt 和 OpenCV 路径替换为本机实际安装位置。

```powershell
cmake -S Integrated -B Integrated/build/local -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.11.2/msvc2022_64" -DOpenCV_DIR="D:/OpenCV/5.1.0/opencv/build"
cmake --build Integrated/build/local --config Release
ctest --test-dir Integrated/build/local -C Release --output-on-failure
```

拼接测试使用官方 OpenCV 包中的 `sources/samples/data/graf1.png`。Windows 测试构建会将匹配的 Qt 运行库、`qwindows` 和 `qoffscreen` 平台插件部署到测试输出目录。运行主程序需要 MVS 运行库，并需通过 Qt 的 `windeployqt` 将 Qt 运行库部署到主程序目录。

## 操作流程

1. 连接相机、变倍镜头和 ACT420，确认轴方向、速度和行程后使能电机。
2. 按现场设备设置执行机械寻零。按需要设定工作零点。
3. 开始实时采集，调整倍率、曝光、增益和焦点。
4. 进入「自动扫描与拼接」，设置扫描起点，输入当前倍率实测的视野宽高、重叠率和行列数。
5. 计算扫描区域并检查预览和行程，执行扫描，完成后启动拼接并保存结果。

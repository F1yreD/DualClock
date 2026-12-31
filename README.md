# DualClock

在 Windows 11 主任务栏左侧显示北京时间和日期，右侧保留系统原生时钟。无需更改系统时区，也无需安装 Windhawk。

![任务栏左右两端截图拼接，左侧为北京时间，右侧为系统时间](docs/preview.png)

## 下载与使用

1. 从 [预编译文件](bin/DualClock.exe) 页面点击 **Download raw file** 下载 DualClock.exe，放到准备长期保留的文件夹。
2. 双击运行。时钟会在主任务栏左侧寻找空位，显示北京当地的时间和日期。
3. 右键北京时钟或点击托盘图标打开菜单。按 Esc 关闭菜单，选择「退出北京时钟」结束进程。

「显示日期」会记住上次选择。「登录时启动」默认关闭，启用后记录当前 EXE 路径。移动文件前请取消勾选，移动后再重新开启。卸载前关闭登录启动并退出，然后删除 EXE。

## 工作方式

- 使用 Windows 时区规则将 UTC 转为北京时间，每分钟刷新。托盘提示同时显示美西时间和北京时间。
- 使用独立 Win32 窗口和 UI Automation 定位任务栏空位。程序在后台运行，不注入 Explorer。
- 主任务栏布局改变后可通过「重新定位」刷新。仅支持桌面主任务栏，不显示在 Windows 锁屏上。
- 日期偏好保存在当前用户注册表的 Software\PacificBeijingClock 下。登录启动使用当前用户的 Run 启动项。

## 编译

构建环境为 Windows 11 x64、MSYS2 UCRT64 和 GCC 16.2。确保 PowerShell 能找到 g++，在仓库根目录执行以下命令。

~~~powershell
g++ -std=c++17 -O2 -static -s -mwindows DualClock.cpp -o DualClock.exe -lole32 -loleaut32 -lgdi32 -lshell32 -ladvapi32 -luuid -ldwmapi
~~~

## 自测

在任务栏可见的桌面运行。程序会短暂显示测试窗口，检查时区换算、定位失败恢复、显示器边界、窗口层级和鼠标命中。退出码为 0 表示通过。

~~~powershell
$p = Start-Process .\DualClock.exe -ArgumentList '--check' -Wait -PassThru -RedirectStandardOutput .\check.log
Get-Content .\check.log
$p.ExitCode
~~~

## 许可证

本项目采用 [MIT 许可证](LICENSE)。


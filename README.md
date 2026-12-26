# 玩 Android · C++ 桌面客户端

使用 C++17、Qt 6 Widgets 和 CMake 实现。文章、知识体系和项目来自 [玩 Android 开放 API](https://www.wanandroid.com/blog/show/2)。

- 首页提供推荐入口和最新文章。
- 知识体系、开源项目和导航支持分类浏览。
- 搜索支持热门关键词和分页。
- 「我的」提供登录、注册、退出、收藏和个人分享列表。关闭应用后需重新登录。
- 支持刷新、失败重试和在系统浏览器打开原文。网络请求使用 Qt 异步接口。

## Windows 构建

安装 Qt 6.5 或更高版本、CMake、Ninja 和与 Qt 套件匹配的编译器。在配置好这些工具的终端运行以下命令。示例使用 Qt 6.8.3 的 MinGW 套件，按安装位置调整路径。

```powershell
$qt = 'C:\Qt\6.8.3\mingw_64'
cmake -S . -B build -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
cmake --build build
$env:Path = "$qt\bin;$env:Path"
.\build\WanAndroid.exe
```

## 复制到其他 Windows 电脑运行

```powershell
New-Item -ItemType Directory -Force dist | Out-Null
Copy-Item .\build\WanAndroid.exe .\dist\WanAndroid.exe
& "$qt\bin\windeployqt.exe" --release --compiler-runtime .\dist\WanAndroid.exe
```

分享完整的 `dist` 目录。接收方解压后双击其中的 `WanAndroid.exe`。


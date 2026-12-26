# 玩 Android · C++ 桌面客户端

使用 C++17、Qt 6 Widgets 和 CMake 实现。文章、知识体系和项目来自 [玩 Android 开放 API](https://www.wanandroid.com/blog/show/2)。

- 首页提供推荐入口和最新文章。
- 知识体系、开源项目和导航支持分类浏览。
- 搜索支持热门关键词和分页。
- 「我的」提供登录、注册、退出、收藏和个人分享列表。关闭应用后需重新登录。
- 支持刷新、失败重试，Windows 版可选择在应用内或系统浏览器中打开原文。网络请求使用 Qt 异步接口。

单击卡片展开预览，按 Esc 收起。预览提供来源、接口返回的简介和当前列表内的同类文章。双击文章或点击外链箭头打开原文。点击书签图标可收藏文章。Ctrl+K 聚焦搜索框，Ctrl+D 收藏或取消收藏当前文章。

推荐区支持自动轮播与左右箭头切换，鼠标悬停时暂停。使用刷新旁的网格和列表按钮切换浏览方式。

界面使用[本地主题封面与插画](ARTWORK.md)，资源由 Qt 编译进程序。图标来自 Lucide，许可见 [LUCIDE-LICENSE.txt](LUCIDE-LICENSE.txt)。

## 界面预览

### 首页

![推荐轮播与文章卡片](docs/home.png)

### 文章预览

![文章预览与同类文章](docs/preview.png)

截图展示深色主题，当前 Windows 版还可在左侧选择原文打开方式。

## 在应用内阅读网页

在 Windows 客户端左侧「我的」上方，将「系统浏览器打开」切换为「应用内打开」。程序会记住这个选择，推荐图、文章原文和网站导航都会使用它。初次使用时默认打开系统浏览器。

单击文章卡片后，预览底部同时提供两种打开方式。主按钮使用默认方式，另一个按钮只对本次生效。阅读时可后退、前进、刷新，或将当前网址交给系统浏览器。点击「返回应用」回到原来浏览的位置。

内嵌网页使用独立的浏览器数据目录，登录状态与客户端及系统浏览器分开。需要 [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)。如果启动失败，仍可点击右上角「系统浏览器打开」。

## Windows 构建

Windows 版使用 x64 工具链。首次配置会从 NuGet 下载并校验 Microsoft.Web.WebView2 1.0.2903.40。离线构建时，在配置命令末尾加上 `-DWEBVIEW2_SDK=C:/sdk/webview2`，路径指向已解压的 NuGet 包根目录。

安装 Qt 6.5 或更高版本、CMake 和与 Qt 套件匹配的编译器。在配置好这些工具的终端运行以下命令。示例使用 Qt 6.8.3 的 MinGW 套件，按安装位置调整路径。

```powershell
$qt = 'C:\Qt\6.8.3\mingw_64'
cmake -S . -B build -G "MinGW Makefiles" "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release
cmake --build build
$env:Path = "$qt\bin;$env:Path"
.\build\WanAndroid.exe
```

## 复制到其他 Windows 电脑运行

```powershell
New-Item -ItemType Directory -Force dist | Out-Null
Copy-Item .\build\WanAndroid.exe .\dist\WanAndroid.exe
Copy-Item .\build\WebView2Loader.dll, .\build\WebView2-LICENSE.txt, .\build\WebView2-NOTICE.txt .\dist\
& "$qt\bin\windeployqt.exe" --release --compiler-runtime .\dist\WanAndroid.exe
```

分享完整的 `dist` 目录。接收方解压后双击其中的 `WanAndroid.exe`。

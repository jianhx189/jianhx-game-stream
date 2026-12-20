# MiniStream 官网

静态 HTML、CSS 与原生 JavaScript。主站为 [ministream.jianhx.com](https://ministream.jianhx.com/)，同步站点为 [GitHub Pages](https://jianhx189.github.io/jianhx-game-stream/)。

## 页面与交互

- `index.html` 和 `en.html` 提供中英文首页。开屏每个标签页播放一次。滚动、按键或点击会跳过开屏。暂停按钮会记住选择，并遵循系统减少动态效果设置。
- 设备连接与串流菜单演示支持点击、左右滑动和方向键。放大图支持左右切换、切换原尺寸和 Esc 关闭。
- `tutorial.html` 和 `changelog.html` 保留安装、联网、排障、验证边界和历史版本。
- `connect.html` 和 `connect.js` 独立接收私有邀请，不加载宣传页代码。
- `release.json` 与 `updates.json` 由版本发布流程维护。请同步更新正式版标签、安装包直链、大小与 SHA-256。首页拒绝不匹配的清单，保留本版静态下载链接。主站使用同源下载路径，镜像链接指向 GitHub Releases。

## 素材口径

云海、手柄和赛车为原创生成插画。文件 `ms-237-*.png` 来自 2.3.7 的隔离 UI 测试，指标与设备名为样本。`test-core.png` 和 `test-routes.png` 是 2026-12-20 在 Windows x64 上运行 CTest 与双栈回环测试的日志摘录，已去除本地路径和无关行。回环测试不反映公网或游戏实测表现。

## 构建和检查

运行 `node web/scripts/build-static.cjs` 将允许清单里的页面、资源及发布元数据构建到 `web/dist`。不要把日志、连接配置、凭据、开发脚本或安装包放入静态目录。发布前用 `node --check web/script.js` 检查语法，验证中英文页面、桌面和手机布局、减少动态效果、键盘导航、图片灯箱、邀请交接以及下载和校验值。

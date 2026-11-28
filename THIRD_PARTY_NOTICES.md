# 第三方与资源说明

本仓库包含以下第三方组件与素材，版权归各自作者所有：

## 代码 / 库

| 组件 | 许可 | 说明 |
|---|---|---|
| Dear ImGui | MIT | `jni/include/ImGui/`、`jni/src/ImGui/` |
| Android_imgui_Vulkan / ANativeWindowCreator | Non-Commercial（见根目录 LICENSE） | 本项目的 Vulkan + 图层基础框架 |
| libcurl | curl License | `jni/third_party/libcurl.a` |
| OpenSSL (libcrypto/libssl) | Apache-2.0 | `jni/third_party/libcrypto.a`、`libssl.a` |
| stb_image / stb_truetype | MIT / Public Domain | `jni/include/ImGui/stb_*.h` |

## 素材 / Assets

| 文件 | 说明 |
|---|---|
| `jni/include/素材/heiti.ttf` | 内置字体，请确认其授权后再商用/再分发 |
| `jni/include/素材/congyv.gif` | 内置动画素材 |
| `jni/include/素材/picture.jpg` | 内置图片素材 |

这些素材由项目作者提供；如涉及第三方版权，请联系作者处理。商业使用需获得全部权利人的书面许可。

## 许可结论

- 本仓库**不是** MIT/OSI 开源许可，而是「源码公开 + 非商业使用」。
- 禁止将本项目或其衍生作品用于商业目的。
- 二次分发必须保留根目录 `LICENSE` 与本文件。

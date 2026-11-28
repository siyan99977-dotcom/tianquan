# 神羽 · 天权 / Shenyu Tianquan

**Android 轻量化灵动岛（Root 原生 ELF + Vulkan + Dear ImGui）**
**A lightweight Dynamic Island for rooted Android (native ELF + Vulkan + Dear ImGui)**

- 作者 / Author：肆厌
- 系列索引 / Series index：[siyan99977-dotcom/shenyu](https://github.com/siyan99977-dotcom/shenyu)
- 本仓库 / Repository：[siyan99977-dotcom/tianquan](https://github.com/siyan99977-dotcom/tianquan)
- 当前版本 / Version：**1.1.9**
- 许可 / License：源码公开，**非商业许可**（见 [LICENSE](LICENSE) 与 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)）
- 联系 / Contact：**QQ 3782073674**

> 注意：本仓库是源码公开（source-available），不是 OSI 定义的开源许可；禁止商业使用，二次分发请保留 LICENSE。

---

## 这个包是什么

一个 **root 原生 ELF 程序**的完整可读源码。它不是 APK，没有 Gradle，没有 package name。
它自己向 SurfaceFlinger 申请一个图层，用 Vulkan + Dear ImGui 画出灵动岛，并直接读 `/dev/input` 接收触摸。

---

## 目录结构

```
神羽_源码_v1.1.9/
├── jni/                     源码与构建脚本
│   ├── Android.mk           ndk-build 入口
│   ├── Application.mk       ABI / STL 配置
│   ├── include/
│   │   ├── Android_draw/    各功能模块头文件
│   │   ├── ImGui/           ImGui + ANativeWindowCreator.h（图层创建的核心）
│   │   ├── Vulkan/          渲染后端封装
│   │   └── 素材/            字体、GIF、头像（编译进二进制）
│   ├── src/
│   │   ├── main.cpp         入口 + 调试命令
│   │   ├── Android_draw/
│   │   │   └── draw_Gui.cpp ★ 全部 UI 绘制（改界面只改这个文件）
│   │   ├── hx_*.cpp         14 个功能模块
│   │   ├── ImGui/ Vulkan/   第三方后端
│   │   └── third_party/     libcurl / openssl 静态库
│   └── ...
├── tools/                   Java 辅助程序（手电筒、背景模糊）
│   ├── TorchMain.java       → torch.dex
│   ├── BlurWindow.java      → blur.dex
│   └── build*/              已编译的 dex
├── module/                  root 模块（Magisk / KernelSU / APatch）
│   ├── module.prop
│   ├── customize.sh
│   ├── service.sh
│   ├── action.sh            管理器动作按钮 → 打开 Web 控制台
│   └── files/               运行时文件（不含编译产物 shenyu_elf）
├── docs/
│   ├── 开发报告.md          技术选型、版本演进、性能数据
│   ├── 开发交接报告.md       构建、部署、调试、38 条踩坑
│   └── 使用说明.md          安装与使用
├── legacy/                  历史遗留，与当前功能无关
│   ├── server/              早期云端卡密网关（已废弃，改为本地校验）
│   └── 0*.md                接手源码包时附带的过时文档
├── LICENSE
└── CMakeLists.txt
```

**未包含**：`obj/`（构建中间产物 39 MB）、`libs/`（编译输出）、`module/files/shenyu_elf`（编译产物）。
这些都能从源码重新生成。

---

## 怎么编译

需要 NDK r27c（r25+ 应该都行）。

```powershell
cd 神羽_源码_v1.1.9
D:\android\ndk\r27c\android-ndk-r27c\ndk-build.cmd `
  NDK_PROJECT_PATH=. `
  APP_BUILD_SCRIPT=./jni/Android.mk `
  NDK_APPLICATION_MK=./jni/Application.mk `
  APP_ABI=arm64-v8a `
  APP_PLATFORM=android-29
```

产物：`libs/arm64-v8a/hx_island`

### 编译 Java 辅助程序

```powershell
$jar = "<SDK>/platforms/android-34/android.jar"
$d8  = "<build-tools>/lib/d8.jar"

# 手电筒
javac -source 8 -target 8 -bootclasspath $jar -d out\classes tools\TorchMain.java
java -cp $d8 com.android.tools.r8.D8 --min-api 29 --output out out\classes\TorchMain.class

# 背景模糊（注意：必须把内部类一起传给 d8，否则运行时报 NoClassDefFoundError）
javac -source 8 -target 8 -bootclasspath $jar -d out2\classes tools\BlurWindow.java
java -cp $d8 com.android.tools.r8.D8 --min-api 31 --output out2 `
  out2\classes\BlurWindow.class out2\classes\BlurWindow`$Applier.class out2\classes\BlurWindow`$Ticker.class
```

---

## 怎么打包成模块

```powershell
Copy-Item libs\arm64-v8a\hx_island module\files\shenyu_elf -Force
# 然后按 docs\开发交接报告.md 第 8 章的脚本打包成 zip
```

刷入：

```bash
adb push 神羽_vX.Y.Z.zip /data/local/tmp/
adb shell su -c "/data/adb/ap/bin/apd module install /data/local/tmp/shenyu.zip"
adb reboot
```

---

## 从哪开始读

| 想知道 | 看哪里 |
|---|---|
| 整体怎么跑起来的 | `jni/src/main.cpp` 的 main 函数 |
| 界面怎么画的 | `jni/src/Android_draw/draw_Gui.cpp` |
| 图层怎么创建的 | `jni/include/ImGui/ANativeWindowCreator.h` |
| 为什么不能用普通悬浮窗 | `docs/开发报告.md` 第 2 章 D1 |
| 有哪些坑 | `docs/开发交接报告.md` 第 12 / 16 / 17 章 |
| 后续怎么做 AI Agent | `docs/开发报告.md` 9.3 |

---

## 注意事项

1. **必须 root**。创建系统图层、读输入设备都需要 root 权限。
2. **触摸测试别用 `adb input tap`**。程序读的是 `/dev/input`，注入事件到不了。要么用手按，要么 `sendevent`。
3. **改完版本号必须重新编译**。版本号编译进二进制，忘了重编会显示旧版本。
4. **`blur` 和 `guard` 两个实验开关默认关闭**。`guard` 曾导致整机输入锁死，原因见开发报告第 6 章。
5. **卡密**是本地校验，程序里是异或混淆的，不在模块里预置，首次运行需手动输入。

---

## 许可

见 `LICENSE`。
源码包基于购买的商业源码改造，请遵守原授权条款。

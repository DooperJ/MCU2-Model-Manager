# 停车天气 · 桌面接收示例

本目录在电脑上验证管理器写出的文件能否驱动 Godot 3.2.2 天气场景。默认场景使用一块背景和一组雨雪网格，独立于任何车辆模型。接收器只读本地目录，不联网，不接收车辆信号，也不向车机部署。安装管理器不会自动让原厂停车画面加载本示例。原厂场景能否加载、状态能否联动及 MCU2 性能仍需独立验证。

## 运行

在仓库根目录使用 Python 3.9+ 和带图形功能的桌面版 Godot 3.2.2。请将命令中的路径换成本机可执行文件路径。无窗口自测仍需可用的图形上下文。

```sh
GODOT=/path/to/godot
python3 -IB preview/bridge.py --godot "$GODOT" --test
```

自测在临时目录创建输入并以 GLES2、960×600 实际绘制，检查天气切换、像素回读、过期和异常输入、原背景恢复。通过时打印 `RECEIVER_OK`。下例可在电脑上预览模拟停车时的雨景，按 Esc 退出。

```sh
DATA=$(mktemp -d)
printf '%s\n' '{"mode":"rain","particles":true}' > "$DATA/parking-weather.json"
python3 -IB preview/bridge.py --godot "$GODOT" --data "$DATA" --simulate-park
```

仅对独立样例目录使用 `--simulate-park`。该参数每秒在私有临时目录生成一次模拟心跳，不能与 `--run-dir` 合用。如果数据目录已有或随后出现状态文件，模拟会退出。测试真实的本地文件交接时，请让本地测试程序独立生成心跳并去掉模拟参数。

```sh
python3 -IB preview/bridge.py --godot "$GODOT" --data /path/to/data --run-dir /path/to/run
```

## 文件约定

| 文件 | 必填字段 | 有效条件 |
| --- | --- | --- |
| `--run-dir/parking-state.json` | `parked` 布尔，`at` 时间戳 | 仅接受 true，最多 5 秒 |
| `--data/parking-weather.json` | `mode` 字符串，`particles` 布尔 | off、auto、sun、rain、snow |
| `--data/parking-current.json` | `kind` 字符串，`is_day` 布尔，`observed_at` 时间戳，`source` 字符串 | 仅 auto 读取，最多 1800 秒。kind 接受 sun、rain、snow、cloud，off 关闭。source 接受 open-meteo 或离线测试值 fixture |

省略 `--run-dir` 时从 `--data` 读心跳，默认没有停车授权。时间戳为 Unix 整秒，拒绝未来时间。每个文件仅含表中字段，最大 1024 字节。建议写入方用临时文件原子替换。每帧检查过期，文件变化约每 200 毫秒检查一次。缺失、无效或过期的必需文件、非停车状态、关闭模式都会停用天气层。手动模式不依赖联网天气。在线天气数据由管理器获取，来源为 [Open-Meteo](https://open-meteo.com/)。

自有桌面场景可将 `parking_input.gd` 放到项目根目录，通过 `--manager-data` 和 `--manager-run` 传入两个本地目录。初始化时执行 `var receiver = preload("res://parking_input.gd").new()`。每帧调用 `receiver.current()`，根据返回的 `kind`、`particles` 和 `night` 更新材质。收到 off 时应立即移除天气效果，恢复宿主原背景。

## 可选的完整桌面场景

如已有可信的 weather-studio 工程，可运行以下命令。该模式会执行本地工程的 Python 和 Godot 代码。请仅使用自己审查过的工程。

```sh
STUDIO=/path/to/weather-studio
python3 -IB preview/bridge.py --studio "$STUDIO" --test
python3 -IB preview/bridge.py --studio "$STUDIO" --data /path/to/data --run-dir /path/to/run
```

本地工程需提供 `tools/launch.py` 的 `schedule`、`SUZHOU`、`write_state`，以及 `Mission-Weather/project` 下的 `demo.gd` 和 `Weather/controller.gd` 等资源。引擎默认使用 `Mission-Weather/bin/godot322-gl`，可用 `--godot` 指定。启动器在临时副本中替换天气输入，保留本地小尺寸日月、月相、车漆与车门动画。默认苏州，按 N 切换昼夜，左右方括号预览相邻日期，C 恢复本地天象，D 与 L 分别测试车门和灯光。仓库不包含该工程、车辆模型或引擎。

## 无模型版的日月预览

把示例输入的 `mode` 改为 `sun` 即可查看。手动晴天按苏州经纬度和电脑时钟近似判断昼夜，自动晴天采用天气文件的 `is_day`。夜间按平均朔望月估算月相，白天显示小尺寸太阳。按 N 切换昼夜，左右方括号预览相邻日期的月相，C 恢复当前时间。日月位置固定，圆缺近似，仅作观赏。无需定位、联网或外部贴图。

## 直接联调 C++ 服务

运行下列命令需要 C++17 编译器、Python 3.9+ 和桌面版 Godot 3.2.2。命令只编译停车服务、天气解析、文件与 JSON 辅助函数。所有数据写入独立临时目录，退出时清理。程序用本地模拟状态替代车辆输入，用预设降雪响应替代 HTTPS，自动模式不会联网。

```sh
python3 -IB preview/bench.py --test
python3 -IB preview/bench.py --godot /path/to/godot
```

启动后默认为模拟驻车下雨。在终端键入命令再按回车。5、6、7 选择晴、雨、雪，8 模拟自动降雪，9 关闭。p 切换驻车确认，i 开关粒子，q 退出。窗口内按 Esc 也可退出。

如已备好兼容的本地工程，可以运行 `python3 -IB preview/bench.py --studio "$STUDIO"`。这会在临时副本使用 `finish/` 中的高档车漆、玻璃、阴影及背景。清漆反射根据世界空间反射向量计算，挡风玻璃单独压低高光。雨雪位于车后，湿地倒影按近似车身尺寸和轮轴位置计算，开门时不会产生真实镜像。

这些示例材质要求原有高档材质绑定的五层照明图集、织纹、接触阴影及月球亮度贴图。车身网格必须在 UV 中存储金属度和粗糙度，在顶点色中存储基色与遮蔽。不能套用到任意模型。直接使用 bridge.py 时，只有加 `--finish` 才会替换材质。使用支持 `--detail` 的本地工程时可额外传入该参数，在桌面以 1920×1200 绘制后缩为 960×600。它会增加约四倍的 3D 像素工作量，不能据此判断车机性能。

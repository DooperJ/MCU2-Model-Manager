# 停车天气实验

这一版在管理器设置页增加天气模式、雨雪开关和数据状态。在电脑上可通过[桌面接收示例](../preview/README.md)验证实时画面。未确认原车提供可用的停车背景接口，管理器不会往原车画面中绘图。安装原版或这个分支都无法直接改变原厂黑白背景。测试无需车辆连接或管理员权限。

## 数据流

1. 设置默认关闭。选择手动天气时全程离线。首次切到自动时确认使用 Open-Meteo，退出自动再进入会再次询问。复制来的偏好文件不能单独开启联网。
2. 后台复用上游只读的 `Car::gear()`。仅在返回 `Gear::Park` 时发布运行目录中的 `parking-state.json`。读取之间间隔 1.5 秒，查询本身的超时为 2 秒。关闭、读到非 P 或未知时撤销心跳并通知下载线程取消请求。服务退出时移除心跳。未捕获进程退出由读端按时间过期处理。
3. 天气线程独立运行，慢请求不会阻止挡位检查。只有自动模式且已确认驻车才尝试查询。固定使用苏州 31.30°N、120.58°E，无 GPS、VIN 或其他车辆字段。每次尝试至少间隔 900 秒，跨启动保留。无效响应、网络失败、时间异常或数据超龄时关闭自动显示。详情见[数据源、授权和限频](../tests/weather_feed/README.md)。
4. 桌面接收器只读本地文件，拒绝超过 5 秒的心跳和超过 30 分钟的天气样本。输入最多每 200 毫秒轮询一次，过期另按帧检查。所有时间均为 Unix 秒。心跳不是实时安全信号，采样、文件更新和显示均有延迟，不能参与车辆控制或警告逻辑。

| 所在目录 | 文件 | 用途 |
|---|---|---|
| 应用数据目录 | parking-weather.json | 模式和粒子偏好 |
| 应用数据目录 | parking-online-consent | 自动模式的服务商与城市确认版本 |
| 应用数据目录 | parking-weather-attempt | 上次查询时间 |
| 应用数据目录 | parking-current.json | 归一化天气观测 |
| 运行目录 | parking-state.json | 仅在已确认驻车时写入临时心跳 |

请为每个实例单独提供私有数据和运行目录，运行目录使用内存文件系统。所有接收器均须在文件缺失或无效时退回原底色。关闭后不再轮询挡位或获取天气，旧天气缓存不再参与显示，仍保留查询时间以防短时间重复联网。偏好保存和心跳使用文件原子替换。慢存储上的同步写入延时仍需评测。

## 验证

在仓库根目录执行，测试使用临时文件、模拟状态和预设响应。可选的线程检测需要编译器支持 ThreadSanitizer。

```sh
python3 -IB tests/weather_preferences/run.py
python3 -IB tests/weather_feed/verify.py
python3 -IB tests/weather_service/run.py
python3 -IB tests/weather_service/run.py --tsan
python3 -IB preview/bench.py --test
python3 -IB preview/bridge.py --godot /path/to/godot --test
```

如需向 [Open-Meteo](https://open-meteo.com/en/docs) 发送一次固定苏州坐标，可手动执行 `python3 -IB tests/weather_feed/verify.py --live-suzhou`。天气数据按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 映射到显示场景，免费服务仅供非商业使用。

本次验证覆盖 macOS 原生模块测试、模拟挡位切换、桌面 GLES2 绘制和像素回读，以及 Linux x86-64 目标文件编译。未做完整车机链接、原厂背景接入或 Atom 台架测试。上游旧版设备的测试结论不能沿用到这次改动。后续应先在独立台架验证系统库与证书、渲染宿主和状态契约、退出与休眠恢复、帧时间分布、温度及内存，确认没有遮挡原有状态和警告后再评估集成。

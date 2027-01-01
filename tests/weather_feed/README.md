# 苏州天气适配器

在项目根目录运行离线检查。需要 Python 3 和支持 C++17 的编译器。测试在临时目录编译 `src/weather_feed.cpp` 及上游 `src/util.cpp` 的实际 JSON 和文件读写代码，替换 Linux 子进程执行函数以注入测试响应。不会启动管理器、连接车辆或访问网络。

```sh
python3 -IB tests/weather_feed/verify.py
```

测试覆盖 WMO 天气码、错误数据、超时、证书错误、重定向、缓存过期、时钟回退、重启限频及取消。加上 `--live-suzhou` 会在本机使用上述 C++ 代码生成的 curl 参数，向 Open-Meteo 发送一次固定苏州坐标的 HTTPS 请求，再由 C++ 解析。该选项只供手动联调，请勿纳入自动化循环。测试机的成功结果不能证明目标系统具备相同的证书库、curl 版本或网络条件。

## 数据和行为

- 输入仅为苏州市中心的固定坐标 31.30°N、120.58°E。天气来自 [Open-Meteo](https://open-meteo.com/) 的[当前模型预报](https://open-meteo.com/en/docs)，按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 将 WMO 码映射为场景，强雷暴和冰雹均显示雨。该值可能与车外环境不同。
- 免费端点仅供非商业用途。请求会暴露网络出口地址和固定查询坐标，服务商可能将含坐标的日志保留 90 天。详见[服务条款](https://open-meteo.com/en/terms)。
- 仅在明确选择自动天气后才允许请求。每个数据目录仅由一个后台工作线程写入。`parking-weather-attempt` 在请求前记录尝试时刻，失败、关停或重启仍保留 900 秒的最短间隔。时钟回退或记录异常时先等待一个完整间隔。
- 使用 [curl 默认的 TLS 验证](https://curl.se/docs/sslcerts.html)，只接受 HTTPS 200，不跟随跳转。连接和请求超时分别为 4 和 8 秒，进程上限 9 秒，响应正文上限 64 KiB。禁用天气时不发请求。
- `parking-current.json` 只含 `kind`（sun、cloud、rain、snow 或 off）、`is_day`（布尔值）、`observed_at`（模型时间，UTC Unix 秒）和 `source`（open-meteo）。请求失败时写入 off。读取方需自行拒绝缺失、损坏、未来或超过 1800 秒的记录，即使写入进程已退出。

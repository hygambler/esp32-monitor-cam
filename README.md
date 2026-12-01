# ESP32-S3 家用远程快照相机

这是一份 Arduino 参考固件。手机将拍照请求留在 EMQX，ESP32-S3-CAM 按定时器醒来后连接 Wi-Fi，读取请求、拍一张 JPEG、上传，再进入深睡。手机随时可以取回最近成功发布的照片，也可以给板子加一个实体唤醒按钮。当前设计用于静态照片。实际板型、电流、成像和续航需要在实物上验证。

## 硬件与引脚

准备带 PSRAM 和 DVP 摄像头接口的 ESP32-S3 摄像头开发板、商家确认配套的镜头以及 USB 供电。原型默认拍 800×600 JPEG，OV2640 足够看房间整体。原配 OV3660 或 OV5640 也可用同一初始分辨率测试。板子具体型号决定接口针序和软件引脚。

**配置前先确认板型。** 将 `SnapshotCam/board_config.example.h` 复制为同目录的 `board_config.h`。模板给出的是乐鑫 **ESP32-S3-EYE** 的接线。其他“S3-CAM”板请用卖家示例或原理图改好 D0–D7、XCLK、PCLK、VSYNC、HREF、SCCB、PWDN 和 RESET。板载 PSRAM 类型同样以实际板卡资料为准。[官方摄像头示例引脚表](https://github.com/espressif/arduino-esp32/blob/3.3.7/libraries/ESP32/examples/Camera/CameraWebServer/camera_pins.h) · [乐鑫摄像头驱动](https://github.com/espressif/esp32-camera)

## 配置和烧录

1. 在 Arduino IDE 安装 **esp32 by Espressif Systems 3.3.7** 和 **PubSubClient 2.8**。摄像头驱动随 ESP32 开发板包提供。选对应板型，启用板卡对应的 PSRAM 模式。
2. 复制 `SnapshotCam/secrets.example.h` 为同目录下的 `secrets.h`。填写 2.4 GHz Wi-Fi 和 EMQX 的 MQTT 客户端账号、密码、域名，以及部署概览中下载的完整 CA 证书。设备通过 TLS 端口 `8883` 连接。
3. 在私有 EMQX 部署启用保留消息，将保留消息和报文大小限制设为至少 64 KiB。配置主题权限如下。家庭照片会以二进制保留消息的形式存放在云端。

| 主题 | 相机权限 | 手机权限 | 内容 |
| --- | --- | --- | --- |
| `home/camera/request` | 订阅、发布 | 发布 | 保留文本 `SNAP`，相机发图后清除 |
| `home/camera/latest` | 发布 | 订阅 | 最近一张 JPEG，保留、二进制 |

4. 初次测试将 `POLL_SECONDS` 设为 30，打开 `SnapshotCam/SnapshotCam.ino`，选串口并上传。串口波特率为 115200。正常使用默认每 300 秒检查一次。每次唤醒都会尝试联网，联网失败后会重新休眠。

## 手机发起拍照

1. 用支持 MQTT 和二进制图片预览的客户端连接同一部署，例如 iPhone 上的 [MQTTAnalyzer](https://apps.apple.com/cn/app/mqttanalyzer/id1493015317)。选择 MQTT over TLS、端口 `8883`，使用手机的客户端 ID 和账号。有需要时导入部署提供的 CA。
2. 订阅 `home/camera/latest`。要拍新照片，在 `home/camera/request` 发布纯文本 **SNAP**（大写、无引号和换行），**开启 Retain**。可在支持快捷按钮的客户端把这条发布动作保存为“拍照”。
3. 相机会在下一次醒来时处理请求。首次测试请等待一个轮询周期加联网时间。串口应出现 `JPEG sent`，手机应收到新 JPEG。之后即使相机正在睡眠，也可以重新订阅查看上一张。可先对着两种不同物体各拍一次，确认收到的是新照片。

## 功耗与使用边界

- 深睡时 Wi-Fi 关闭，手机发来的请求会等到下次轮询。每个请求主题只保留一个待办，多次点击可能合成一次。请先用 USB 供电测试，再测量包含稳压器、指示灯和镜头的整板电流估算电池续航。[乐鑫睡眠模式](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/sleep_modes.html)
- 可选实体按钮：在板型配置中将 `BUTTON_GPIO` 从 `-1` 改为板上引出且空闲的深睡唤醒 RTC GPIO。用 10 kΩ 外部上拉到 3.3 V，轻触按钮接该脚和 GND。避开镜头、启动配置和板载外设所用的引脚。按一下即唤醒，成功联网后拍照。如果按钮持续按住，固件会暂缓启用按键唤醒，直到下一次定时醒来检测到松开。
- 照片用 QoS 0 发送。网络中断时可能漏发或重复执行，手机收到新图才算远程验证成功。每张图限制在 60 KiB，超限时降低分辨率或增大 `jpeg_quality` 的数值。主题保存最新一张；要按日期回看多张照片，可另接专门的图片存储。

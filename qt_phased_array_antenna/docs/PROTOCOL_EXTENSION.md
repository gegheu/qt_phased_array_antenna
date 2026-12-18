# 切换、添加和替换业务协议

## 切换已安装的协议

**主控统一选择协议版本并汇总读数，八个分系统分别选择通信接口。**

1. 在 **主控 → 全系统协议版本** 选择一次。标准协议使用 7E 帧，自定义协议使用 EB90 下行和 AA55 上行。选择“未启用”时仍可使用原有功能。
2. 到各分系统顶部的 **通信接口** 栏，按下表选择接口并设置参数。一个页面同一时间使用一个接口，各页可自由组合。关闭本页接口即可切换，其他页的收发、半帧缓存和待应答请求不受影响。
3. 更换全系统协议版本前，关闭涉及的已打开接口，取消正在建立的连接。程序会列出仍在使用的端口。所有协议实例准备成功后统一切换，失败时保留原版本和原配置。重启后需手动打开接口。

| 接口 | 配置与状态 |
| --- | --- |
| 串口 | 选择本页的 COM 号及通信参数，点击“打开串口”。不同页面同时连接时使用不同的 COM 口。 |
| 以太网 TCP | 上位机作为客户端，设置下位机 IP 或主机名和端口，点击“连接”。连接中可以取消。 |
| 以太网 UDP | 设置目标 IP 和端口、本地 IP 和端口，点击“打开网口”。本地端口填 0 可自动分配，打开后显示实际端口。“已绑定”表示本机端口已打开，不能据此判断对端在线。 |

UDP 配置了目标时仅接收该地址和端口发来的数据。目标地址留空且目标端口填 0 时仅接收，无法发送查询、操作和确认帧。

低轨页“浏览”加载本地星历，点“实时”显示最新的下位机数据。查看文件时，当前接口仍可收发。高轨页直接显示收到的计算结果。上下变频页的“变频指令”使用当前接口，保留串口和网口各自的日志、字节计数及网口手动发送。

### 配置与旧版本兼容

工作目录中的 `config.ini` 会在确认设置后更新。下面的示例启用标准协议，低轨使用 TCP，电源使用 UDP，其他页面默认使用串口。示例中的本机回环地址仅用于测试。

```ini
[UiProtocol]
Protocol=standard
Ports\LEO=LEO_TCP
Ports\Power=Power_UDP

[Network_LEO_TCP]
Host=127.0.0.1
Port=9001

[Network_Power_UDP]
Host=127.0.0.1
Port=9002
LocalAddress=127.0.0.1
LocalPort=9003
```

- 新配置只保留一个协议 ID。`Protocol` 为空时停用业务协议。旧配置仍可读取 `Shell`，旧 `DeviceId` 不再把所有页面指向同一串口。从旧版 VfPort 或 DeviceId 读取的 VF_TCP、VF_UDP 仅用于上下变频页。旧的 `RemoteLeo` 和 `RemoteHighOrbitCalculated` 已停用，下一次保存协议设置时移除旧键。
- 各页 TCP 和 UDP 参数按接口独立保存在 `[Network_接口标识]` 分组。不能通过配置借用其他页面的网口。
- 各页串口参数分别存放在 `Serial_实例名` 分组，例如 `[Serial_LEO_PORT]`、`[Serial_POWER_PORT]`。设置框里的波特率候选列表可以共享，各页实际使用的波特率独立保存。
- 协议 ID 无效时主控页会提示重新选择。写入配置失败时程序会提示本次设置仅在当前进程生效。
- 旧 `[TerminalModem]` 有独立字段表。当同一连接启用了业务协议时优先使用业务协议，停用后恢复原有终端绑定。

## 增加一种报文格式

[LineProtocol.h](../src/protocol/template/LineProtocol.h) 是由自动化测试实际使用的最小示例。它只实现接收机上报周期的查询、设置和回读，正式程序不注册这个示例。

1. 将模板复制到 `src/protocol/ProtocolV2.h`，把类名改为 `ProtocolV2`，根据实际协议实现下表中的接口。每次创建时传入 `QObject* parent`。模板已继承公共信号，无须重复声明。
2. 在 [ProtocolFactory.cpp](../src/protocol/ProtocolFactory.cpp) 的文件顶部包含新头文件，在文件末尾的匿名命名空间中和 `standard`、`custom` 并列注册。

```cpp
#include "ProtocolV2.h"  // 放在文件顶部

// 以下注册语句放在现有注册项旁
const bool protocolV2 = ProtocolFactory::registerProtocol<ProtocolV2>(
    QStringLiteral("v2"), QStringLiteral("设备协议 V2"));
```

3. 如果拆出 `.cpp` 文件，把它加入 Visual Studio 工程。若子类新增 `Q_OBJECT`，把对应头文件设为 Qt MOC 输入。测试工程会扫描 `src/protocol` 顶层的 `.cpp` 和 `.h`。
4. 重新编译并验证。新协议会出现在主控页的统一版本下拉列表中，也可在配置中使用 `Protocol=v2`。这里的 `v2` 只是示例 ID，随程序提供的版本没有预装它。

注册 ID 会去掉首尾空格并转为小写，以英文字母或数字开头，后续允许英文字母、数字、点、下划线和短横线。重复或非法的 ID 会被拒绝并记录警告。每个连接独立创建同一版本的协议实例。缓存、序号和待应答请求都应保存在实例内。解码时先用 `acceptsPage(page)` 检查页面归属，再更新状态或应答。

### [IBusinessProtocol](../src/protocol/IBusinessProtocol.h) 接口约定

| 入口 | 实现要点 |
| --- | --- |
| `buildRequest` | 将操作的 `page/key/fields` 或查询的 `page/queryKeys` 转成报文。空查询列表表示整页。返回报文、序号和错误信息。参数无效或不支持时返回空报文和原因。 |
| `acceptsOutgoing` | 判断本协议能否发送该报文，包含自动应答。 |
| `parseResponse` | 处理串口和 TCP 字节流。保留未完成的帧，逐帧处理粘包，为输入长度设置上限。 |
| `parseDatagram` | 在单个 UDP 数据报内解码，丢弃不完整的尾部，不与下一个数据报拼接。 |
| `reset` | 清除缓存、定时器和待应答请求。用空分组清除本实例曾上报的显示值。 |
| `cancelRequest` | 需要关联应答时实现。写入失败或只写出部分报文时，管理器用返回的序号撤销该请求。 |

解析成功后发出 `snapshotReady`。按 [显示约定](NORMALIZED_DATA_DISPLAY.md) 填充 `DeviceData::DisplaySnapshot`，只提交有变化的分组。每个已提交分组完整替换同组显示。增量协议应先合并已有字段，缺失值与零值分开处理。

按需使用 `responseReady` 发送自动应答、`operationResult` 反馈操作结果、`requestUnconfirmed` 报告超时、`protocolError` 报告解析失败。若设备结果码不同，先转换为 [业务结果码](UI_PROTOCOL_V0_1_DRAFT.md)，避免界面误报。协议类不直接操作串口、网口或控件。

## 替换与回退

- 需要保留旧版时，给新版独立 ID，保留原注册项。切回旧版只需在断开连接后从主控页重新选择。
- 若确认所有使用这一 ID 的设备都已升级，可把原注册语句的类型改为新类，保留原 ID 并重新编译。不要同时注册两个相同 ID。
- 沿用现有页面字段时，只需变更协议实现和注册项。增加新的显示量或按钮时，还要扩展 [DeviceData.h](../src/data/DeviceData.h) 及对应页面。

## 验证

按 [QtTest 运行说明](../tests/ui_business/README.md) 编译测试。可先单独运行以下用例，再做全量回归。

```bat
bin\ui_business_tests.exe registeredProtocol independentSerialRoutes incompleteWriteCancelsRequest
bin\normalized_display_tests.exe protocolRegistryAndSettings independentSerialPages mixedInterfaces protocolCompatibility
```

前一组检查注册冲突、连接隔离、分帧、断开和短写。后一组通过主控页、独立的模拟串口、本机 UDP 和页面控件验证保存、重载、发送、显示及旧配置兼容。接入新设备时，另加由对端提供的有效报文、无效报文和预期读数，再做实机联调。

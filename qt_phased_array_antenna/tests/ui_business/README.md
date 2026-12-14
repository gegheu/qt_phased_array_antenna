# UI业务协议离线测试

依据 `docs/UI_PROTOCOL_V0_1_DRAFT.md`，与旧 `tests/terminal_modem` 字段表测试独立。

覆盖21种操作VALUE及17类状态记录，两种帧壳的独立字节样例、长度/校验/转义、
512字节上限、半包粘包、未知TLV、已知记录N、矩阵/波束边界、有效位合并、
真实零/缺失/非有限数、端序和频率转换、SEQ回绕与占用、24最终应答、超时未确认、
来源隔离及串流/TCP/UDP接入。TCP/UDP只连接127.0.0.1临时端口。

新增协议时可参考 [维护指南](../../docs/PROTOCOL_EXTENSION.md)。`registeredProtocol` 在测试进程中注册文本协议，覆盖注册冲突、跨连接半帧隔离、切换失败和停用。`incompleteWriteCancelsRequest` 模拟短写，验证待应答请求随之撤销。`independentSerialRoutes` 与 `independentSerialPages` 检查多口收发、错页丢弃、连接隔离及统一换版。界面测试的 `protocolRegistryAndSettings` 和 `protocolCompatibility` 检查主控版本列表、持久化、UDP 回环、旧配置及终端绑定恢复。跨页报文字节测试使用每个分系统独立的 UDP 端口。`mixedInterfaces` 检查各页接口选择、TCP 分段收帧期间打开另一页 UDP、回复端口、断开隔离、配置取消和重启恢复。

在已配置Qt 5.15.2及MSVC的开发者命令行中，进入独立构建目录运行：

```bat
qmake C:\work\antenna\tests\ui_business\ui_business_tests.pro
nmake /nologo
bin\ui_business_tests.exe -o results.txt,txt
```

本机qmake无法可靠读取中文源码路径，验证时使用临时ASCII路径完整源码快照，并与工作区
逐文件校验哈希。MSVC2017工具链的一次增量链接产物在进入main前于
`__scrt_initialize_type_info`崩溃，使用全新目录及非增量链接后通过；没有修改应用启动逻辑。

三个独立测试工程共享 `tests/common.pri`，其中已为 MSVC Debug 设置非增量链接。
示例中的 `C:\work\antenna` 指包含 `src`、`forms`、`resources` 和 `tests` 的工程目录，请在每个测试独立的构建目录中运行。

另两组回归目标为 `tests/terminal_modem/terminal_modem_tests.pro` 和
`tests/normalized_display/normalized_display_tests.pro`。
界面测试需要Qt Widgets及 `QT_QPA_PLATFORM=windows`；包含自动关闭的真实错误弹窗。
本机Qt的offscreen插件在Windows消息框菜单初始化时会崩溃，不适合该弹窗用例。
界面测试包含真实按钮→UDP报文→应答/报告→显示、计数、未知结果/已受理不误报、
设备失败仍反馈、主控分组汇总、文件回放期间串口接收与断开清空；不操作真实串口或天线。

## 界面复查

在 Qt 5.15.2 和 MSVC 2019 x64 的开发者命令行中，进入独立空目录，运行

```bat
set QT_QPA_PLATFORM=windows
set UI_REVIEW_DIR=%CD%\screens
qmake C:\work\antenna\tests\normalized_display\normalized_display_tests.pro
nmake /nologo
bin\normalized_display_tests.exe -o results.txt,txt
```

设置 `UI_REVIEW_DIR` 时，`allPagesAndArrayEndpoints` 额外保存 0 至 8 号页面和紧凑窗口截图，并在结果中记录窗口最小尺寸、高轨页横向溢出及 100 次波控页控件更新用时。每次只改变一个矩阵单元，计时不含网络、事件循环绘制及截图。未设置该变量时跳过这些诊断步骤。

`leoEphemerisClock` 和 `tabCaptionsFit` 在设置 `UI_REVIEW_DIR` 时分别保存 `direction.png` 和 `tabs.png`。可额外设置 `QT_SCALE_FACTOR=1.5` 复查放大后的方向区和选中页签。低轨用例也检查时间边界、跨零转向、乱序、重复记录、缺值和星历来源切换。`leoFileReplay` 检查历史星历原速回放、采样间隔中不重复触发动效、末条停留、返回实时后显示最新下位机数据。`leoSerialReports` 使用[两条主动上报测试帧](../normalized_display/leo-serial-7e.txt)和[独立配置](../normalized_display/leo-serial.ini)验证串口接收信号到界面显示的链路。

`homeSummary` 检查各分系统独立更新、断开清空、旧主控记录隔离和只读的八路中频汇总。新增用例覆盖串口重绑定、同前缀端口、配置保存、扫描停止、旧协议按钮字节、相同文本的选区保留、短帧、导航字段、来源隔离、嵌套应答与空闲定时器。针对未连接设备直接注入报告的来源测试会记录 ACK 写入失败，这是该用例预期的日志。

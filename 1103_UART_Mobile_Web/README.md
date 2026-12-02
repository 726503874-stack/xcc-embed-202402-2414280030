# ENV Station CubeIDE工程

使用STM32CubeIDE 2.2.0，CubeMX 6.13。

1. 完整解压本文件夹。
2. CubeIDE菜单File > Import > General > Existing Projects into Workspace，选择ENV_Station目录并Finish。
3. 使用Debug构建，生成Debug/ENV_Station.elf、.hex、.bin。
4. 按F5刷新后，Run > Debug Configurations选择ENV_Station CMSIS-DAP Fixed，再Debug。
5. 调试使用板载CMSIS-DAP、SWD 1MHz、软件复位、127.0.0.1:3333。

CubeMX打开ENV_Station.ioc。每次编译前自动取电脑当前北京时间作为复位初值，准确走时需下载后串口校时。

本压缩包为独立IDE工程；手机网页和完整HTTP网关在ENV_Station_CubeIDE_Web.zip中。新版串口使用ENV/ERR/ACK/TIME文本协议，不能用旧版二进制ACK脚本。

只校时可执行：python -m pip install pyserial，然后python pc_set_time.py --port COM实际端口号。

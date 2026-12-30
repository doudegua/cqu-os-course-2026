# 02 QEMU 移植对照版
以课程代码和桌面移植代码整理，保留原实验演示和 Shell 解析行为，用于比较平台改动、前缀误匹配和原始输出。按实验指导书第 2 节准备工具，在本目录用 Bash 执行以下命令。

~~~
cmake -S lab10/src -B out/old
cmake --build out/old --parallel 4
bash tools/qemu.sh out/old/miniEuler.elf
~~~

出现提示符后输入 topxxx，按回车发送 CR，观察误匹配。按 Ctrl+C 结束。只做短命令对照，原命令缓冲区未做长度保护。长行、队列满载和自动检查一律使用 03。保留的测试入口不含 03 的扩展实验。

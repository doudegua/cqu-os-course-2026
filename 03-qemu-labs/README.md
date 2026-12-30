# 03 完整实验版
本指导书以本包为主线。在本目录下用 Linux Bash 执行。依赖与步骤见实验指导书第 2 节。

~~~
python3 tools/check.py
cat out/results.txt
bash tools/debug.sh
~~~

八个主实验和四个对照应得到 12 行 PASS。编号 5c、6c、7c、10c 分别改变定时频率、任务优先级、信号量初值和串口消费条件。分项示例为 python3 tools/check.py 7 7c。汇总文件按本次运行覆盖，建议每轮另存 out。首次全套测试请保留默认标记 OS-L1。手动修改组号时同步调整检查脚本中的预期字符串。

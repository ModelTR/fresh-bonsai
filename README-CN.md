# 简介

`fresh-bonsai`是一个受[cbonsai](https://gitlab.com/jallbrit/cbonsai/-/blob/master/cbonsai.c)启发的改进版纯C语言实现的随机ASCII艺术。

**在核心逻辑部分**，采用了简单的**生产者-消费者双线程模型**，两个线程分别独立处理生成树的逻辑层，及实际绘制ASCII树的绘制层。逻辑层使用深度递归及随机的方式在逻辑网格上生成树，并按设定的逻辑步长取快照；消费者线程使用可变宽字符网格设施每次渲染一整个逻辑快照。

使用**三缓存快照寄存器**传递逻辑快照，用于生产者线程和消费者线程之间的合作，借此实现了可变的帧率。
\
**在TUI部分**，使用基于ncurses自建的简易Widget组件库，制作了简易TUI界面，在生成树之前交互式地提供可以调节的各项参数。

**在文件部分**，使用`cJSON`提供`json`的解析，序列化，借此实现了可保存和加载参数配置的功能。

# 已知限制
由于终端及`ncurses`本身的限制，鼠标事件无法触发，故只提供键盘响应。

# 依赖
## 工具链/原生
1. C标准库
2. GCC/Clang 的 `pthread`
3. WinAPI
## 第三方
1. [`ncurses`](https://invisible-island.net/ncurses/)
2. [`xoshiro256++`](https://prng.di.unimi.it/xoshiro256plusplus.c)
3. [`cJSON`](https://github.com/DaveGamble/cJSON)
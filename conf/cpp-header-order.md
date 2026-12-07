# C++ 标准头文件排列基准

这是用户提供的 headers.h 的排列顺序，仅作排版参考，不是公共包含头。

```cpp

// C++98

// 基础语言支持、类型、异常与内存

#include <cstddef>
#include <cstdlib>
#include <exception>
#include <memory>
#include <new>
#include <stdexcept>
#include <typeinfo>
#include <utility>

// 容器与容器适配器

#include <bitset>
#include <deque>
#include <list>
#include <map>
#include <queue>
#include <set>
#include <stack>
#include <vector>

// 算法、迭代器、函数对象与数值算法

#include <algorithm>
#include <functional>
#include <iterator>
#include <numeric>

// 字符串、字符与本地化

#include <cctype>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <locale>
#include <string>

// 数学与数值

#include <cmath>
#include <complex>
#include <limits>
#include <valarray>

// 输入输出与文件

#include <fstream>
#include <iomanip>
#include <ios>
#include <iosfwd>
#include <iostream>
#include <istream>
#include <ostream>
#include <sstream>
#include <streambuf>

// C 标准库兼容接口

#include <cassert>
#include <cerrno>
#include <cfloat>
#include <climits>
#include <clocale>
#include <csetjmp>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <ciso646>

// C++11

// 基础类型、类型萃取与通用工具

#include <cinttypes>
#include <cstdint>
#include <initializer_list>
#include <ratio>
#include <scoped_allocator>
#include <tuple>
#include <type_traits>
#include <typeindex>

// 容器

#include <array>
#include <forward_list>
#include <unordered_map>
#include <unordered_set>

// 字符、编码与正则表达式

#include <codecvt>
#include <cuchar>
#include <regex>

// 时间、随机数与浮点环境

#include <cfenv>
#include <chrono>
#include <random>

// 并发、线程与同步

#include <atomic>
#include <condition_variable>
#include <future>
#include <mutex>
#include <thread>

// 错误处理

#include <system_error>

// C 标准库兼容接口

#include <ccomplex>
#include <cstdbool>
#include <cstdalign>
#include <ctgmath>

// C++14

// 并发与同步

#include <shared_mutex>

// C++17

// 通用值类型

#include <any>
#include <optional>
#include <variant>

// 字符串与数值转换

#include <charconv>
#include <string_view>

// 文件系统

#include <filesystem>

// 内存资源

#include <memory_resource>

// 并行算法

#include <execution>

// C++20

// 概念、比较、源码信息与特性检测

#include <compare>
#include <concepts>
#include <source_location>
#include <version>

// 视图、范围与算法

#include <ranges>
#include <span>

// 位操作与数学常量

#include <bit>
#include <numbers>

// 格式化与同步输出

#include <format>
#include <syncstream>

// 并发、同步与协作式取消

#include <barrier>
#include <latch>
#include <semaphore>
#include <stop_token>

// 协程

#include <coroutine>

// C++23

// 值与错误处理

#include <expected>

// 容器与多维视图

#include <flat_map>
#include <flat_set>
#include <mdspan>

// 协程

#include <generator>

// 输入输出

#include <print>
#include <spanstream>

// 数值类型

#include <stdfloat>

// 诊断

#include <stacktrace>

// C 标准库兼容接口

#include <stdatomic.h>

// C++26
// 以下头文件需要支持 C++26 的编译器和标准库。
// 当前工具链尚未实现时，应注释掉对应的 #include。

// 容器

#include <hive>
#include <inplace_vector>

// 数学与数据并行

#include <linalg>
#include <simd>

// 并发内存回收

#include <hazard_pointer>
#include <rcu>

// 文本编码

#include <text_encoding>

// 调试

#include <debugging>

// 合约

#include <contracts>

```

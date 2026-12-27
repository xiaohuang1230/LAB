# 研器 · 面向项目制的实验设备借用与管理系统

C++17 实现的实验室设备台账与借还管理系统。A（基础信息与数据管理）和 B（借还工作台）两部分已集成：C++ 负责业务规则、状态校验和 CSV 持久化，浏览器界面负责录入、查询、借还和导出。

> 本目录是整理好的提交包，只含运行、源码、数据与说明文件，不含编译中间产物和测试临时数据。最简启动方式：双击 `启动系统.bat`；先看 `先读我.txt` 可以快速了解目录内容。

## 一、快速运行

### 1. C++ 原生模式（推荐，界面右上角显示“C++ 已连接”）

环境：Windows 64 位、Edge 或 Chrome、64 位 Python 3.10+。本提交包已带用 MinGW 静态编译的 `lab.dll`。直接双击 `启动系统.bat`，或在本目录打开 PowerShell：

```powershell
python server.py data
```

浏览器会自动打开（地址形如 `http://127.0.0.1:端口/lab`）。关闭服务时在终端按 `Ctrl+C`。
正式数据保存在 `data` 目录的 4 个 CSV 文件中；借还、保存、重启加载走的都是真实 C++ 数据层。
联调期间只开一个服务进程写入同一数据目录，避免覆盖。

不使用 Python 时，直接双击 `index.html` 也能体验完整界面：右上角显示“演示模式”，数据保存在当前浏览器的 localStorage 中，不会写入 `data`。演示模式同样支持 A 的项目/人员/设备管理和 B 的全部借还功能，适合没有编译环境的电脑。

### 2. 重新编译 `lab.dll`

使用 64 位 MinGW g++（开发时使用 `D:\mingw64\bin\g++.exe`）：

```powershell
g++ -std=c++17 -O2 -Wall -Wextra -pedantic -static -shared BorrowService.cpp Bridge.cpp DataService.cpp Common.cpp Model.cpp -o lab.dll
```

不要将界面主程序的 `main.cpp` 编入动态库。`Bridge.cpp` 只做字符串与 C++ 对象之间的转换；业务规则全部在 `DataService` 和 `BorrowService` 中。

### 3. 重新生成演示数据（可选）

```powershell
g++ -std=c++17 -O2 -I. tools\seed_demo.cpp Common.cpp Model.cpp DataService.cpp BorrowService.cpp -o tools\seed_demo.exe
.\tools\seed_demo.exe data
```

基准日期默认取运行当天，也可以传入第二个参数指定 `YYYY-MM-DD`；重新生成会覆盖 `data` 下的 CSV。

## 二、功能与分工

| 模块 | 负责人 | 内容 |
| --- | --- | --- |
| 公共模型与接口 | A | `Common.h`、`Model.h`、`DataService.h`：统一错误码、`Status`/`Result<T>`、项目/人员/设备/借用记录结构 |
| 项目与人员管理 | A | 项目录入/修改/查询；人员录入/修改/查询；可按项目筛选人员；设置项目负责人 |
| 设备信息管理 | A | 设备登记/修改；设备编号唯一；按项目、名称/编号/型号、状态、借用人多条件查询；显示归属、当前使用方、借用情况与逾期天数 |
| 持久化与加载 | A | UTF-8 BOM CSV 读写、字段转义、引用完整性校验、加载失败不破坏内存数据 |
| 借用与归还 | B | 跨项目借入/借出登记、可借性校验、归还情况登记、设备状态联动、重复借用/归还防护 |
| 逾期与统计 | B | 逾期清单与提醒；按项目统计自有、借入、借出、逾期应还、逾期待收 |
| 导出 | B | 设备台账、借用记录、项目统计的 CSV 下载 |
| 界面集成 | A + B | B 提供 `index.html` 借还工作台样式与逻辑；A 增加 `admin.js`/`admin.css` 管理页面，`Bridge.cpp`/`server.py` 扩展基础信息 API |

界面左侧导航：

- 基础信息：**项目与人员**、**设备台账**（A）
- 设备流转：**借还工作台**、**借用记录**、**逾期提醒**（B）
- 数据管理：**项目统计**、**数据导出**（B）

## 三、A 部分数据层设计

源码：`Common.cpp`、`Model.cpp`、`DataService.cpp`（声明在三个同名头文件中，C++17 标准库实现，无第三方依赖）。

- **索引结构**：`DataService::Impl` 用 `std::map` 按编号保存项目、人员、设备、借用记录，查询单条为 O(log n)；项目负责人、人员归属、设备归属等引用关系在写入时校验。
- **编号唯一**：项目/人员/设备编号重复时返回 `DuplicateId`；借用记录编号由 `nextBorrowRecordId()` 生成，格式为 `BR0001`。
- **设备编号不修改**：`updateDevice` 以设备编号定位，忽略传入的状态字段；有未还记录的设备不允许变更归属项目；修改其他字段不影响借用与状态。
- **设备状态**：`setDeviceStatus` 只校验设备存在与状态合法，不做状态机迁移——这是 B 的职责，便于 B 先改状态再写记录并在失败时恢复原状态。`updateDevice` 也不会绕过借还流程改状态。
- **统一返回约定**：所有业务失败通过 `Status`/`Result<T>` 的 `ErrorCode` 与中文 `message` 返回，不抛业务异常；错误码包括 `InvalidArgument`、`NotFound`、`DuplicateId`、`ReferentialError`、`Conflict`、`ParseError`、`IoError` 等。
- **项目/人员约束**：项目编号、名称必填；负责人可先为空，若填写则必须是本项目人员；修改人员所属项目时若该人是原项目负责人则拒绝（`Conflict`），避免产生悬空负责人。
- **设备约束**：设备编号、名称、归属项目必填；购置日期可为空，非空则必须为合法 `YYYY-MM-DD` 且不晚于今天；同一设备存在未归还借用记录时再次新增借用会被拒绝。
- **借用记录约束**：引用设备、出借方/借入方项目、借用人员必须存在；借用人员必须属于借入项目；出借方必须等于设备归属项目；归还时状态、实际归还日期、归还情况需自洽。

### 多条件设备查询 `queryDevices`

`DeviceQuery` 四个条件可任意组合：

- `projectId`：项目台账视角——显示该项目的自有设备 **以及** 当前借入该项目的设备；
- `keyword`：匹配设备编号、名称或型号（不区分大小写）；
- `status`：按设备当前状态精确匹配；
- `borrowerKeyword`：按当前未归还记录匹配借用人员编号或姓名。

`DeviceView` 同时返回归属项目名称、当前借用记录、借入方项目名称、借用人姓名和当前位置（自有在库为存放位置，借出为“借至 项目名”）。`queryDevices` 供 B 的设备台账导出使用并通过核心测试；网页的设备台账在原生模式读取 C++ 快照、演示模式读取种子数据，两种模式都在浏览器端按上述同一套规则过滤展示。

### CSV 持久化

`data/` 下四个文件：`projects.csv`、`persons.csv`、`devices.csv`、`borrow_records.csv`，UTF-8 带 BOM，首行为中文表头，列为结构体字段顺序，枚举保存英文 token（如 `Available`、`Borrowing`）。

- 字段统一加双引号，内部双引号写成两个；逗号、引号、换行和首尾空格都能无损往返；
- 保存前先构造完整内容再写临时文件并替换，失败返回 `IoError`；
- 加载时校验表头、字段数量、日期/枚举、主键唯一和引用完整性；文件缺失按空表处理，格式错误返回 `ParseError`，且不会用半成品覆盖当前内存数据；
- 加载失败不会改变原有数据。

## 四、数据与测试

### 初始测试数据

`data/` 已附带 5 个项目、15 名人员、30 台设备、54 条借用记录（基准日 2026-12-27）：

- 设备状态：可借用 14、借出中 14、维修中 1、已报废 1；
- 借用记录：借用中 14 条、已归还 40 条，其中逾期未还 3 条（到期日早于当天，当天不算逾期）；
- 覆盖同项目历史记录、跨项目当前借用、正常/损坏/丢失归还、逾期与今日到期等情况。

### 核心自动测试（269 项）

`tests/test_core.cpp` 使用 `BorrowService` 和 `DataService` 的真实实现，覆盖日期/枚举工具、项目人员设备 CRUD 与查询、状态约束、跨项目借用、重复借用、日期冲突、归还的三种情况、重复归还、统计与逾期、CSV 特殊字符往返、损坏文件、缺失文件、I/O 失败等。在工程根目录执行：

```powershell
g++ -std=c++17 -O2 -Wall -Wextra -pedantic -I. tests\test_core.cpp Common.cpp Model.cpp DataService.cpp BorrowService.cpp -o tests\test_core.exe
.\tests\test_core.exe
```

预期输出：`269 passed, 0 failed`（测试会在 `tests/_tmp_core` 生成临时数据，可删除）。

### 浏览器联调验证

已在 Edge 中完成真实页面检查：

- **A 管理页面**：登记/修改项目、人员、设备，负责人切换，三条件设备筛选（项目/状态/借用人/关键词组合），刷新页面数据保留，跨项目借出后设备显示当前使用方与逾期提示；
- **B 借还工作台**：界面跨项目借出、重复借出被 C++ 拒绝且不新增记录、正常/损坏/丢失归还、重复归还被拒绝、项目统计随借还变化、三类 CSV 下载（UTF-8 BOM、表头与租借数据正确）、服务重启后全部记录与设备状态恢复；
- **演示模式**：无服务直接打开页面可完成新增项目、人员、设备并刷新保留；演示数据与 `data` 相互独立；
- **HTTP 边界**：缺字段请求返回 400，跨源或缺少 `X-Lab` 头的 POST 返回 403，C++ 业务错误通过 JSON `error` 返回且不改数据。

## 五、目录结构

```
提交/
├─ 启动系统.bat                双击启动 C++ 原生模式（调用 server.py）
├─ 先读我.txt                  提交包内容与最短启动说明
├─ Common.h / Common.cpp       错误码、Status/Result、日期工具
├─ Model.h / Model.cpp         数据模型、枚举 token 与中文标签
├─ DataService.h / .cpp        项目/人员/设备/借用记录数据层（A 核心）
├─ BorrowService.h / .cpp      借还、逾期、统计、导出（B）
├─ Bridge.cpp                  C++ 动态库 C 接口 lab_call
├─ server.py                   本机 HTTP 服务，串行访问动态库
├─ index.html                  页面骨架、样式与 B 模块（在 B 版本上做最小集成补丁）
├─ admin.js / admin.css        A 的项目、人员、设备管理页面
├─ lab.dll                     已编译的 64 位 Windows 动态库
├─ data/                       5 项目/15 人员/30 设备/54 记录的演示 CSV
├─ tools/seed_demo.cpp         可重复生成测试数据的程序
├─ tests/test_core.cpp         核心自动测试（269 checks）
├─ 界面预览.png               原生模式 A 设备台账截图（含完整导航）
├─ 使用说明.txt / 业务接口说明.txt
└─ README.md
```

## 六、约定与已知边界

- 日期统一 `YYYY-MM-DD`，比较用同一格式字符串；`dateutil::today()` 取本机当天；
- 逾期定义为：状态为借用中且 `expectedReturnDate < today`，到期日当天不逾期；
- 归还情况映射：正常→可借用、损坏→维修中、丢失→已报废（丢失映射报废为暂定规则，借用记录仍保留“丢失”）；
- 设备状态变更由 `BorrowService` 负责，`DataService` 仅持久化当前状态；设备维修完成或报废后恢复借用目前没有单独接口，这是有意保持的简化边界；
- 原生模式演示数据以 2026-12-27 为基准生成，换一天运行时“今日到期/逾期”会按当天重新判定；需要新的基准数据可运行 `tools/seed_demo.exe data`；
- 网页为单用户本机使用设计，HTTP 服务只监听 `127.0.0.1`，不是多用户并发服务器；
- 演示模式使用 `localStorage`，换浏览器或清理浏览器数据会丢失操作。

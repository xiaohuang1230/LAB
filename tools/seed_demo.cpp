// 生成演示数据：5 个项目、15 名人员、30 台设备、54 条借用记录。
// 用法：seed_demo.exe [数据目录，默认 data] [基准日期 YYYY-MM-DD，默认今天]
// 全部记录都通过 DataService / BorrowService 正常接口写入，便于随日期重新生成。
#include "BorrowService.h"

#include <cstdio>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>

using namespace lab;
using std::string;

static string pad(int value, int width) {
    string text = std::to_string(value);
    while (static_cast<int>(text.size()) < width) text = "0" + text;
    return text;
}

static string shiftDays(const string& date, int delta) {
    int y = 0, m = 0, d = 0;
    std::sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d);
    std::tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d + delta;
    t.tm_hour = 12;
    std::mktime(&t);
    char buffer[16];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d", &t);
    return buffer;
}

template <typename T>
static bool ensure(const Result<T>& result) {
    if (!result.ok()) std::cerr << "生成失败：" << result.message << "\n";
    return result.ok();
}

static bool ensure(const Status& status) {
    if (!status.ok()) std::cerr << "生成失败：" << status.message << "\n";
    return status.ok();
}

int main(int argc, char** argv) {
    const string outputDir = argc > 1 ? argv[1] : "data";
    const string today = argc > 2 ? argv[2] : dateutil::today();
    if (!dateutil::isValid(today)) {
        std::cerr << "基准日期必须是合法的 YYYY-MM-DD\n";
        return 2;
    }

    DataService data;
    const std::vector<string> projectNames = {"智能感知", "机器人控制", "嵌入式系统", "机器视觉", "移动导航"};
    const std::vector<string> descriptions = {
        "多源感知与边缘智能研究",
        "机器人运动控制与人机协作",
        "嵌入式软硬件与实时系统",
        "视觉检测与图像理解",
        "室内外定位与自主导航",
    };
    const std::vector<string> personNames = {
        "陈思远", "林悦", "王子涵", "许清扬", "周明",
        "何嘉宁", "李一帆", "宋雨桐", "张航", "苏晨",
        "郑宇", "吴晓彤", "赵凯", "徐然", "高逸",
    };
    const std::vector<string> deviceNames = {
        "数字示波器", "工业相机", "激光雷达", "直流稳压电源", "机械臂",
        "信号发生器", "深度相机", "电子天平", "红外热像仪", "数字万用表",
    };
    const std::vector<string> models = {
        "DS1102", "MV-CA", "A2M8", "DP832", "ER-6",
        "DG1022", "D435", "BSA", "T20", "UT61",
    };

    for (int i = 0; i < 5; ++i) {
        Project p;
        p.projectId = "P0" + std::to_string(i + 1);
        p.name = projectNames[i];
        p.description = descriptions[i];
        auto r = data.addProject(p);
        if (!ensure(r)) return 1;
    }
    for (int i = 0; i < 15; ++i) {
        Person person;
        person.personId = "U" + pad(i + 1, 2);
        person.name = personNames[i];
        person.projectId = "P0" + std::to_string(i % 5 + 1);
        person.role = i % 5 == 0 ? "项目负责人" : (i % 5 == 1 ? "青年研究员" : "研究生");
        person.phone = "1380000" + pad(i + 1, 4);
        auto r = data.addPerson(person);
        if (!ensure(r)) return 1;
    }
    for (int i = 0; i < 5; ++i) {
        Project p = *data.getProject("P0" + std::to_string(i + 1)).value;
        p.leaderId = "U" + pad(i + 1, 2);
        Status s = data.updateProject(p);
        if (!ensure(s)) return 1;
    }
    for (int i = 0; i < 30; ++i) {
        Device device;
        device.deviceId = "EQ-" + pad(i + 1, 3);
        device.name = deviceNames[i % 10];
        device.model = models[i % 10];
        device.ownerProjectId = "P0" + std::to_string(i % 5 + 1);
        device.purchaseDate = "2023-" + pad(1 + i % 12, 2) + "-" + pad(3 + i % 20, 2);
        device.location = "实验室 " + std::to_string(301 + i % 5);
        auto r = data.addDevice(device);
        if (!ensure(r)) return 1;
    }

    BorrowService service(data);
    auto borrowerProject = [](int deviceIndex, int salt) {
        return "P0" + std::to_string((deviceIndex % 5 + salt) % 5 + 1);
    };
    auto projectNumber = [](const string& projectId) { return projectId[2] - '1'; };
    auto borrowerPerson = [&](const string& projectId, int memberIndex) {
        return "U" + pad(projectNumber(projectId) + 1 + 5 * (memberIndex % 3), 2);
    };
    int activeCount = 0;
    int returnedCount = 0;

    auto borrowAndReturn = [&](int deviceIndex, int salt, const string& start, const string& due,
                               const string& actual, ReturnCondition condition, const string& remark) {
        const string deviceId = "EQ-" + pad(deviceIndex + 1, 3);
        const string bp = borrowerProject(deviceIndex, salt);
        const string up = borrowerPerson(bp, salt);
        auto borrowed = service.borrowDevice({deviceId, bp, up, start, due});
        if (!ensure(borrowed)) return false;
        auto returned = service.returnDevice({borrowed.value->recordId, actual, condition, remark});
        if (!ensure(returned)) return false;
        ++returnedCount;
        return true;
    };

    // 第一轮历史记录：30 台设备各借还一次；EQ-029 丢失报废，EQ-030 损坏送修。
    for (int j = 0; j < 30; ++j) {
        const string start = shiftDays(today, -90 + (j % 15) * 2);
        const string due = shiftDays(start, 7);
        if (j == 28) {
            if (!borrowAndReturn(j, 1, start, due, shiftDays(start, 6), ReturnCondition::Lost, "归还途中遗失")) return 1;
        } else if (j == 29) {
            if (!borrowAndReturn(j, 1, start, due, shiftDays(start, 5), ReturnCondition::Damaged, "外壳破损，送修")) return 1;
        } else {
            if (!borrowAndReturn(j, 1, start, due, shiftDays(start, 5 + j % 3), ReturnCondition::Normal,
                                 j % 4 == 0 ? "正常归还" : "")) return 1;
        }
    }

    // 第二轮历史记录：前 10 台设备再次跨项目借用并正常归还（共 10 条）。
    for (int k = 0; k < 10; ++k) {
        const string start = shiftDays(today, -60 + k * 2);
        const string due = shiftDays(start, 7);
        if (!borrowAndReturn(k, 2, start, due, shiftDays(start, 6), ReturnCondition::Normal, "")) return 1;
    }

    // 当前在借：前 14 台设备各有 1 条未归还记录；到期日相对今天为 -4~+11 天。
    const int dueOffsets[14] = {-4, -2, -1, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9, 11};
    for (int a = 0; a < 14; ++a) {
        const string deviceId = "EQ-" + pad(a + 1, 3);
        const string bp = borrowerProject(a, 1 + a % 4);
        const string up = borrowerPerson(bp, 1 + a % 3);
        const string start = shiftDays(today, -12 + a % 9);
        const string due = shiftDays(today, dueOffsets[a]);
        auto borrowed = service.borrowDevice({deviceId, bp, up, start, due});
        if (!ensure(borrowed)) return 1;
        ++activeCount;
    }

    Status saved = data.saveAll(outputDir);
    if (!ensure(saved)) return 1;

    std::size_t overdue = service.listOverdue(today).size();
    std::cout << "已生成演示数据到 " << outputDir << "（基准日期 " << today << "）\n";
    std::cout << "项目 " << data.listProjects().size() << " 个，人员 " << data.listPersons().size()
              << " 名，设备 " << data.listDevices().size() << " 台，借用记录 "
              << data.listBorrowRecords().size() << " 条（借用中 " << activeCount
              << "，已归还 " << returnedCount << "，逾期 " << overdue << "）\n";
    int counts[4] = {0, 0, 0, 0};
    for (const Device& d : data.listDevices()) ++counts[static_cast<int>(d.status)];
    std::cout << "设备状态：可借用 " << counts[0] << "，借出中 " << counts[1] << "，维修中 "
              << counts[2] << "，已报废 " << counts[3] << "\n";
    return 0;
}

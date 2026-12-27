#include "BorrowService.h"

#include <ctime>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace lab;
using std::string;

static int passed = 0;
static int failed = 0;

static void check(bool ok, int line, const char* text) {
    if (ok) {
        ++passed;
    } else {
        ++failed;
        std::cerr << "FAIL line " << line << ": " << text << "\n";
    }
}
#define CHECK(x) check((x), __LINE__, #x)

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

static string readText(const string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

static bool writeText(const string& path, const string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return static_cast<bool>(out);
}

static void testUtilities() {
    CHECK(dateutil::isValid("2024-02-29"));
    CHECK(!dateutil::isValid("2023-02-29"));
    CHECK(!dateutil::isValid("1900-02-29"));
    CHECK(dateutil::isValid("2000-02-29"));
    CHECK(dateutil::isValid("2024-12-31"));
    CHECK(!dateutil::isValid("2024-04-31"));
    CHECK(!dateutil::isValid("2024-13-01"));
    CHECK(!dateutil::isValid("2024-00-10"));
    CHECK(!dateutil::isValid("2024-2-29"));
    CHECK(!dateutil::isValid("2024-02-29 "));
    CHECK(!dateutil::isValid("0000-01-01"));
    CHECK(dateutil::isValid(dateutil::today()));

    CHECK(string(toToken(DeviceStatus::Available)) == "Available");
    CHECK(string(toToken(DeviceStatus::Scrapped)) == "Scrapped");
    CHECK(parseDeviceStatus("Borrowed") == DeviceStatus::Borrowed);
    CHECK(!parseDeviceStatus("available"));
    CHECK(!parseDeviceStatus(""));
    CHECK(string(toLabel(DeviceStatus::Repairing)) == "维修中");

    CHECK(toToken(BorrowStatus::Borrowing) == string("Borrowing"));
    CHECK(parseBorrowStatus("Returned") == BorrowStatus::Returned);
    CHECK(!parseBorrowStatus("returned"));
    CHECK(string(toLabel(BorrowStatus::Returned)) == "已归还");

    CHECK(toToken(ReturnCondition::NotReturned) == string("NotReturned"));
    CHECK(parseReturnCondition("Damaged") == ReturnCondition::Damaged);
    CHECK(!parseReturnCondition("Normal "));
    CHECK(string(toLabel(ReturnCondition::Lost)) == "丢失");
}

static void testCrudAndQueries() {
    DataService ds;
    CHECK(ds.listProjects().empty());
    CHECK(ds.listPersons().empty());
    CHECK(ds.listDevices().empty());
    CHECK(ds.listBorrowRecords().empty());

    auto added = ds.addProject({"P02", "机器人控制", "", "运动控制研究"});
    CHECK(added.ok() && added.value && added.value->name == "机器人控制");
    CHECK(ds.addProject({"P01", "智能感知", "", ""}).ok());
    CHECK(ds.addProject({"P01", "重复", "", ""}).code == ErrorCode::DuplicateId);
    CHECK(ds.addProject({"", "空编号", "", ""}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addProject({"P09", "", "", ""}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addProject({"P09", "   ", "", ""}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addProject({"P09", "未知负责人", "U99", ""}).code == ErrorCode::ReferentialError);

    CHECK(ds.addPerson({"U02", "李四", "P02", "研究员", "13800000002"}).ok());
    CHECK(ds.addPerson({"U01", "张三", "P01", "项目负责人", "13800000001"}).ok());
    CHECK(ds.updateProject({"P02", "机器人控制", "U02", "运动控制研究"}).ok());
    CHECK(ds.addPerson({"U01", "重复", "P01", "", ""}).code == ErrorCode::DuplicateId);
    CHECK(ds.addPerson({"U03", "王五", "P404", "", ""}).code == ErrorCode::ReferentialError);
    CHECK(ds.addPerson({"U04", "", "P01", "", ""}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addPerson({"U05", "赵六", "", "", ""}).code == ErrorCode::InvalidArgument);

    auto projects = ds.listProjects();
    CHECK(projects.size() == 2 && projects[0].projectId == "P01" && projects[1].projectId == "P02");
    CHECK(ds.queryProjects("").size() == 2);
    CHECK(ds.queryProjects("智能").size() == 1 && ds.queryProjects("智能")[0].projectId == "P01");
    CHECK(ds.queryProjects("李四").size() == 1 && ds.queryProjects("李四")[0].projectId == "P02");
    CHECK(ds.queryProjects("u01").empty());
    CHECK(ds.queryProjects("不存在").empty());

    CHECK(ds.updateProject({"P01", "感知实验室", "U01", "更新简介"}).ok());
    CHECK(ds.getProject("P01").value->leaderId == "U01");
    CHECK(ds.queryProjects("u01").size() == 1 && ds.queryProjects("u01")[0].projectId == "P01");
    CHECK(ds.queryProjects("张三").size() == 1);
    CHECK(ds.updateProject({"P01", "感知实验室", "U02", ""}).code == ErrorCode::ReferentialError);
    CHECK(ds.updateProject({"P404", "x", "", ""}).code == ErrorCode::NotFound);
    CHECK(ds.updateProject({"P01", " ", "", ""}).code == ErrorCode::InvalidArgument);
    CHECK(ds.updatePerson({"U01", "张三", "P02", "研究员", "13800000001"}).code == ErrorCode::Conflict);
    CHECK(ds.updateProject({"P01", "感知实验室", "", "无负责人过渡"}).ok());
    CHECK(ds.updatePerson({"U01", "张三", "P02", "研究员", "13800000001"}).ok());
    CHECK(ds.getPerson("U01").value->projectId == "P02");
    CHECK(ds.updateProject({"P01", "感知实验室", "U01", ""}).code == ErrorCode::ReferentialError);
    CHECK(ds.listPersonsByProject("P01").empty());
    CHECK(ds.listPersonsByProject("P02").size() == 2);
    CHECK(ds.listPersonsByProject("P404").empty());
    CHECK(ds.queryPersons("").size() == 2);
    CHECK(ds.queryPersons("研究员").size() == 2);
    CHECK(ds.queryPersons("U01").size() == 1);
    CHECK(ds.queryPersons("13800000002").size() == 1);
    CHECK(ds.queryPersons("不存在").empty());

    CHECK(ds.addDevice({"D02", "示波器", "DS100", "P02", "2024-01-05", "实验室201", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D01", "万用表", "UT61", "P02", "", "实验室202", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D03", "稳压电源", "DP832", "P02", "", "", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D01", "重复", "x", "P02", "", "", DeviceStatus::Available}).code == ErrorCode::DuplicateId);
    CHECK(ds.addDevice({"D04", "x", "x", "P404", "", "", DeviceStatus::Available}).code == ErrorCode::ReferentialError);
    CHECK(ds.addDevice({"D04", "x", "x", "P02", "2023-02-29", "", DeviceStatus::Available}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addDevice({"D04", "x", "x", "P02", "", "", static_cast<DeviceStatus>(9)}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addDevice({"D04", "", "x", "P02", "", "", DeviceStatus::Available}).code == ErrorCode::InvalidArgument);
    CHECK(ds.addDevice({"D04", "x", "x", " ", "", "", DeviceStatus::Available}).code == ErrorCode::InvalidArgument);

    CHECK(ds.updateDevice({"D01", "万用表升级", "UT61E", "P02", "2024-02-01", "实验室203",
                           DeviceStatus::Repairing}).ok());
    auto d01 = ds.getDevice("D01");
    CHECK(d01.ok() && d01.value->name == "万用表升级" && d01.value->model == "UT61E" &&
          d01.value->status == DeviceStatus::Available);
    CHECK(ds.updateDevice({"D404", "x", "", "P02", "", "", DeviceStatus::Available}).code == ErrorCode::NotFound);
    CHECK(ds.updateDevice({"D01", "x", "", "P404", "", "", DeviceStatus::Available}).code == ErrorCode::ReferentialError);
    CHECK(ds.updateDevice({"D01", "x", "", "P02", "2024-13-01", "", DeviceStatus::Available}).code == ErrorCode::InvalidArgument);

    CHECK(ds.setDeviceStatus("D01", DeviceStatus::Repairing).ok());
    CHECK(ds.getDevice("D01").value->status == DeviceStatus::Repairing);
    CHECK(ds.setDeviceStatus("D01", static_cast<DeviceStatus>(9)).code == ErrorCode::InvalidArgument);
    CHECK(ds.setDeviceStatus("D404", DeviceStatus::Available).code == ErrorCode::NotFound);
    auto devices = ds.listDevices();
    CHECK(devices.size() == 3 && devices[0].deviceId == "D01" && devices[1].deviceId == "D02");
    CHECK(ds.getDevice("D404").code == ErrorCode::NotFound);
    CHECK(ds.getProject("P404").code == ErrorCode::NotFound);
    CHECK(ds.getPerson("U99").code == ErrorCode::NotFound);
}

static void testBorrowIntegration() {
    DataService ds;
    CHECK(ds.addProject({"P01", "智能感知", "", ""}).ok());
    CHECK(ds.addProject({"P02", "机器人控制", "", ""}).ok());
    CHECK(ds.addProject({"P03", "嵌入式系统", "", ""}).ok());
    CHECK(ds.addPerson({"U01", "张三", "P01", "负责人", ""}).ok());
    CHECK(ds.addPerson({"U02", "李四", "P02", "负责人", ""}).ok());
    CHECK(ds.addPerson({"U03", "王五", "P03", "研究生", ""}).ok());
    CHECK(ds.updateProject({"P01", "智能感知", "U01", ""}).ok());
    CHECK(ds.addDevice({"EQ-001", "数字示波器", "DS1102", "P01", "2024-01-10", "实验室301", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"EQ-002", "工业相机", "MV-CA", "P02", "2024-02-10", "实验室302", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"EQ-003", "直流电源", "DP832", "P01", "2024-03-10", "实验室303", DeviceStatus::Repairing}).ok());

    BorrowService svc(ds);
    const string today = dateutil::today();
    const string start = shiftDays(today, -10);
    const string due = shiftDays(today, -2);

    CHECK(svc.checkBorrow({"EQ-001", "P01", "U01", start, due}).code == ErrorCode::InvalidArgument);
    CHECK(svc.checkBorrow({"EQ-001", "P02", "U01", start, due}).code == ErrorCode::ReferentialError);
    CHECK(svc.checkBorrow({"EQ-001", "P02", "U02", shiftDays(today, 1), shiftDays(today, 5)}).code == ErrorCode::InvalidArgument);
    CHECK(svc.checkBorrow({"EQ-001", "P02", "U02", shiftDays(today, -1), shiftDays(today, -2)}).code == ErrorCode::InvalidArgument);
    CHECK(svc.checkBorrow({"EQ-001", "P02", "U02", start, due}).ok());

    auto borrowed = svc.borrowDevice({"EQ-001", "P02", "U02", start, due});
    CHECK(borrowed.ok());
    CHECK(borrowed.value && borrowed.value->recordId == "BR0001");
    CHECK(borrowed.value && borrowed.value->lenderProjectId == "P01" &&
          borrowed.value->borrowerProjectId == "P02" &&
          borrowed.value->borrowerPersonId == "U02" &&
          borrowed.value->status == BorrowStatus::Borrowing);
    CHECK(ds.getDevice("EQ-001").value->status == DeviceStatus::Borrowed);
    CHECK(svc.borrowDevice({"EQ-001", "P03", "U03", start, due}).code == ErrorCode::Conflict);

    BorrowRecord duplicate = *borrowed.value;
    duplicate.recordId = ds.nextBorrowRecordId();
    duplicate.borrowerProjectId = "P03";
    duplicate.borrowerPersonId = "U03";
    CHECK(duplicate.recordId == "BR0002");
    CHECK(ds.addBorrowRecord(duplicate).code == ErrorCode::Conflict);

    CHECK(ds.updateDevice({"EQ-001", "数字示波器Pro", "DS1102Z", "P01", "2024-01-10", "实验室301",
                           DeviceStatus::Repairing}).ok());
    CHECK(ds.getDevice("EQ-001").value->name == "数字示波器Pro");
    CHECK(ds.getDevice("EQ-001").value->status == DeviceStatus::Borrowed);
    CHECK(ds.updateDevice({"EQ-001", "数字示波器Pro", "DS1102Z", "P02", "2024-01-10", "实验室301",
                           DeviceStatus::Available}).code == ErrorCode::Conflict);
    CHECK(ds.getDevice("EQ-001").value->ownerProjectId == "P01");

    auto stats = svc.statistics(today);
    CHECK(stats.size() == 3);
    CHECK(stats[0].projectId == "P01" && stats[0].owned == 2 && stats[0].borrowedIn == 0 &&
          stats[0].lentOut == 1 && stats[0].overdueIn == 0 && stats[0].overdueOut == 1);
    CHECK(stats[1].projectId == "P02" && stats[1].owned == 1 && stats[1].borrowedIn == 1 &&
          stats[1].lentOut == 0 && stats[1].overdueIn == 1 && stats[1].overdueOut == 0);
    CHECK(stats[2].projectId == "P03" && stats[2].owned == 0 && stats[2].borrowedIn == 0 &&
          stats[2].lentOut == 0 && stats[2].overdueIn == 0 && stats[2].overdueOut == 0);

    CHECK(svc.listOverdue(today).size() == 1 && svc.listOverdue(today)[0].recordId == "BR0001");
    CHECK(svc.listOverdue(due).empty());

    auto views = ds.queryDevices(DeviceQuery{});
    CHECK(views.size() == 3);
    CHECK(views[0].device.deviceId == "EQ-001" && views[1].device.deviceId == "EQ-002" &&
          views[2].device.deviceId == "EQ-003");
    CHECK(views[0].ownerProjectName == "智能感知");
    CHECK(views[0].activeBorrow && views[0].activeBorrow->recordId == "BR0001");
    CHECK(views[0].borrowerProjectName == "机器人控制" && views[0].borrowerPersonName == "李四");
    CHECK(views[0].currentLocation == "借至 机器人控制");
    CHECK(!views[1].activeBorrow && views[1].borrowerProjectName.empty() &&
          views[1].borrowerPersonName.empty() && views[1].currentLocation == "实验室302");
    CHECK(views[2].device.status == DeviceStatus::Repairing && views[2].currentLocation == "实验室303");

    DeviceQuery q;
    q.projectId = "P02";
    auto rows = ds.queryDevices(q);
    CHECK(rows.size() == 2 && rows[0].device.deviceId == "EQ-001" && rows[1].device.deviceId == "EQ-002");
    q = DeviceQuery{};
    q.projectId = "P01";
    rows = ds.queryDevices(q);
    CHECK(rows.size() == 2 && rows[0].device.deviceId == "EQ-001" && rows[1].device.deviceId == "EQ-003");
    q = DeviceQuery{};
    q.keyword = "ds1102";
    rows = ds.queryDevices(q);
    CHECK(rows.size() == 1 && rows[0].device.deviceId == "EQ-001");
    q = DeviceQuery{};
    q.keyword = " eq-001 ";
    CHECK(ds.queryDevices(q).size() == 1);
    q = DeviceQuery{};
    q.status = DeviceStatus::Repairing;
    rows = ds.queryDevices(q);
    CHECK(rows.size() == 1 && rows[0].device.deviceId == "EQ-003");
    q = DeviceQuery{};
    q.borrowerKeyword = "李四";
    rows = ds.queryDevices(q);
    CHECK(rows.size() == 1 && rows[0].device.deviceId == "EQ-001");
    q.borrowerKeyword = "u02";
    CHECK(ds.queryDevices(q).size() == 1);
    q.borrowerKeyword = "张三";
    CHECK(ds.queryDevices(q).empty());
    q = DeviceQuery{};
    q.projectId = "P01";
    q.status = DeviceStatus::Available;
    CHECK(ds.queryDevices(q).empty());

    auto returned = svc.returnDevice({"BR0001", today, ReturnCondition::Normal, "完好归还"});
    CHECK(returned.ok());
    CHECK(returned.value && returned.value->status == BorrowStatus::Returned &&
          returned.value->actualReturnDate == today &&
          returned.value->returnCondition == ReturnCondition::Normal);
    CHECK(ds.getDevice("EQ-001").value->status == DeviceStatus::Available);
    CHECK(svc.returnDevice({"BR0001", today, ReturnCondition::Normal, ""}).code == ErrorCode::Conflict);
    CHECK(svc.returnDevice({"BR9999", today, ReturnCondition::Normal, ""}).code == ErrorCode::NotFound);
    CHECK(svc.listOverdue(today).empty());

    auto second = svc.borrowDevice({"EQ-001", "P03", "U03", today, shiftDays(today, 3)});
    CHECK(second.ok() && second.value && second.value->recordId == "BR0002");
    auto damaged = svc.returnDevice({"BR0002", today, ReturnCondition::Damaged, "镜头损坏"});
    CHECK(damaged.ok());
    CHECK(damaged.value && damaged.value->returnCondition == ReturnCondition::Damaged &&
          damaged.value->status == BorrowStatus::Returned);
    CHECK(ds.getDevice("EQ-001").value->status == DeviceStatus::Repairing);
    CHECK(svc.checkBorrow({"EQ-001", "P02", "U02", today, shiftDays(today, 2)}).code == ErrorCode::Conflict);

    auto third = svc.borrowDevice({"EQ-002", "P01", "U01", shiftDays(today, -1), today});
    CHECK(third.ok() && third.value && third.value->recordId == "BR0003");
    CHECK(svc.listOverdue(today).empty());
    auto lost = svc.returnDevice({"BR0003", today, ReturnCondition::Lost, "遗失"});
    CHECK(lost.ok());
    CHECK(lost.value && lost.value->returnCondition == ReturnCondition::Lost &&
          lost.value->status == BorrowStatus::Returned);
    CHECK(ds.getDevice("EQ-002").value->status == DeviceStatus::Scrapped);

    auto finalStats = svc.statistics(today);
    CHECK(finalStats.size() == 3);
    CHECK(finalStats[0].owned == 2 && finalStats[0].borrowedIn == 0 && finalStats[0].lentOut == 0 &&
          finalStats[0].overdueIn == 0 && finalStats[0].overdueOut == 0);
    CHECK(finalStats[1].owned == 1 && finalStats[1].borrowedIn == 0 && finalStats[1].lentOut == 0);
    CHECK(svc.listRecords().size() == 3);
    CHECK(svc.listRecords("P01", BorrowStatus::Returned).size() == 3);
    CHECK(svc.listRecords("P02", BorrowStatus::Borrowing).empty());

    auto after = ds.queryDevices(DeviceQuery{});
    CHECK(after.size() == 3);
    CHECK(!after[0].activeBorrow && !after[1].activeBorrow && !after[2].activeBorrow);
    CHECK(after[0].currentLocation == "实验室301" && after[1].currentLocation == "实验室302");
    CHECK(after[0].device.status == DeviceStatus::Repairing && after[1].device.status == DeviceStatus::Scrapped);
}

static void testRecordValidation() {
    DataService ds;
    CHECK(ds.addProject({"P01", "项目一", "", ""}).ok());
    CHECK(ds.addProject({"P02", "项目二", "", ""}).ok());
    CHECK(ds.addPerson({"U01", "甲", "P01", "", ""}).ok());
    CHECK(ds.addPerson({"U02", "乙", "P02", "", ""}).ok());
    CHECK(ds.addDevice({"D1", "设备一", "", "P01", "", "", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D2", "设备二", "", "P01", "", "", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D3", "设备三", "", "P01", "", "", DeviceStatus::Available}).ok());
    CHECK(ds.addDevice({"D4", "设备四", "", "P01", "", "", DeviceStatus::Available}).ok());

    CHECK(ds.nextBorrowRecordId() == "BR0001");
    BorrowRecord record{"RX1", "D1", "P01", "P02", "U02", "2025-01-10", "2025-01-20", "",
                        BorrowStatus::Borrowing, ReturnCondition::NotReturned, ""};
    CHECK(ds.addBorrowRecord(record).ok());
    CHECK(ds.nextBorrowRecordId() == "BR0001");
    CHECK(ds.addBorrowRecord(record).code == ErrorCode::DuplicateId);

    BorrowRecord bad = record;
    bad.recordId = "BR0009";
    bad.deviceId = "";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::InvalidArgument);
    bad = record; bad.recordId = "BR0009"; bad.deviceId = "D404";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::ReferentialError);
    bad = record; bad.recordId = "BR0009"; bad.lenderProjectId = "P02";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::ReferentialError);
    bad = record; bad.recordId = "BR0009"; bad.borrowerProjectId = "P404";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::ReferentialError);
    bad = record; bad.recordId = "BR0009"; bad.borrowerPersonId = "U01";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::ReferentialError);
    bad = record; bad.recordId = "BR0009"; bad.borrowerPersonId = "U404";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::ReferentialError);
    bad = record; bad.recordId = "BR0009"; bad.expectedReturnDate = "2025-02-30";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::InvalidArgument);
    bad = record; bad.recordId = "BR0009"; bad.status = BorrowStatus::Returned;
    bad.actualReturnDate = "2025-01-15"; bad.returnCondition = ReturnCondition::Normal;
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::InvalidArgument);
    bad = record; bad.recordId = "BR0009"; bad.actualReturnDate = "2025-01-15";
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::InvalidArgument);
    bad = record; bad.recordId = "BR0009"; bad.returnCondition = ReturnCondition::Normal;
    CHECK(ds.addBorrowRecord(bad).code == ErrorCode::InvalidArgument);

    bad = record;
    bad.recordId = "BR0009";
    bad.deviceId = "D2";
    CHECK(ds.addBorrowRecord(bad).ok());
    CHECK(ds.nextBorrowRecordId() == "BR0010");
    CHECK(ds.listActiveBorrowRecords().size() == 2);

    BorrowRecord missing = record;
    missing.recordId = "NOPE";
    CHECK(ds.updateBorrowRecord(missing).code == ErrorCode::NotFound);
    BorrowRecord mod = record;
    mod.deviceId = "D2";
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::InvalidArgument);
    mod = record; mod.status = BorrowStatus::Returned; mod.actualReturnDate = ""; mod.returnCondition = ReturnCondition::Normal;
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::InvalidArgument);
    mod = record; mod.status = BorrowStatus::Returned; mod.actualReturnDate = "2025-01-15"; mod.returnCondition = ReturnCondition::NotReturned;
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::InvalidArgument);
    mod = record; mod.status = BorrowStatus::Returned; mod.actualReturnDate = "2025-02-30"; mod.returnCondition = ReturnCondition::Normal;
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::InvalidArgument);
    mod = record; mod.borrowerPersonId = "U01";
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::ReferentialError);
    mod = record; mod.status = static_cast<BorrowStatus>(9);
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::InvalidArgument);
    mod = record; mod.borrowerProjectId = "P404";
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::ReferentialError);
    mod = record; mod.status = BorrowStatus::Returned; mod.actualReturnDate = "2025-01-15";
    mod.returnCondition = ReturnCondition::Normal; mod.returnRemark = "已归还";
    CHECK(ds.updateBorrowRecord(mod).ok());
    CHECK(ds.getBorrowRecord("RX1").value->status == BorrowStatus::Returned);
    CHECK(ds.getBorrowRecord("RX1").value->returnRemark == "已归还");

    BorrowRecord activeOnD2 = *ds.getBorrowRecord("BR0009").value;
    activeOnD2.returnRemark = "仍然在借";
    CHECK(ds.updateBorrowRecord(activeOnD2).ok());

    BorrowRecord newOnD1 = record;
    newOnD1.recordId = ds.nextBorrowRecordId();
    CHECK(newOnD1.recordId == "BR0010");
    CHECK(ds.addBorrowRecord(newOnD1).ok());
    mod = record; // 把 RX1 改回借用中，但 D1 已有 BR0010
    CHECK(ds.updateBorrowRecord(mod).code == ErrorCode::Conflict);

    BorrowRecord high = record;
    high.recordId = "BR9999";
    high.deviceId = "D3";
    CHECK(ds.addBorrowRecord(high).ok());
    CHECK(ds.nextBorrowRecordId() == "BR10000");
    BorrowRecord odd = record;
    odd.recordId = "BR-1054";
    odd.deviceId = "D4";
    CHECK(ds.addBorrowRecord(odd).ok());
    CHECK(ds.nextBorrowRecordId() == "BR10000");
    CHECK(ds.listBorrowRecordsByDevice("D404").empty());
    CHECK(ds.listBorrowRecordsByDevice("D1").size() == 2);
    CHECK(ds.listActiveBorrowRecords().size() == 4);
}

static void testPersistence(const string& base) {
    const string dir = base + "/data/nested";
    {
        DataService ds;
        CHECK(ds.addProject({"P10", "项目,一\"组\"\n第二行", "", "  描述首尾空格  "}).ok());
        CHECK(ds.addProject({"P11", "机器人控制", "", ""}).ok());
        CHECK(ds.addPerson({"U10", "人员,甲", "P10", "研究员,\"骨干\"", "021-12345678"}).ok());
        CHECK(ds.addPerson({"U11", "人员乙", "P11", "研究员", ""}).ok());
        CHECK(ds.updateProject({"P10", "项目,一\"组\"\n第二行", "U10", "  描述首尾空格  "}).ok());
        CHECK(ds.addDevice({"EQ-S1", "设备 \"A\",型", "M,1\nX", "P10", "2024-02-29",
                            " 实验室 99 ", DeviceStatus::Available}).ok());
        BorrowService svc(ds);
        const string today = dateutil::today();
        auto borrowed = svc.borrowDevice({"EQ-S1", "P11", "U11", today, shiftDays(today, 2)});
        CHECK(borrowed.ok());
        auto returned = svc.returnDevice({borrowed.value->recordId, today, ReturnCondition::Normal,
                                           "备注,含\"引号\"\n和换行"});
        CHECK(returned.ok());
        CHECK(ds.saveAll(dir).ok());

        const string projectText = readText(dir + "/projects.csv");
        CHECK(projectText.size() > 3);
        CHECK(static_cast<unsigned char>(projectText[0]) == 0xEF &&
              static_cast<unsigned char>(projectText[1]) == 0xBB &&
              static_cast<unsigned char>(projectText[2]) == 0xBF);
        CHECK(projectText.find("项目编号,项目名称,负责人编号,项目简介") != string::npos);
        CHECK(projectText.find("\"项目,一\"\"组\"\"\n第二行\"") != string::npos);
        CHECK(projectText.find("\"  描述首尾空格  \"") != string::npos);

        DataService reloaded;
        CHECK(reloaded.loadAll(dir).ok());
        CHECK(reloaded.listProjects().size() == 2);
        CHECK(reloaded.listPersons().size() == 2);
        CHECK(reloaded.listDevices().size() == 1);
        CHECK(reloaded.listBorrowRecords().size() == 1);
        auto project = reloaded.getProject("P10");
        CHECK(project.ok() && project.value->name == "项目,一\"组\"\n第二行" &&
              project.value->description == "  描述首尾空格  " && project.value->leaderId == "U10");
        auto person = reloaded.getPerson("U10");
        CHECK(person.ok() && person.value->role == "研究员,\"骨干\"" &&
              person.value->phone == "021-12345678");
        auto device = reloaded.getDevice("EQ-S1");
        CHECK(device.ok() && device.value->model == "M,1\nX" &&
              device.value->location == " 实验室 99 " && device.value->purchaseDate == "2024-02-29" &&
              device.value->status == DeviceStatus::Available);
        auto record = reloaded.getBorrowRecord("BR0001");
        CHECK(record.ok() && record.value->returnRemark == "备注,含\"引号\"\n和换行" &&
              record.value->status == BorrowStatus::Returned &&
              record.value->returnCondition == ReturnCondition::Normal);
        CHECK(reloaded.getProject("P11").ok());
    }

    {
        DataService ds;
        CHECK(ds.addProject({"P99", "临时", "", ""}).ok());
        CHECK(ds.loadAll(base + "/not_created_anywhere").ok());
        CHECK(ds.listProjects().empty());
    }

    {
        DataService ds;
        CHECK(ds.loadAll(dir).ok());
        const size_t before = ds.listProjects().size();
        const string original = readText(dir + "/projects.csv");
        CHECK(writeText(dir + "/projects.csv", original + ",,,\r\n"));
        auto status = ds.loadAll(dir);
        CHECK(status.code == ErrorCode::ParseError);
        CHECK(ds.listProjects().size() == before);
        CHECK(writeText(dir + "/projects.csv", original));
        CHECK(ds.loadAll(dir).ok());

        const string badDir = base + "/bad";
        CHECK(ds.saveAll(badDir).ok());
        CHECK(writeText(badDir + "/projects.csv",
                        "项目编号,项目名称,负责人编号,项目简介\r\nP1,\"未闭合,,\r\n"));
        DataService bad;
        CHECK(bad.loadAll(badDir).code == ErrorCode::ParseError);
        CHECK(ds.saveAll(badDir).ok());
        CHECK(writeText(badDir + "/projects.csv",
                        "wrong,header\r\nP1,名称,,\r\n"));
        CHECK(bad.loadAll(badDir).code == ErrorCode::ParseError);
        CHECK(ds.saveAll(badDir).ok());
        CHECK(writeText(badDir + "/devices.csv",
                        "设备编号,设备名称,型号,归属项目编号,购置日期,存放位置,状态\r\n"
                        "EQ-X,设备,型号,P10,2024-01-01,地点,Unknown\r\n"));
        CHECK(bad.loadAll(badDir).code == ErrorCode::ParseError);
        CHECK(ds.saveAll(badDir).ok());
        CHECK(writeText(badDir + "/persons.csv",
                        "人员编号,姓名,所属项目编号,职务,联系电话\r\n"
                        "U-Z,孤立,不存在的项目,,\r\n"));
        CHECK(bad.loadAll(badDir).code == ErrorCode::ParseError);

        CHECK(ds.saveAll(badDir).ok());
        std::remove((badDir + "/devices.csv").c_str());
        DataService partial;
        CHECK(partial.loadAll(badDir).ok());
        CHECK(partial.listDevices().empty());
        CHECK(partial.listProjects().size() == 2);
        CHECK(partial.listBorrowRecords().size() == 1);

        CHECK(ds.saveAll(base).ok());
        const string blocker = base + "/not_a_directory";
        CHECK(writeText(blocker, "x"));
        CHECK(ds.saveAll(blocker).code == ErrorCode::IoError);
        CHECK(ds.loadAll(blocker).code == ErrorCode::IoError);
    }
}

int main(int argc, char** argv) {
    const string base = argc > 1 ? argv[1] : "tests/_tmp_core";
    testUtilities();
    testCrudAndQueries();
    testBorrowIntegration();
    testRecordValidation();
    testPersistence(base);
    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}

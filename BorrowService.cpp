#include "BorrowService.h"
#include <fstream>
#include <initializer_list>
#include <unordered_map>

namespace lab {
namespace {
using Reply = Result<BorrowRecord>;
using std::string;

Status invalid(const string& message) {
    return Status::failure(ErrorCode::InvalidArgument, message);
}

bool overdue(const BorrowRecord& r, const string& today) {
    return r.status == BorrowStatus::Borrowing && r.expectedReturnDate < today;
}

// DataService 无删除记录接口，先改状态，写记录失败时恢复原状态。
Reply rollback(DataService& data, const Device& before, ErrorCode code, const string& msg) {
    auto restored = data.setDeviceStatus(before.deviceId, before.status);
    if (!restored.ok())
        return Reply::failure(ErrorCode::InternalError,
            msg + "；设备状态恢复失败，请核对设备 " + before.deviceId + " " + restored.message);
    return Reply::failure(code, msg);
}

class Csv {
    std::ofstream file;
public:
    explicit Csv(const string& path) : file(path, std::ios::binary | std::ios::trunc) {
        file << "\xEF\xBB\xBF";
    }
    void row(std::initializer_list<string> cells) {
        bool first = true;
        for (const auto& cell : cells) {
            if (!first) file << ',';
            first = false;
            file << '"';
            auto pos = cell.find_first_not_of(' ');
            if (pos != string::npos && string("=+-@\t\r\n").find(cell[pos]) != string::npos)
                file << '\'';
            for (char c : cell) {
                if (c == '"') file << '"';
                file << c;
            }
            file << '"';
        }
        file << "\r\n";
    }
    Status finish() {
        file.close();
        return file.fail() ? Status::failure(ErrorCode::IoError, "CSV 写入失败，请检查路径和文件权限")
                           : Status::success();
    }
};
} // namespace

Status BorrowService::checkBorrow(const BorrowRequest& q) const {
    if (q.deviceId.empty() || q.borrowerProjectId.empty() || q.borrowerPersonId.empty())
        return invalid("请选择设备、借入项目和借用人");
    if (!dateutil::isValid(q.borrowDate) || !dateutil::isValid(q.expectedReturnDate)
        || q.expectedReturnDate < q.borrowDate || q.borrowDate > dateutil::today())
        return invalid("借用日期不得晚于今天，预计归还日期不得早于借用日期");

    auto device = data_.getDevice(q.deviceId);
    if (!device.ok()) return Status::failure(device.code, device.message);
    const auto& d = *device.value;
    if (d.status != DeviceStatus::Available)
        return Status::failure(ErrorCode::Conflict, "设备当前不可借用");
    if (q.borrowDate < d.purchaseDate) return invalid("借用日期早于购置日期");
    if (d.ownerProjectId == q.borrowerProjectId) return invalid("借入和借出项目不能相同");
    for (const auto& id : {d.ownerProjectId, q.borrowerProjectId}) {
        auto p = data_.getProject(id);
        if (!p.ok()) return Status::failure(p.code, p.message);
    }
    auto person = data_.getPerson(q.borrowerPersonId);
    if (!person.ok()) return Status::failure(person.code, person.message);
    if (person.value->projectId != q.borrowerProjectId)
        return Status::failure(ErrorCode::ReferentialError, "借用人不属于借入项目");
    for (const auto& r : data_.listBorrowRecordsByDevice(q.deviceId)) {
        if (r.status == BorrowStatus::Borrowing || r.actualReturnDate > q.borrowDate)
            return Status::failure(ErrorCode::Conflict, "设备尚未归还或与已有借用时间冲突");
    }
    return Status::success();
}

Reply BorrowService::borrowDevice(const BorrowRequest& q) {
    auto check = checkBorrow(q);
    if (!check.ok()) return Reply::failure(check.code, check.message);
    auto device = data_.getDevice(q.deviceId);
    if (!device.ok()) return Reply::failure(device.code, device.message);
    BorrowRecord r;
    r.recordId = data_.nextBorrowRecordId();
    r.deviceId = q.deviceId;
    r.lenderProjectId = device.value->ownerProjectId;
    r.borrowerProjectId = q.borrowerProjectId;
    r.borrowerPersonId = q.borrowerPersonId;
    r.borrowDate = q.borrowDate;
    r.expectedReturnDate = q.expectedReturnDate;
    auto changed = data_.setDeviceStatus(r.deviceId, DeviceStatus::Borrowed);
    if (!changed.ok()) return Reply::failure(changed.code, changed.message);
    auto saved = data_.addBorrowRecord(r);
    if (!saved.ok()) return rollback(data_, *device.value, saved.code, saved.message);
    return saved;
}

Reply BorrowService::returnDevice(const ReturnRequest& q) {
    auto result = data_.getBorrowRecord(q.recordId);
    if (!result.ok()) return result;
    auto& r = *result.value;
    if (r.status != BorrowStatus::Borrowing)
        return Reply::failure(ErrorCode::Conflict, "该记录已归还");
    if (!dateutil::isValid(q.actualReturnDate) || q.actualReturnDate < r.borrowDate
        || q.actualReturnDate > dateutil::today())
        return Reply::failure(ErrorCode::InvalidArgument, "归还日期应在借用日期至今天之间");

    DeviceStatus next;
    switch (q.condition) {
        case ReturnCondition::Normal: next = DeviceStatus::Available; break;
        case ReturnCondition::Damaged: next = DeviceStatus::Repairing; break;
        case ReturnCondition::Lost: next = DeviceStatus::Scrapped; break;
        default: return Reply::failure(ErrorCode::InvalidArgument, "请选择有效的归还情况");
    }
    auto device = data_.getDevice(r.deviceId);
    if (!device.ok()) return Reply::failure(device.code, device.message);
    if (device.value->status != DeviceStatus::Borrowed)
        return Reply::failure(ErrorCode::Conflict, "设备状态与借用记录不一致");
    r.actualReturnDate = q.actualReturnDate;
    r.returnCondition = q.condition;
    r.returnRemark = q.remark;
    r.status = BorrowStatus::Returned;
    auto changed = data_.setDeviceStatus(r.deviceId, next);
    if (!changed.ok()) return Reply::failure(changed.code, changed.message);
    auto saved = data_.updateBorrowRecord(r);
    if (!saved.ok()) return rollback(data_, *device.value, saved.code, saved.message);
    return result;
}

std::vector<BorrowRecord> BorrowService::listRecords(
    const string& id, std::optional<BorrowStatus> status) const {
    std::vector<BorrowRecord> rows;
    for (const auto& r : data_.listBorrowRecords()) {
        if (!id.empty() && r.lenderProjectId != id && r.borrowerProjectId != id) continue;
        if (!status || r.status == *status) rows.push_back(r);
    }
    return rows;
}

std::vector<BorrowRecord> BorrowService::listOverdue(const string& today) const {
    std::vector<BorrowRecord> rows;
    for (const auto& r : data_.listActiveBorrowRecords())
        if (overdue(r, today)) rows.push_back(r);
    return rows;
}

std::vector<ProjectStats> BorrowService::statistics(const string& today) const {
    std::vector<ProjectStats> rows;
    std::unordered_map<string, std::size_t> index;
    for (const auto& p : data_.listProjects()) {
        index.emplace(p.projectId, rows.size());
        rows.push_back({p.projectId, p.name});
    }
    for (const auto& d : data_.listDevices()) {
        auto it = index.find(d.ownerProjectId);
        if (it != index.end()) ++rows[it->second].owned;
    }
    for (const auto& r : data_.listActiveBorrowRecords()) {
        if (r.status != BorrowStatus::Borrowing) continue;
        auto in = index.find(r.borrowerProjectId), out = index.find(r.lenderProjectId);
        if (in != index.end()) {
            ++rows[in->second].borrowedIn;
            if (overdue(r, today)) ++rows[in->second].overdueIn;
        }
        if (out != index.end()) {
            ++rows[out->second].lentOut;
            if (overdue(r, today)) ++rows[out->second].overdueOut;
        }
    }
    return rows;
}

Status BorrowService::exportDevicesCsv(const string& path, const string& id) const {
    Csv file(path);
    file.row({"设备编号","设备名称","型号","归属项目编号","归属项目","购置日期","存放位置",
              "状态","当前使用项目","借用人","当前位置","预计归还日期"});
    for (const auto& v : data_.queryDevices(DeviceQuery{})) {
        const auto& d = v.device;
        const auto& r = v.activeBorrow;
        if (!id.empty() && d.ownerProjectId != id && (!r || r->borrowerProjectId != id)) continue;
        file.row({d.deviceId,d.name,d.model,d.ownerProjectId,v.ownerProjectName,d.purchaseDate,
                  d.location,toLabel(d.status),r ? v.borrowerProjectName : v.ownerProjectName,
                  v.borrowerPersonName,v.currentLocation,r ? r->expectedReturnDate : ""});
    }
    return file.finish();
}

Status BorrowService::exportRecordsCsv(const string& path, const string& id) const {
    Csv file(path);
    file.row({"记录编号","设备编号","出借项目编号","借入项目编号","借用人编号","借用日期",
              "预计归还日期","实际归还日期","状态","归还情况","归还备注","逾期未还"});
    const auto today = dateutil::today();
    for (const auto& r : listRecords(id))
        file.row({r.recordId,r.deviceId,r.lenderProjectId,r.borrowerProjectId,r.borrowerPersonId,
                  r.borrowDate,r.expectedReturnDate,r.actualReturnDate,toLabel(r.status),
                  toLabel(r.returnCondition),r.returnRemark,overdue(r,today) ? "是" : "否"});
    return file.finish();
}

} // namespace lab

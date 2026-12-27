#pragma once
#include "DataService.h"
#include <cstddef>

namespace lab {

// 日期统一为 YYYY-MM-DD。出借方从设备归属项目读取。
struct BorrowRequest {
    std::string deviceId;
    std::string borrowerProjectId;
    std::string borrowerPersonId;
    std::string borrowDate;
    std::string expectedReturnDate;
};

struct ReturnRequest {
    std::string recordId;
    std::string actualReturnDate;
    ReturnCondition condition = ReturnCondition::Normal;
    std::string remark;
};

struct ProjectStats {
    std::string projectId;
    std::string projectName;
    std::size_t owned = 0;
    std::size_t borrowedIn = 0;
    std::size_t lentOut = 0;
    std::size_t overdueIn = 0;   // 本项目应归还
    std::size_t overdueOut = 0;  // 本项目待收回
};

class BorrowService {
public:
    // 与 A 的界面共用同一个 DataService，数据对象须先创建、后销毁。
    explicit BorrowService(DataService& data) : data_(data) {}

    Status checkBorrow(const BorrowRequest& request) const;
    // 借还自动同步设备状态。成功后由主程序统一调用 saveAll。
    Result<BorrowRecord> borrowDevice(const BorrowRequest& request);
    // 正常归还恢复可用，损坏转维修，丢失暂按报废停用。
    Result<BorrowRecord> returnDevice(const ReturnRequest& request);

    // 项目编号为空时查询全部，否则匹配借入方或借出方。
    std::vector<BorrowRecord> listRecords(
        const std::string& projectId = {},
        std::optional<BorrowStatus> status = std::nullopt) const;

    // 到期当天不算逾期。today 只用于判断当前未归还记录是否超期。
    std::vector<BorrowRecord> listOverdue(
        const std::string& today = dateutil::today()) const;
    std::vector<ProjectStats> statistics(
        const std::string& today = dateutil::today()) const;

    // UTF-8 BOM CSV，覆盖指定文件。空项目编号表示全部项目。
    Status exportDevicesCsv(const std::string& path,
                            const std::string& projectId = {}) const;
    Status exportRecordsCsv(const std::string& path,
                            const std::string& projectId = {}) const;

private:
    DataService& data_;
};

} // namespace lab

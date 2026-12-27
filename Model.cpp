#include "Model.h"

namespace lab {

const char* toToken(DeviceStatus status) {
    switch (status) {
        case DeviceStatus::Available: return "Available";
        case DeviceStatus::Borrowed: return "Borrowed";
        case DeviceStatus::Repairing: return "Repairing";
        case DeviceStatus::Scrapped: return "Scrapped";
    }
    return "";
}

std::optional<DeviceStatus> parseDeviceStatus(const std::string& token) {
    if (token == "Available") return DeviceStatus::Available;
    if (token == "Borrowed") return DeviceStatus::Borrowed;
    if (token == "Repairing") return DeviceStatus::Repairing;
    if (token == "Scrapped") return DeviceStatus::Scrapped;
    return std::nullopt;
}

const char* toLabel(DeviceStatus status) {
    switch (status) {
        case DeviceStatus::Available: return "可借用";
        case DeviceStatus::Borrowed: return "借出中";
        case DeviceStatus::Repairing: return "维修中";
        case DeviceStatus::Scrapped: return "已报废";
    }
    return "未知状态";
}

const char* toToken(BorrowStatus status) {
    switch (status) {
        case BorrowStatus::Borrowing: return "Borrowing";
        case BorrowStatus::Returned: return "Returned";
    }
    return "";
}

std::optional<BorrowStatus> parseBorrowStatus(const std::string& token) {
    if (token == "Borrowing") return BorrowStatus::Borrowing;
    if (token == "Returned") return BorrowStatus::Returned;
    return std::nullopt;
}

const char* toLabel(BorrowStatus status) {
    switch (status) {
        case BorrowStatus::Borrowing: return "借用中";
        case BorrowStatus::Returned: return "已归还";
    }
    return "未知状态";
}

const char* toToken(ReturnCondition condition) {
    switch (condition) {
        case ReturnCondition::NotReturned: return "NotReturned";
        case ReturnCondition::Normal: return "Normal";
        case ReturnCondition::Damaged: return "Damaged";
        case ReturnCondition::Lost: return "Lost";
    }
    return "";
}

std::optional<ReturnCondition> parseReturnCondition(const std::string& token) {
    if (token == "NotReturned") return ReturnCondition::NotReturned;
    if (token == "Normal") return ReturnCondition::Normal;
    if (token == "Damaged") return ReturnCondition::Damaged;
    if (token == "Lost") return ReturnCondition::Lost;
    return std::nullopt;
}

const char* toLabel(ReturnCondition condition) {
    switch (condition) {
        case ReturnCondition::NotReturned: return "未归还";
        case ReturnCondition::Normal: return "正常";
        case ReturnCondition::Damaged: return "损坏";
        case ReturnCondition::Lost: return "丢失";
    }
    return "未知情况";
}

} // namespace lab

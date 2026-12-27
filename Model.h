#pragma once

#include <optional>
#include <string>

namespace lab {

enum class DeviceStatus {
    Available = 0,
    Borrowed,
    Repairing,
    Scrapped
};

enum class BorrowStatus {
    Borrowing = 0,
    Returned
};

enum class ReturnCondition {
    NotReturned = 0,
    Normal,
    Damaged,
    Lost
};

const char* toToken(DeviceStatus status);
std::optional<DeviceStatus> parseDeviceStatus(const std::string& token);
const char* toLabel(DeviceStatus status);

const char* toToken(BorrowStatus status);
std::optional<BorrowStatus> parseBorrowStatus(const std::string& token);
const char* toLabel(BorrowStatus status);

const char* toToken(ReturnCondition condition);
std::optional<ReturnCondition> parseReturnCondition(const std::string& token);
const char* toLabel(ReturnCondition condition);

struct Project {
    std::string projectId;
    std::string name;
    std::string leaderId;
    std::string description;
};

struct Person {
    std::string personId;
    std::string name;
    std::string projectId;
    std::string role;
    std::string phone;
};

struct Device {
    std::string deviceId;
    std::string name;
    std::string model;
    std::string ownerProjectId;
    std::string purchaseDate;
    std::string location;
    DeviceStatus status = DeviceStatus::Available;
};

struct BorrowRecord {
    std::string recordId;
    std::string deviceId;
    std::string lenderProjectId;
    std::string borrowerProjectId;
    std::string borrowerPersonId;
    std::string borrowDate;
    std::string expectedReturnDate;
    std::string actualReturnDate;
    BorrowStatus status = BorrowStatus::Borrowing;
    ReturnCondition returnCondition = ReturnCondition::NotReturned;
    std::string returnRemark;
};

}

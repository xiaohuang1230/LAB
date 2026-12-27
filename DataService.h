#pragma once

#include "Common.h"
#include "Model.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace lab {

struct DeviceQuery {
    std::string projectId;
    std::string keyword;
    std::optional<DeviceStatus> status;
    std::string borrowerKeyword;
};

struct DeviceView {
    Device device;
    std::string ownerProjectName;
    std::optional<BorrowRecord> activeBorrow;
    std::string borrowerProjectName;
    std::string borrowerPersonName;
    std::string currentLocation;
};

class DataService {
public:
    DataService();
    ~DataService();
    DataService(const DataService&) = delete;
    DataService& operator=(const DataService&) = delete;

    Result<Project> addProject(const Project& project);
    Status updateProject(const Project& project);
    Result<Project> getProject(const std::string& projectId) const;
    std::vector<Project> listProjects() const;
    std::vector<Project> queryProjects(const std::string& keyword) const;

    Result<Person> addPerson(const Person& person);
    Status updatePerson(const Person& person);
    Result<Person> getPerson(const std::string& personId) const;
    std::vector<Person> listPersons() const;
    std::vector<Person> listPersonsByProject(const std::string& projectId) const;
    std::vector<Person> queryPersons(const std::string& keyword) const;

    Result<Device> addDevice(const Device& device);
    Status updateDevice(const Device& device);
    Result<Device> getDevice(const std::string& deviceId) const;
    std::vector<Device> listDevices() const;
    Status setDeviceStatus(const std::string& deviceId, DeviceStatus status);

    std::vector<DeviceView> queryDevices(const DeviceQuery& query) const;

    std::string nextBorrowRecordId() const;
    Result<BorrowRecord> addBorrowRecord(const BorrowRecord& record);
    Status updateBorrowRecord(const BorrowRecord& record);
    Result<BorrowRecord> getBorrowRecord(const std::string& recordId) const;
    std::vector<BorrowRecord> listBorrowRecords() const;
    std::vector<BorrowRecord> listBorrowRecordsByDevice(const std::string& deviceId) const;
    std::vector<BorrowRecord> listActiveBorrowRecords() const;

    Status loadAll(const std::string& directory);
    Status saveAll(const std::string& directory) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}

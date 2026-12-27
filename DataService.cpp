#include "DataService.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

namespace lab {
namespace {

using std::string;
using std::vector;

// ---------------------------------------------------------------------------
// 路径与文件。对外路径均为 UTF-8；Windows 下转宽字符，避免中文目录乱码。
// ---------------------------------------------------------------------------

struct FileInfo {
    bool exists = false;
    bool directory = false;
};

#if defined(_WIN32)
bool toWide(const string& text, std::wstring& wide) {
    wide.clear();
    if (text.empty()) return true;
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return false;
    wide.resize(static_cast<size_t>(size));
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                               static_cast<int>(text.size()), &wide[0], size) == size;
}

bool inspect(const string& path, FileInfo& info, string& error) {
    info = FileInfo{};
    std::wstring wide;
    if (!toWide(path, wide)) {
        error = "路径不是有效的 UTF-8";
        return false;
    }
    const DWORD attributes = GetFileAttributesW(wide.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND ||
            code == ERROR_INVALID_NAME) {
            return true;
        }
        error = "系统错误码 " + std::to_string(code);
        return false;
    }
    info.exists = true;
    info.directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return true;
}

bool ensureDirWide(const std::wstring& raw, string& error) {
    std::wstring path = raw;
    while (!path.empty() && (path.back() == L'/' || path.back() == L'\\')) path.pop_back();
    if (path.empty()) {
        error = "数据目录不能为空";
        return false;
    }
    DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return true;
        error = "路径已存在但不是目录";
        return false;
    }
    const DWORD code = GetLastError();
    if (code != ERROR_FILE_NOT_FOUND && code != ERROR_PATH_NOT_FOUND) {
        error = "系统错误码 " + std::to_string(code);
        return false;
    }
    const size_t slash = path.find_last_of(L"/\\");
    if (slash != std::wstring::npos) {
        std::wstring parent = path.substr(0, slash);
        while (!parent.empty() && (parent.back() == L'/' || parent.back() == L'\\')) parent.pop_back();
        const bool drive = parent.size() == 2 && parent[1] == L':';
        if (!parent.empty() && !drive) {
            if (!ensureDirWide(parent, error)) return false;
        }
    }
    if (!CreateDirectoryW(path.c_str(), nullptr)) {
        const DWORD createdCode = GetLastError();
        if (createdCode == ERROR_ALREADY_EXISTS) {
            attributes = GetFileAttributesW(path.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES &&
                (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return true;
        }
        error = "创建目录失败（系统错误码 " + std::to_string(createdCode) + "）";
        return false;
    }
    return true;
}

bool ensureDirectory(const string& path, string& error) {
    std::wstring wide;
    if (!toWide(path, wide)) {
        error = "路径不是有效的 UTF-8";
        return false;
    }
    return ensureDirWide(wide, error);
}

FILE* openBinary(const string& path, bool forWrite, string& error) {
    std::wstring wide;
    if (!toWide(path, wide)) {
        error = "路径不是有效的 UTF-8";
        return nullptr;
    }
    FILE* file = _wfopen(wide.c_str(), forWrite ? L"wb" : L"rb");
    if (!file) error = std::strerror(errno);
    return file;
}

bool moveReplacing(const string& from, const string& to, string& error) {
    std::wstring wideFrom, wideTo;
    if (!toWide(from, wideFrom) || !toWide(to, wideTo)) {
        error = "路径不是有效的 UTF-8";
        return false;
    }
    if (!MoveFileExW(wideFrom.c_str(), wideTo.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "重命名失败（系统错误码 " + std::to_string(GetLastError()) + "）";
        return false;
    }
    return true;
}

void removeFile(const string& path) {
    std::wstring wide;
    if (toWide(path, wide)) DeleteFileW(wide.c_str());
}
#else
bool inspect(const string& path, FileInfo& info, string& error) {
    info = FileInfo{};
    struct stat st {};
    if (stat(path.c_str(), &st) != 0) {
        if (errno == ENOENT || errno == ENOTDIR) return true;
        error = std::strerror(errno);
        return false;
    }
    info.exists = true;
    info.directory = S_ISDIR(st.st_mode);
    return true;
}

bool ensureDirectory(const string& raw, string& error) {
    string path = raw;
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    if (path.empty()) {
        error = "数据目录不能为空";
        return false;
    }
    struct stat st {};
    if (stat(path.c_str(), &st) == 0) {
        if (S_ISDIR(st.st_mode)) return true;
        error = "路径已存在但不是目录";
        return false;
    }
    if (errno != ENOENT) {
        error = std::strerror(errno);
        return false;
    }
    const size_t slash = path.find_last_of('/');
    if (slash != string::npos && slash > 0) {
        if (!ensureDirectory(path.substr(0, slash), error)) return false;
    }
    if (mkdir(path.c_str(), 0755) != 0 && errno != EEXIST) {
        error = std::strerror(errno);
        return false;
    }
    return true;
}

FILE* openBinary(const string& path, bool forWrite, string& error) {
    FILE* file = std::fopen(path.c_str(), forWrite ? "wb" : "rb");
    if (!file) error = std::strerror(errno);
    return file;
}

bool moveReplacing(const string& from, const string& to, string& error) {
    if (std::rename(from.c_str(), to.c_str()) != 0) {
        error = std::strerror(errno);
        return false;
    }
    return true;
}

void removeFile(const string& path) { std::remove(path.c_str()); }
#endif

bool readFile(const string& path, string& content, string& error) {
    FILE* file = openBinary(path, false, error);
    if (!file) return false;
    string data;
    char buffer[8192];
    bool ok = true;
    for (;;) {
        const size_t count = std::fread(buffer, 1, sizeof buffer, file);
        if (count > 0) data.append(buffer, count);
        if (count < sizeof buffer) {
            if (std::ferror(file)) {
                error = "读取失败";
                ok = false;
            }
            break;
        }
    }
    if (std::fclose(file) != 0 && ok) {
        error = "关闭文件失败";
        ok = false;
    }
    if (ok) content = std::move(data);
    return ok;
}

bool writeFile(const string& path, const string& content, string& error) {
    FILE* file = openBinary(path, true, error);
    if (!file) return false;
    bool ok = true;
    if (!content.empty() &&
        std::fwrite(content.data(), 1, content.size(), file) != content.size()) {
        error = "写入失败：" + string(std::strerror(errno));
        ok = false;
    }
    if (ok && std::fflush(file) != 0) {
        error = "刷新文件缓冲失败：" + string(std::strerror(errno));
        ok = false;
    }
    if (std::fclose(file) != 0 && ok) {
        error = "关闭文件失败：" + string(std::strerror(errno));
        ok = false;
    }
    return ok;
}

bool isBlank(const string& text) {
    return text.find_first_not_of(" \t\r\n") == string::npos;
}

string joinPath(const string& directory, const string& name) {
    if (directory.empty()) return name;
    if (directory.back() == '/' || directory.back() == '\\') return directory + name;
    return directory + "/" + name;
}

string trimCopy(const string& text) {
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == string::npos) return "";
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

string asciiLower(string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

bool containsFolded(const string& haystack, const string& lowerNeedle) {
    if (lowerNeedle.empty()) return true;
    if (lowerNeedle.size() > haystack.size()) return false;
    for (size_t start = 0; start + lowerNeedle.size() <= haystack.size(); ++start) {
        size_t i = 0;
        for (; i < lowerNeedle.size(); ++i) {
            char c = haystack[start + i];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (c != lowerNeedle[i]) break;
        }
        if (i == lowerNeedle.size()) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// CSV 编解码
// ---------------------------------------------------------------------------

using Row = vector<string>;
using Table = vector<Row>;

string encodeField(const string& field) {
    bool quote = false;
    if (!field.empty()) {
        const char first = field.front();
        const char last = field.back();
        if (first == ' ' || first == '\t' || last == ' ' || last == '\t') quote = true;
    }
    for (char c : field) {
        if (c == ',' || c == '"' || c == '\r' || c == '\n') quote = true;
    }
    if (!quote) return field;
    string out;
    out.reserve(field.size() + 2);
    out.push_back('"');
    for (char c : field) {
        if (c == '"') out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

void appendRow(string& out, const vector<string>& cells) {
    bool first = true;
    for (const string& cell : cells) {
        if (!first) out.push_back(',');
        first = false;
        out += encodeField(cell);
    }
    out += "\r\n";
}

void appendBom(string& out) { out.append("\xEF\xBB\xBF", 3); }

// 解析失败返回 false。支持 UTF-8 BOM、LF/CRLF、带引号字段中的逗号/换行/双写引号。
bool parseCsv(const string& raw, Table& rows, string& error) {
    size_t pos = 0;
    const size_t size = raw.size();
    if (size >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        pos = 3;
    }
    if (pos >= size) {
        error = "文件为空，缺少表头";
        return false;
    }
    rows.clear();
    while (pos < size) {
        Row row;
        for (;;) {
            string field;
            if (pos < size && raw[pos] == '"') {
                ++pos;
                bool closed = false;
                while (pos < size) {
                    const char c = raw[pos++];
                    if (c == '"') {
                        if (pos < size && raw[pos] == '"') {
                            field.push_back('"');
                            ++pos;
                        } else {
                            closed = true;
                            break;
                        }
                    } else {
                        field.push_back(c);
                    }
                }
                if (!closed) {
                    error = "带双引号的字段没有闭合";
                    return false;
                }
                if (pos < size && raw[pos] != ',' && raw[pos] != '\r' && raw[pos] != '\n') {
                    error = "带双引号的字段结束后存在多余字符";
                    return false;
                }
            } else {
                while (pos < size && raw[pos] != ',' && raw[pos] != '\r' && raw[pos] != '\n') {
                    if (raw[pos] == '"') {
                        error = "未加双引号的字段中出现双引号";
                        return false;
                    }
                    field.push_back(raw[pos++]);
                }
            }
            row.push_back(std::move(field));
            if (pos < size && raw[pos] == ',') {
                ++pos;
                continue;
            }
            break;
        }
        rows.push_back(std::move(row));
        if (pos < size && raw[pos] == '\r') {
            ++pos;
            if (pos < size && raw[pos] == '\n') ++pos;
        } else if (pos < size && raw[pos] == '\n') {
            ++pos;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// 内存仓库与各文件表头
// ---------------------------------------------------------------------------

struct DataStore {
    std::map<string, Project> projects;
    std::map<string, Person> persons;
    std::map<string, Device> devices;
    std::map<string, BorrowRecord> records;
};

const vector<string>& projectHeader() {
    static const vector<string> h = {"项目编号", "项目名称", "负责人编号", "项目简介"};
    return h;
}
const vector<string>& personHeader() {
    static const vector<string> h = {"人员编号", "姓名", "所属项目编号", "职务", "联系电话"};
    return h;
}
const vector<string>& deviceHeader() {
    static const vector<string> h = {"设备编号", "设备名称", "型号", "归属项目编号",
                                     "购置日期", "存放位置", "状态"};
    return h;
}
const vector<string>& recordHeader() {
    static const vector<string> h = {"记录编号", "设备编号", "出借方项目编号", "借用方项目编号",
                                     "借用人员编号", "借用日期", "预计归还日期", "实际归还日期",
                                     "状态", "归还情况", "归还备注"};
    return h;
}

string lineWhere(const string& file, size_t dataRowIndex) {
    return file + " 第 " + std::to_string(dataRowIndex + 2) + " 行：";
}

Status readTable(const string& directory, const string& file, const vector<string>& header,
                 Table& rows, bool& present) {
    present = false;
    const string path = joinPath(directory, file);
    FileInfo info;
    string error;
    if (!inspect(path, info, error)) {
        return Status::failure(ErrorCode::IoError, "无法访问数据文件 " + file + "：" + error);
    }
    if (!info.exists) return Status::success();
    if (info.directory) {
        return Status::failure(ErrorCode::IoError, "数据文件路径不是文件：" + path);
    }
    string raw;
    if (!readFile(path, raw, error)) {
        return Status::failure(ErrorCode::IoError, "读取数据文件 " + file + " 失败：" + error);
    }
    Table parsed;
    if (!parseCsv(raw, parsed, error)) {
        return Status::failure(ErrorCode::ParseError, file + " 格式错误：" + error);
    }
    if (parsed.empty()) {
        return Status::failure(ErrorCode::ParseError, file + " 格式错误：缺少表头");
    }
    if (parsed.front() != header) {
        return Status::failure(ErrorCode::ParseError, file + " 表头与当前版本不一致");
    }
    parsed.erase(parsed.begin());
    rows = std::move(parsed);
    present = true;
    return Status::success();
}

bool validDeviceStatus(DeviceStatus status) {
    switch (status) {
        case DeviceStatus::Available:
        case DeviceStatus::Borrowed:
        case DeviceStatus::Repairing:
        case DeviceStatus::Scrapped:
            return true;
    }
    return false;
}

bool validBorrowStatus(BorrowStatus status) {
    return status == BorrowStatus::Borrowing || status == BorrowStatus::Returned;
}

bool validCondition(ReturnCondition condition) {
    switch (condition) {
        case ReturnCondition::NotReturned:
        case ReturnCondition::Normal:
        case ReturnCondition::Damaged:
        case ReturnCondition::Lost:
            return true;
    }
    return false;
}

const BorrowRecord* activeRecordOf(const DataStore& store, const string& deviceId) {
    for (const auto& entry : store.records) {
        const BorrowRecord& record = entry.second;
        if (record.deviceId == deviceId && record.status == BorrowStatus::Borrowing) {
            return &record;
        }
    }
    return nullptr;
}

// 读取四个文件并完成解析、引用与唯一性校验；任一失败时不修改 out。
Status readStore(const string& directory, DataStore& out) {
    if (isBlank(directory)) {
        return Status::failure(ErrorCode::IoError, "数据目录不能为空");
    }
    FileInfo dirInfo;
    string error;
    if (!inspect(directory, dirInfo, error)) {
        return Status::failure(ErrorCode::IoError, "无法访问数据目录 " + directory + "：" + error);
    }
    if (!dirInfo.exists) {
        out = DataStore{};
        return Status::success();
    }
    if (!dirInfo.directory) {
        return Status::failure(ErrorCode::IoError, "数据目录路径不是目录：" + directory);
    }

    DataStore tmp;
    Table rows;
    bool present = false;
    bool projectsPresent = false;
    bool personsPresent = false;
    bool devicesPresent = false;

    // ---------------- 项目 ----------------
    Status status = readTable(directory, "projects.csv", projectHeader(), rows, present);
    if (!status.ok()) return status;
    projectsPresent = present;
    if (present) {
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& row = rows[i];
            const string where = lineWhere("projects.csv", i);
            if (row.size() != projectHeader().size()) {
                return Status::failure(ErrorCode::ParseError, where + "列数不正确");
            }
            if (isBlank(row[0])) return Status::failure(ErrorCode::ParseError, where + "项目编号不能为空");
            if (isBlank(row[1])) return Status::failure(ErrorCode::ParseError, where + "项目名称不能为空");
            Project project{row[0], row[1], row[2], row[3]};
            if (!tmp.projects.emplace(project.projectId, project).second) {
                return Status::failure(ErrorCode::ParseError, where + "项目编号重复：" + project.projectId);
            }
        }
    }

    // ---------------- 人员 ----------------
    status = readTable(directory, "persons.csv", personHeader(), rows, present);
    if (!status.ok()) return status;
    personsPresent = present;
    if (present) {
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& row = rows[i];
            const string where = lineWhere("persons.csv", i);
            if (row.size() != personHeader().size()) {
                return Status::failure(ErrorCode::ParseError, where + "列数不正确");
            }
            if (isBlank(row[0])) return Status::failure(ErrorCode::ParseError, where + "人员编号不能为空");
            if (isBlank(row[1])) return Status::failure(ErrorCode::ParseError, where + "姓名不能为空");
            if (isBlank(row[2])) return Status::failure(ErrorCode::ParseError, where + "所属项目编号不能为空");
            Person person{row[0], row[1], row[2], row[3], row[4]};
            if (!tmp.persons.emplace(person.personId, person).second) {
                return Status::failure(ErrorCode::ParseError, where + "人员编号重复：" + person.personId);
            }
        }
    }

    // ---------------- 设备 ----------------
    status = readTable(directory, "devices.csv", deviceHeader(), rows, present);
    if (!status.ok()) return status;
    devicesPresent = present;
    if (present) {
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& row = rows[i];
            const string where = lineWhere("devices.csv", i);
            if (row.size() != deviceHeader().size()) {
                return Status::failure(ErrorCode::ParseError, where + "列数不正确");
            }
            if (isBlank(row[0])) return Status::failure(ErrorCode::ParseError, where + "设备编号不能为空");
            if (isBlank(row[1])) return Status::failure(ErrorCode::ParseError, where + "设备名称不能为空");
            if (isBlank(row[3])) return Status::failure(ErrorCode::ParseError, where + "归属项目编号不能为空");
            if (!row[4].empty() && !dateutil::isValid(row[4])) {
                return Status::failure(ErrorCode::ParseError, where + "购置日期不合法");
            }
            const auto parsedStatus = parseDeviceStatus(row[6]);
            if (!parsedStatus) {
                return Status::failure(ErrorCode::ParseError, where + "设备状态不合法：" + row[6]);
            }
            Device device{row[0], row[1], row[2], row[3], row[4], row[5], *parsedStatus};
            if (!tmp.devices.emplace(device.deviceId, device).second) {
                return Status::failure(ErrorCode::ParseError, where + "设备编号重复：" + device.deviceId);
            }
        }
    }

    // ---------------- 借用记录 ----------------
    status = readTable(directory, "borrow_records.csv", recordHeader(), rows, present);
    if (!status.ok()) return status;
    if (present) {
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& row = rows[i];
            const string where = lineWhere("borrow_records.csv", i);
            if (row.size() != recordHeader().size()) {
                return Status::failure(ErrorCode::ParseError, where + "列数不正确");
            }
            if (isBlank(row[0]) || isBlank(row[1]) || isBlank(row[2]) || isBlank(row[3]) || isBlank(row[4])) {
                return Status::failure(ErrorCode::ParseError, where + "记录、设备、项目或借用人员编号不能为空");
            }
            if (!dateutil::isValid(row[5]) || !dateutil::isValid(row[6])) {
                return Status::failure(ErrorCode::ParseError, where + "借用日期或预计归还日期不合法");
            }
            const auto parsedBorrowStatus = parseBorrowStatus(row[8]);
            const auto parsedCondition = parseReturnCondition(row[9]);
            if (!parsedBorrowStatus) {
                return Status::failure(ErrorCode::ParseError, where + "借用状态不合法：" + row[8]);
            }
            if (!parsedCondition) {
                return Status::failure(ErrorCode::ParseError, where + "归还情况不合法：" + row[9]);
            }
            const BorrowStatus borrowStatus = *parsedBorrowStatus;
            const ReturnCondition condition = *parsedCondition;
            if (borrowStatus == BorrowStatus::Borrowing) {
                if (!row[7].empty() || condition != ReturnCondition::NotReturned) {
                    return Status::failure(ErrorCode::ParseError,
                                           where + "未归还记录不能填写实际归还日期或归还情况");
                }
            } else {
                if (!dateutil::isValid(row[7]) ||
                    (condition != ReturnCondition::Normal && condition != ReturnCondition::Damaged &&
                     condition != ReturnCondition::Lost)) {
                    return Status::failure(ErrorCode::ParseError,
                                           where + "已归还记录必须填写合法的实际归还日期和归还情况");
                }
            }
            BorrowRecord record{row[0], row[1], row[2], row[3], row[4], row[5], row[6],
                                row[7], borrowStatus, condition, row[10]};
            if (!tmp.records.emplace(record.recordId, record).second) {
                return Status::failure(ErrorCode::ParseError, where + "记录编号重复：" + record.recordId);
            }
        }
    }

    // ---------------- 跨文件引用与一致性 ----------------
    // 某个文件不存在时按“对应部分为空”处理；只有双方文件都存在时才校验跨文件引用，
    // 这样缺一个文件时其余部分仍可加载，也不会把“文件缺失”误报成格式损坏。
    for (const auto& entry : tmp.persons) {
        const Person& person = entry.second;
        if (projectsPresent && tmp.projects.find(person.projectId) == tmp.projects.end()) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：人员 " + person.personId + " 所属项目不存在");
        }
    }
    for (const auto& entry : tmp.projects) {
        const Project& project = entry.second;
        if (project.leaderId.empty()) continue;
        const auto leader = tmp.persons.find(project.leaderId);
        if (personsPresent && (leader == tmp.persons.end() ||
                               leader->second.projectId != project.projectId)) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：项目 " + project.projectId + " 的负责人不存在或不属于本项目");
        }
    }
    for (const auto& entry : tmp.devices) {
        const Device& device = entry.second;
        if (projectsPresent && tmp.projects.find(device.ownerProjectId) == tmp.projects.end()) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：设备 " + device.deviceId + " 的归属项目不存在");
        }
    }
    std::map<string, string> activeDeviceRecord;
    for (const auto& entry : tmp.records) {
        const BorrowRecord& record = entry.second;
        const auto device = tmp.devices.find(record.deviceId);
        if (devicesPresent && device == tmp.devices.end()) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：记录 " + record.recordId + " 的设备不存在");
        }
        if (projectsPresent &&
            (tmp.projects.find(record.lenderProjectId) == tmp.projects.end() ||
             tmp.projects.find(record.borrowerProjectId) == tmp.projects.end())) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：记录 " + record.recordId + " 关联的项目不存在");
        }
        const auto person = tmp.persons.find(record.borrowerPersonId);
        if (personsPresent && (person == tmp.persons.end() ||
                               person->second.projectId != record.borrowerProjectId)) {
            return Status::failure(ErrorCode::ParseError,
                                   "数据文件内容非法：记录 " + record.recordId + " 的借用人员不属于借用方项目");
        }
        if (record.status == BorrowStatus::Borrowing) {
            if (devicesPresent && record.lenderProjectId != device->second.ownerProjectId) {
                return Status::failure(ErrorCode::ParseError,
                                       "数据文件内容非法：未归还记录 " + record.recordId + " 的出借方与设备归属不一致");
            }
            if (!activeDeviceRecord.emplace(record.deviceId, record.recordId).second) {
                return Status::failure(ErrorCode::ParseError,
                                       "数据文件内容非法：设备 " + record.deviceId + " 存在多条未归还记录");
            }
        }
    }

    out = std::move(tmp);
    return Status::success();
}

string serializeProjects(const DataStore& store) {
    string out;
    appendBom(out);
    appendRow(out, projectHeader());
    for (const auto& entry : store.projects) {
        const Project& p = entry.second;
        appendRow(out, {p.projectId, p.name, p.leaderId, p.description});
    }
    return out;
}

string serializePersons(const DataStore& store) {
    string out;
    appendBom(out);
    appendRow(out, personHeader());
    for (const auto& entry : store.persons) {
        const Person& p = entry.second;
        appendRow(out, {p.personId, p.name, p.projectId, p.role, p.phone});
    }
    return out;
}

string serializeDevices(const DataStore& store) {
    string out;
    appendBom(out);
    appendRow(out, deviceHeader());
    for (const auto& entry : store.devices) {
        const Device& d = entry.second;
        appendRow(out, {d.deviceId, d.name, d.model, d.ownerProjectId, d.purchaseDate,
                        d.location, toToken(d.status)});
    }
    return out;
}

string serializeRecords(const DataStore& store) {
    string out;
    appendBom(out);
    appendRow(out, recordHeader());
    for (const auto& entry : store.records) {
        const BorrowRecord& r = entry.second;
        appendRow(out, {r.recordId, r.deviceId, r.lenderProjectId, r.borrowerProjectId,
                        r.borrowerPersonId, r.borrowDate, r.expectedReturnDate, r.actualReturnDate,
                        toToken(r.status), toToken(r.returnCondition), r.returnRemark});
    }
    return out;
}

// 先写四个临时文件，再逐个替换；任何替换失败都恢复原文件，避免留下半套数据。
Status writeStore(const string& directory, const DataStore& store) {
    if (isBlank(directory)) {
        return Status::failure(ErrorCode::IoError, "数据目录不能为空");
    }
    string error;
    if (!ensureDirectory(directory, error)) {
        return Status::failure(ErrorCode::IoError, "无法创建数据目录 " + directory + "：" + error);
    }

    vector<std::pair<string, string>> outputs = {
        {"projects.csv", serializeProjects(store)},
        {"persons.csv", serializePersons(store)},
        {"devices.csv", serializeDevices(store)},
        {"borrow_records.csv", serializeRecords(store)},
    };
    vector<string> tempPaths;
    for (const auto& output : outputs) {
        const string temp = joinPath(directory, output.first + ".tmp");
        if (!writeFile(temp, output.second, error)) {
            removeFile(temp);
            for (const string& written : tempPaths) removeFile(written);
            return Status::failure(ErrorCode::IoError,
                                   "写入 " + output.first + " 失败：" + error);
        }
        tempPaths.push_back(temp);
    }

    struct Backup {
        string backup;
        string original;
    };
    vector<Backup> backups;
    vector<string> freshFiles;
    auto rollback = [&]() {
        for (auto it = freshFiles.rbegin(); it != freshFiles.rend(); ++it) removeFile(*it);
        for (auto it = backups.rbegin(); it != backups.rend(); ++it) {
            removeFile(it->original);
            string ignored;
            moveReplacing(it->backup, it->original, ignored);
        }
        for (const string& temp : tempPaths) removeFile(temp);
    };

    for (size_t i = 0; i < outputs.size(); ++i) {
        const string name = outputs[i].first;
        const string original = joinPath(directory, name);
        const string backup = joinPath(directory, name + ".bak");
        FileInfo info;
        if (!inspect(original, info, error)) {
            rollback();
            return Status::failure(ErrorCode::IoError, "检查 " + name + " 失败：" + error);
        }
        bool backedUp = false;
        if (info.exists) {
            if (info.directory) {
                rollback();
                return Status::failure(ErrorCode::IoError, "数据文件路径不是文件：" + original);
            }
            if (!moveReplacing(original, backup, error)) {
                rollback();
                return Status::failure(ErrorCode::IoError, "备份 " + name + " 失败：" + error);
            }
            backups.push_back({backup, original});
            backedUp = true;
        }
        if (!moveReplacing(tempPaths[i], original, error)) {
            rollback();
            return Status::failure(ErrorCode::IoError, "保存 " + name + " 失败：" + error);
        }
        if (!backedUp) freshFiles.push_back(original);
    }
    for (const Backup& backup : backups) removeFile(backup.backup);
    return Status::success();
}

} // namespace

// ===========================================================================
// DataService
// ===========================================================================

class DataService::Impl {
public:
    DataStore store;
};

DataService::DataService() : impl_(new Impl) {}
DataService::~DataService() = default;

// ------------------------------- 项目管理 ---------------------------------

Result<Project> DataService::addProject(const Project& project) {
    if (isBlank(project.projectId)) {
        return Result<Project>::failure(ErrorCode::InvalidArgument, "项目编号不能为空");
    }
    if (isBlank(project.name)) {
        return Result<Project>::failure(ErrorCode::InvalidArgument, "项目名称不能为空");
    }
    DataStore& store = impl_->store;
    if (store.projects.find(project.projectId) != store.projects.end()) {
        return Result<Project>::failure(ErrorCode::DuplicateId,
                                        "项目编号已存在：" + project.projectId);
    }
    if (!project.leaderId.empty()) {
        const auto leader = store.persons.find(project.leaderId);
        if (leader == store.persons.end() || leader->second.projectId != project.projectId) {
            return Result<Project>::failure(ErrorCode::ReferentialError,
                                            "负责人不存在或不属于本项目");
        }
    }
    store.projects.emplace(project.projectId, project);
    return Result<Project>::success(project);
}

Status DataService::updateProject(const Project& project) {
    DataStore& store = impl_->store;
    const auto it = store.projects.find(project.projectId);
    if (it == store.projects.end()) {
        return Status::failure(ErrorCode::NotFound, "项目不存在：" + project.projectId);
    }
    if (isBlank(project.name)) {
        return Status::failure(ErrorCode::InvalidArgument, "项目名称不能为空");
    }
    if (!project.leaderId.empty()) {
        const auto leader = store.persons.find(project.leaderId);
        if (leader == store.persons.end() || leader->second.projectId != project.projectId) {
            return Status::failure(ErrorCode::ReferentialError, "负责人不存在或不属于本项目");
        }
    }
    it->second = project;
    return Status::success();
}

Result<Project> DataService::getProject(const string& projectId) const {
    const auto it = impl_->store.projects.find(projectId);
    if (it == impl_->store.projects.end()) {
        return Result<Project>::failure(ErrorCode::NotFound, "项目不存在：" + projectId);
    }
    return Result<Project>::success(it->second);
}

vector<Project> DataService::listProjects() const {
    vector<Project> result;
    result.reserve(impl_->store.projects.size());
    for (const auto& entry : impl_->store.projects) result.push_back(entry.second);
    return result;
}

vector<Project> DataService::queryProjects(const string& keyword) const {
    const string needle = asciiLower(trimCopy(keyword));
    vector<Project> result;
    for (const auto& entry : impl_->store.projects) {
        const Project& project = entry.second;
        if (needle.empty()) {
            result.push_back(project);
            continue;
        }
        bool match = containsFolded(project.projectId, needle) || containsFolded(project.name, needle) ||
                     containsFolded(project.leaderId, needle);
        if (!match && !project.leaderId.empty()) {
            const auto leader = impl_->store.persons.find(project.leaderId);
            if (leader != impl_->store.persons.end()) match = containsFolded(leader->second.name, needle);
        }
        if (match) result.push_back(project);
    }
    return result;
}

// ------------------------------- 人员管理 ---------------------------------

Result<Person> DataService::addPerson(const Person& person) {
    if (isBlank(person.personId)) {
        return Result<Person>::failure(ErrorCode::InvalidArgument, "人员编号不能为空");
    }
    if (isBlank(person.name)) {
        return Result<Person>::failure(ErrorCode::InvalidArgument, "姓名不能为空");
    }
    if (isBlank(person.projectId)) {
        return Result<Person>::failure(ErrorCode::InvalidArgument, "所属项目不能为空");
    }
    DataStore& store = impl_->store;
    if (store.persons.find(person.personId) != store.persons.end()) {
        return Result<Person>::failure(ErrorCode::DuplicateId,
                                       "人员编号已存在：" + person.personId);
    }
    if (store.projects.find(person.projectId) == store.projects.end()) {
        return Result<Person>::failure(ErrorCode::ReferentialError,
                                       "所属项目不存在：" + person.projectId);
    }
    store.persons.emplace(person.personId, person);
    return Result<Person>::success(person);
}

Status DataService::updatePerson(const Person& person) {
    DataStore& store = impl_->store;
    const auto it = store.persons.find(person.personId);
    if (it == store.persons.end()) {
        return Status::failure(ErrorCode::NotFound, "人员不存在：" + person.personId);
    }
    if (isBlank(person.name)) {
        return Status::failure(ErrorCode::InvalidArgument, "姓名不能为空");
    }
    if (isBlank(person.projectId)) {
        return Status::failure(ErrorCode::InvalidArgument, "所属项目不能为空");
    }
    if (store.projects.find(person.projectId) == store.projects.end()) {
        return Status::failure(ErrorCode::ReferentialError, "所属项目不存在：" + person.projectId);
    }
    const string oldProjectId = it->second.projectId;
    if (oldProjectId != person.projectId) {
        const auto oldProject = store.projects.find(oldProjectId);
        if (oldProject != store.projects.end() && oldProject->second.leaderId == person.personId) {
            return Status::failure(ErrorCode::Conflict,
                                   "该人员是原项目负责人，请先更换或解除项目负责人");
        }
    }
    it->second = person;
    return Status::success();
}

Result<Person> DataService::getPerson(const string& personId) const {
    const auto it = impl_->store.persons.find(personId);
    if (it == impl_->store.persons.end()) {
        return Result<Person>::failure(ErrorCode::NotFound, "人员不存在：" + personId);
    }
    return Result<Person>::success(it->second);
}

vector<Person> DataService::listPersons() const {
    vector<Person> result;
    result.reserve(impl_->store.persons.size());
    for (const auto& entry : impl_->store.persons) result.push_back(entry.second);
    return result;
}

vector<Person> DataService::listPersonsByProject(const string& projectId) const {
    vector<Person> result;
    if (impl_->store.projects.find(projectId) == impl_->store.projects.end()) return result;
    for (const auto& entry : impl_->store.persons) {
        if (entry.second.projectId == projectId) result.push_back(entry.second);
    }
    return result;
}

vector<Person> DataService::queryPersons(const string& keyword) const {
    const string needle = asciiLower(trimCopy(keyword));
    vector<Person> result;
    for (const auto& entry : impl_->store.persons) {
        const Person& person = entry.second;
        if (needle.empty() || containsFolded(person.personId, needle) ||
            containsFolded(person.name, needle) || containsFolded(person.role, needle) ||
            containsFolded(person.phone, needle)) {
            result.push_back(person);
        }
    }
    return result;
}

// ------------------------------- 设备管理 ---------------------------------

Result<Device> DataService::addDevice(const Device& device) {
    if (isBlank(device.deviceId)) {
        return Result<Device>::failure(ErrorCode::InvalidArgument, "设备编号不能为空");
    }
    if (isBlank(device.name)) {
        return Result<Device>::failure(ErrorCode::InvalidArgument, "设备名称不能为空");
    }
    if (isBlank(device.ownerProjectId)) {
        return Result<Device>::failure(ErrorCode::InvalidArgument, "归属项目不能为空");
    }
    if (!device.purchaseDate.empty() && !dateutil::isValid(device.purchaseDate)) {
        return Result<Device>::failure(ErrorCode::InvalidArgument, "购置日期格式不合法");
    }
    if (!validDeviceStatus(device.status)) {
        return Result<Device>::failure(ErrorCode::InvalidArgument, "设备状态不合法");
    }
    DataStore& store = impl_->store;
    if (store.devices.find(device.deviceId) != store.devices.end()) {
        return Result<Device>::failure(ErrorCode::DuplicateId,
                                       "设备编号已存在：" + device.deviceId);
    }
    if (store.projects.find(device.ownerProjectId) == store.projects.end()) {
        return Result<Device>::failure(ErrorCode::ReferentialError,
                                       "归属项目不存在：" + device.ownerProjectId);
    }
    store.devices.emplace(device.deviceId, device);
    return Result<Device>::success(device);
}

Status DataService::updateDevice(const Device& device) {
    DataStore& store = impl_->store;
    const auto it = store.devices.find(device.deviceId);
    if (it == store.devices.end()) {
        return Status::failure(ErrorCode::NotFound, "设备不存在：" + device.deviceId);
    }
    if (isBlank(device.name)) {
        return Status::failure(ErrorCode::InvalidArgument, "设备名称不能为空");
    }
    if (isBlank(device.ownerProjectId)) {
        return Status::failure(ErrorCode::InvalidArgument, "归属项目不能为空");
    }
    if (!device.purchaseDate.empty() && !dateutil::isValid(device.purchaseDate)) {
        return Status::failure(ErrorCode::InvalidArgument, "购置日期格式不合法");
    }
    if (store.projects.find(device.ownerProjectId) == store.projects.end()) {
        return Status::failure(ErrorCode::ReferentialError,
                               "归属项目不存在：" + device.ownerProjectId);
    }
    if (device.ownerProjectId != it->second.ownerProjectId &&
        activeRecordOf(store, device.deviceId) != nullptr) {
        return Status::failure(ErrorCode::Conflict, "设备存在未归还记录，不能修改归属项目");
    }
    Device updated = device;
    updated.status = it->second.status; // 状态只能通过 setDeviceStatus 修改
    it->second = updated;
    return Status::success();
}

Result<Device> DataService::getDevice(const string& deviceId) const {
    const auto it = impl_->store.devices.find(deviceId);
    if (it == impl_->store.devices.end()) {
        return Result<Device>::failure(ErrorCode::NotFound, "设备不存在：" + deviceId);
    }
    return Result<Device>::success(it->second);
}

vector<Device> DataService::listDevices() const {
    vector<Device> result;
    result.reserve(impl_->store.devices.size());
    for (const auto& entry : impl_->store.devices) result.push_back(entry.second);
    return result;
}

Status DataService::setDeviceStatus(const string& deviceId, DeviceStatus status) {
    const auto it = impl_->store.devices.find(deviceId);
    if (it == impl_->store.devices.end()) {
        return Status::failure(ErrorCode::NotFound, "设备不存在：" + deviceId);
    }
    if (!validDeviceStatus(status)) {
        return Status::failure(ErrorCode::InvalidArgument, "设备状态不合法");
    }
    it->second.status = status;
    return Status::success();
}

vector<DeviceView> DataService::queryDevices(const DeviceQuery& query) const {
    const DataStore& store = impl_->store;
    const std::string projectId = trimCopy(query.projectId);
    const string keyword = asciiLower(trimCopy(query.keyword));
    const string borrowerKeyword = asciiLower(trimCopy(query.borrowerKeyword));
    if (query.status && !validDeviceStatus(*query.status)) return {};

    vector<DeviceView> result;
    for (const auto& entry : store.devices) {
        const Device& device = entry.second;
        const BorrowRecord* active = activeRecordOf(store, device.deviceId);
        if (!projectId.empty()) {
            const bool owned = device.ownerProjectId == projectId;
            const bool borrowed = active != nullptr && active->borrowerProjectId == projectId;
            if (!owned && !borrowed) continue;
        }
        if (!keyword.empty() && !containsFolded(device.deviceId, keyword) &&
            !containsFolded(device.name, keyword) && !containsFolded(device.model, keyword)) {
            continue;
        }
        if (query.status && device.status != *query.status) continue;
        if (!borrowerKeyword.empty()) {
            if (active == nullptr) continue;
            bool matched = containsFolded(active->borrowerPersonId, borrowerKeyword);
            if (!matched) {
                const auto person = store.persons.find(active->borrowerPersonId);
                if (person != store.persons.end()) {
                    matched = containsFolded(person->second.name, borrowerKeyword);
                }
            }
            if (!matched) continue;
        }

        DeviceView view;
        view.device = device;
        const auto owner = store.projects.find(device.ownerProjectId);
        view.ownerProjectName = owner != store.projects.end() ? owner->second.name : device.ownerProjectId;
        if (active != nullptr) {
            view.activeBorrow = *active;
            const auto borrowerProject = store.projects.find(active->borrowerProjectId);
            view.borrowerProjectName = borrowerProject != store.projects.end()
                                           ? borrowerProject->second.name
                                           : active->borrowerProjectId;
            const auto person = store.persons.find(active->borrowerPersonId);
            view.borrowerPersonName = person != store.persons.end() ? person->second.name
                                                                   : active->borrowerPersonId;
            view.currentLocation = "借至 " + view.borrowerProjectName;
        } else {
            view.currentLocation = device.location;
        }
        result.push_back(std::move(view));
    }
    return result;
}

// ------------------------------- 借用记录 ---------------------------------

string DataService::nextBorrowRecordId() const {
    unsigned long long maximum = 0;
    bool found = false;
    for (const auto& entry : impl_->store.records) {
        const string& id = entry.first;
        if (id.size() <= 2 || id[0] != 'B' || id[1] != 'R') continue;
        unsigned long long value = 0;
        bool digits = true;
        for (size_t i = 2; i < id.size(); ++i) {
            if (id[i] < '0' || id[i] > '9') {
                digits = false;
                break;
            }
            if (value > (18446744073709551615ULL - static_cast<unsigned>(id[i] - '0')) / 10ULL) {
                digits = false; // 超出可表示范围的非规范编号不参与计算
                break;
            }
            value = value * 10ULL + static_cast<unsigned>(id[i] - '0');
        }
        if (!digits) continue;
        if (!found || value > maximum) {
            maximum = value;
            found = true;
        }
    }
    const unsigned long long next = maximum + 1ULL;
    string digits = std::to_string(next);
    if (digits.size() < 4) digits = string(4 - digits.size(), '0') + digits;
    return "BR" + digits;
}

Result<BorrowRecord> DataService::addBorrowRecord(const BorrowRecord& record) {
    if (isBlank(record.recordId) || isBlank(record.deviceId) || isBlank(record.lenderProjectId) ||
        isBlank(record.borrowerProjectId) || isBlank(record.borrowerPersonId)) {
        return Result<BorrowRecord>::failure(ErrorCode::InvalidArgument,
                                             "记录、设备、项目或借用人员编号不能为空");
    }
    DataStore& store = impl_->store;
    if (store.records.find(record.recordId) != store.records.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::DuplicateId,
                                             "借用记录编号已存在：" + record.recordId);
    }
    const auto device = store.devices.find(record.deviceId);
    if (device == store.devices.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError, "设备不存在：" + record.deviceId);
    }
    if (store.projects.find(record.lenderProjectId) == store.projects.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError,
                                             "出借方项目不存在：" + record.lenderProjectId);
    }
    if (store.projects.find(record.borrowerProjectId) == store.projects.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError,
                                             "借用方项目不存在：" + record.borrowerProjectId);
    }
    const auto person = store.persons.find(record.borrowerPersonId);
    if (person == store.persons.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError,
                                             "借用人员不存在：" + record.borrowerPersonId);
    }
    if (device->second.ownerProjectId != record.lenderProjectId) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError,
                                             "出借方项目必须与设备归属项目一致");
    }
    if (person->second.projectId != record.borrowerProjectId) {
        return Result<BorrowRecord>::failure(ErrorCode::ReferentialError,
                                             "借用人员不属于借用方项目");
    }
    if (!dateutil::isValid(record.borrowDate) || !dateutil::isValid(record.expectedReturnDate)) {
        return Result<BorrowRecord>::failure(ErrorCode::InvalidArgument,
                                             "借用日期或预计归还日期不合法");
    }
    if (record.status != BorrowStatus::Borrowing || !validCondition(record.returnCondition)) {
        return Result<BorrowRecord>::failure(ErrorCode::InvalidArgument,
                                             "新增借用记录的状态必须为借用中");
    }
    if (!record.actualReturnDate.empty() || record.returnCondition != ReturnCondition::NotReturned) {
        return Result<BorrowRecord>::failure(ErrorCode::InvalidArgument,
                                             "未归还记录不能填写实际归还日期或归还情况");
    }
    if (activeRecordOf(store, record.deviceId) != nullptr) {
        return Result<BorrowRecord>::failure(ErrorCode::Conflict,
                                             "该设备已有一条未归还的借用记录");
    }
    store.records.emplace(record.recordId, record);
    return Result<BorrowRecord>::success(record);
}

Status DataService::updateBorrowRecord(const BorrowRecord& record) {
    DataStore& store = impl_->store;
    const auto it = store.records.find(record.recordId);
    if (it == store.records.end()) {
        return Status::failure(ErrorCode::NotFound, "借用记录不存在：" + record.recordId);
    }
    if (record.deviceId != it->second.deviceId) {
        return Status::failure(ErrorCode::InvalidArgument, "不能修改借用记录关联的设备编号");
    }
    if (isBlank(record.lenderProjectId) || isBlank(record.borrowerProjectId) ||
        isBlank(record.borrowerPersonId)) {
        return Status::failure(ErrorCode::InvalidArgument, "出借方、借用方或借用人员编号不能为空");
    }
    if (store.devices.find(record.deviceId) == store.devices.end()) {
        return Status::failure(ErrorCode::ReferentialError, "设备不存在：" + record.deviceId);
    }
    if (store.projects.find(record.lenderProjectId) == store.projects.end()) {
        return Status::failure(ErrorCode::ReferentialError,
                               "出借方项目不存在：" + record.lenderProjectId);
    }
    if (store.projects.find(record.borrowerProjectId) == store.projects.end()) {
        return Status::failure(ErrorCode::ReferentialError,
                               "借用方项目不存在：" + record.borrowerProjectId);
    }
    const auto person = store.persons.find(record.borrowerPersonId);
    if (person == store.persons.end()) {
        return Status::failure(ErrorCode::ReferentialError,
                               "借用人员不存在：" + record.borrowerPersonId);
    }
    if (person->second.projectId != record.borrowerProjectId) {
        return Status::failure(ErrorCode::ReferentialError, "借用人员不属于借用方项目");
    }
    if (!dateutil::isValid(record.borrowDate) || !dateutil::isValid(record.expectedReturnDate)) {
        return Status::failure(ErrorCode::InvalidArgument, "借用日期或预计归还日期不合法");
    }
    if (!validBorrowStatus(record.status) || !validCondition(record.returnCondition)) {
        return Status::failure(ErrorCode::InvalidArgument, "借用状态或归还情况不合法");
    }
    if (record.status == BorrowStatus::Borrowing) {
        if (!record.actualReturnDate.empty() || record.returnCondition != ReturnCondition::NotReturned) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "未归还记录不能填写实际归还日期或归还情况");
        }
        for (const auto& entry : store.records) {
            const BorrowRecord& other = entry.second;
            if (other.recordId != record.recordId && other.deviceId == record.deviceId &&
                other.status == BorrowStatus::Borrowing) {
                return Status::failure(ErrorCode::Conflict,
                                       "该设备已有一条未归还的借用记录");
            }
        }
    } else {
        if (!dateutil::isValid(record.actualReturnDate)) {
            return Status::failure(ErrorCode::InvalidArgument, "已归还记录必须填写合法的实际归还日期");
        }
        if (record.returnCondition != ReturnCondition::Normal &&
            record.returnCondition != ReturnCondition::Damaged &&
            record.returnCondition != ReturnCondition::Lost) {
            return Status::failure(ErrorCode::InvalidArgument,
                                   "已归还记录的归还情况必须为正常、损坏或丢失");
        }
    }
    it->second = record;
    return Status::success();
}

Result<BorrowRecord> DataService::getBorrowRecord(const string& recordId) const {
    const auto it = impl_->store.records.find(recordId);
    if (it == impl_->store.records.end()) {
        return Result<BorrowRecord>::failure(ErrorCode::NotFound, "借用记录不存在：" + recordId);
    }
    return Result<BorrowRecord>::success(it->second);
}

vector<BorrowRecord> DataService::listBorrowRecords() const {
    vector<BorrowRecord> result;
    result.reserve(impl_->store.records.size());
    for (const auto& entry : impl_->store.records) result.push_back(entry.second);
    return result;
}

vector<BorrowRecord> DataService::listBorrowRecordsByDevice(const string& deviceId) const {
    vector<BorrowRecord> result;
    if (impl_->store.devices.find(deviceId) == impl_->store.devices.end()) return result;
    for (const auto& entry : impl_->store.records) {
        if (entry.second.deviceId == deviceId) result.push_back(entry.second);
    }
    return result;
}

vector<BorrowRecord> DataService::listActiveBorrowRecords() const {
    vector<BorrowRecord> result;
    for (const auto& entry : impl_->store.records) {
        if (entry.second.status == BorrowStatus::Borrowing) result.push_back(entry.second);
    }
    return result;
}

// ------------------------------- 持久化 -----------------------------------

Status DataService::loadAll(const string& directory) {
    DataStore loaded;
    Status status = readStore(directory, loaded);
    if (!status.ok()) return status;
    impl_->store = std::move(loaded);
    return Status::success();
}

Status DataService::saveAll(const string& directory) const {
    return writeStore(directory, impl_->store);
}

} // namespace lab

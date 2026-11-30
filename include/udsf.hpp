#pragma once
#include "nlohmann/json.hpp"

#include <optional>

enum Status { DEFAULT, NOT_FOUND, CREATED, MODIFIED, DELETED };

struct Record {
    std::string recordId;
    nlohmann::json meta;
    std::map<std::string, nlohmann::json> blocks;

    Record() = default;

    Record(std::string _recordId) : recordId(_recordId) {
    }

    std::string toJsonString() const;
    std::string toJsonStringNoMeta() const;

    bool operator()(const Record) const noexcept;
    friend bool operator<(const Record &lhs, const Record &rhs) noexcept;
};

void to_json(nlohmann::json &j, const Record &record);
void from_json(const nlohmann::json &j, Record &record);

class RecordPath {
public:
    std::string realmId;
    std::string storageId;
    std::string recordId;

    RecordPath(std::string _realmId, std::string _storageId,
               std::string _recordId)
        : realmId(_realmId), storageId(_storageId), recordId(_recordId) {
    }
};

class UDSF {
private:
    std::map<std::pair<std::string, std::string>, std::map<std::string, Record>>
        realms_storages;

    std::optional<std::reference_wrapper<Record>>
    getRecordLink(const RecordPath &path);

public:
    std::string file_path = "";
    std::optional<Record> getRecord(const RecordPath &path) const;
    void createOrModifyRecord(const RecordPath &path, std::string body,
                              Status &status);
    void deleteRecord(const RecordPath &path, Status &status);
    std::optional<Record> getBlockList(const RecordPath &path) const;
    std::optional<nlohmann::json> getBlock(const RecordPath &path,
                                           std::string blockId) const;
    void createOrModifyBlock(const RecordPath &path, std::string blockId,
                             std::string body, std::string content_type,
                             Status &status);
    void deleteBlock(const RecordPath &path, std::string blockId,
                     Status &status);

    std::string getRecordHash(RecordPath path) const;
    std::string getRecordNoMetaHash(RecordPath path) const;
    std::string getBlockHash(RecordPath path, std::string blockId) const;

    void save(std::string file_path) const;
    void load(std::string file_path);
};

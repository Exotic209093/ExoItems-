#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "Config.h"

namespace ExoItems
{
struct StoredUploadRecord
{
	uint64_t id = 0;
	uint64_t steam_id = 0;
	std::string source_server;
	std::string source_map;
	std::string blueprint;
	std::string item_name;
	std::string payload;
	uint64_t uploaded_at_utc = 0;
	uint64_t expires_at_utc = 0;
	bool has_expiration = false;
};

class ClusterUploadStore
{
public:
	ClusterUploadStore() = default;

	void Configure(const MySqlConnectionSettings& connection_settings);
	bool EnsureSchema(std::vector<std::string>* errors = nullptr) const;
	bool PurgeExpired(uint64_t now_utc, std::vector<std::string>* errors = nullptr) const;
	bool StoreUploadedItem(const StoredUploadRecord& record, std::vector<std::string>* errors = nullptr) const;
	std::vector<StoredUploadRecord> LoadPendingUploads(uint64_t steam_id, std::vector<std::string>* errors = nullptr) const;
	bool DeleteUpload(uint64_t id, std::vector<std::string>* errors = nullptr) const;
	int CountPendingUploads(uint64_t steam_id, std::vector<std::string>* errors = nullptr) const;
	std::string GetConnectionSummary() const;

private:
	MySqlConnectionSettings GetConnectionSettings() const;
	std::string GetQualifiedTableName(const char* base_name) const;

	mutable std::mutex mutex_;
	MySqlConnectionSettings connection_settings_;
};
} // namespace ExoItems
